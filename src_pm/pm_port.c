#if !defined(_WIN32)
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#else
#include <direct.h>
#include <io.h>
#define chdir _chdir
#define access _access
#ifndef R_OK
#define R_OK 4
#endif
#endif

#include <SDL.h>
#include <ctype.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boards.h"
#include "bonuses.h"
#include "clock_api.h"
#include "core.h"
#include "display.h"
#include "file.h"
#include "gameover.h"
#include "gameplay.h"
#include "memory.h"
#include "midi.h"
#include "paddle.h"
#include "platform.h"
#include "raster_host.h"
#include "resources.h"
#include "round.h"
#include "sound.h"

DxBallInt DXBALL_DDCALL dxball_sdl_sound_create(void *, DxBallSoundDevice **, void *);
void dxball_sdl_sound_close(void);
void dxball_sdl_music_mix(float *output, int frames, int sample_rate);

/* Case-insensitive fopen helper for Linux ext4 filesystems */
FILE *dxball_pm_fopen_ci(const char *path, const char *mode)
{
    FILE *file = fopen(path, mode);
    if (file) return file;
#if !defined(_WIN32)
    /* Strip leading "..\\" fallback prefix if present */
    const char *base = path;
    if (base[0] == '.' && base[1] == '.' && (base[2] == '\\' || base[2] == '/')) {
        base += 3;
    }
    DIR *dir = opendir(".");
    if (!dir) return NULL;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (strcasecmp(entry->d_name, base) == 0) {
            file = fopen(entry->d_name, mode);
            break;
        }
    }
    closedir(dir);
#endif
    return file;
}

typedef struct NativeSurface {
    const DxBallDDSurfaceVTable *vtable;
    int width, height, pitch;
    uint8_t *pixels;
    struct NativeSurface *attached;
    DxBallDDPalette *palette;
} NativeSurface;

typedef struct NativePalette {
    const DxBallDDPaletteVTable *vtable;
    DxBallPaletteEntry colors[256];
} NativePalette;

typedef struct NativeDraw {
    const DxBallDDrawVTable *vtable;
} NativeDraw;

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static uint32_t rgba[640 * 480];
static uint32_t palette_argb[256];
static NativeDraw draw_device;
static NativePalette *current_palette;
static DxBallWindowProc game_proc;
static int running = 1;
static int windowed_mode = 0;
static int stretch_mode = 0;
static int mouse_confined = 1;
static volatile sig_atomic_t quit_requested = 0;

static void handle_termination_signal(int sig)
{
    (void)sig;
    quit_requested = 1;
}

/* Frame pacing state (60 Hz target; honors native VSync on 59.55 Hz panels) */
static uint64_t perf_freq;
static uint64_t next_frame_counter;
static Uint32 last_present_ms;

/* Virtual cursor (floating-point for silky analog & D-pad paddle motion) */
static double cursor_x = 320.0;
static double cursor_y = 240.0;
static int cursor_initialized = 0;

/* GameController + fallback Joystick state */
#define PM_MAX_PADS 4
static SDL_GameController *controllers[PM_MAX_PADS];
static SDL_Joystick *raw_joysticks[PM_MAX_PADS];

static int pad_dpad_left, pad_dpad_right, pad_dpad_up, pad_dpad_down;
static int pad_btn_a, pad_btn_b, pad_btn_x, pad_btn_y;
static int pad_btn_l1, pad_btn_r1, pad_btn_l2, pad_btn_r2;
static int pad_btn_start, pad_btn_select, pad_btn_guide;
static double pad_lx, pad_ly, pad_rx, pad_ry;

/* Previous-frame button state for reliable rising/falling edge detection */
static int prev_pad_btns[15];
static int last_seen_mode = -1;
static Uint32 mode_change_guard_until = 0;
static int input_debug_count = 0;

static int dpad_hold_frames = 0;
static Uint32 last_fire_ms = 0;
static int combo_exit_armed = 0;
static int combo_aspect_armed = 0;
static Uint32 last_control_update_ms = 0;

/* High-score arcade name entry state for handhelds without keyboards */
static const char NAME_CHARSET[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ";
static int name_entry_was_active = 0;
static int name_char_index = 0;
static int name_slot_active = 0;
static Uint32 name_repeat_next_ms = 0;
static int name_repeat_dir = 0;

static DxBallMessage messages[128];
static int message_head, message_tail;
static Uint32 mouse_press_at, mouse_release_at;
static DxBallUInt mouse_release_kind;

static void push_message(DxBallUInt kind, DxBallHandle wparam, DxBallWindowResult lparam)
{
    int next = (message_tail + 1) % 128;
    if (next == message_head) return;
    DxBallMessage *message = &messages[message_tail];
    memset(message, 0, sizeof(*message));
    message->window = (DxBallHandle)window;
    message->message = kind;
    message->wparam = wparam;
    message->lparam = lparam;
    message_tail = next;
}

static void rebuild_palette_lut(const NativePalette *pal)
{
    if (!pal) return;
    for (int i = 0; i < 256; ++i) {
        DxBallPaletteEntry c = pal->colors[i];
        palette_argb[i] = 0xff000000u |
            ((uint32_t)c.red << 16) |
            ((uint32_t)c.green << 8) |
            (uint32_t)c.blue;
    }
}

static void apply_aspect_mode(void)
{
    if (!renderer) return;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, stretch_mode ? "1" : "0");
    if (stretch_mode) {
        SDL_RenderSetLogicalSize(renderer, 0, 0);
    } else {
        SDL_RenderSetLogicalSize(renderer, 640, 480);
    }
    if (texture) {
        SDL_Texture *rebuilt = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
            SDL_TEXTUREACCESS_STREAMING, 640, 480);
        if (rebuilt) {
            SDL_DestroyTexture(texture);
            texture = rebuilt;
        }
    }
}

static void window_to_logical(int wx, int wy, float *lx, float *ly)
{
    int out_w = 640, out_h = 480;
    if (window) SDL_GetWindowSize(window, &out_w, &out_h);
    if (out_w <= 0) out_w = 640;
    if (out_h <= 0) out_h = 480;

    if (stretch_mode) {
        *lx = (float)wx * 640.0f / (float)out_w;
        *ly = (float)wy * 480.0f / (float)out_h;
        return;
    }

    float scale_x = (float)out_w / 640.0f;
    float scale_y = (float)out_h / 480.0f;
    float scale = scale_x < scale_y ? scale_x : scale_y;
    if (scale <= 0.0f) scale = 1.0f;
    float view_w = 640.0f * scale;
    float view_h = 480.0f * scale;
    float off_x = ((float)out_w - view_w) * 0.5f;
    float off_y = ((float)out_h - view_h) * 0.5f;
    *lx = ((float)wx - off_x) / scale;
    *ly = ((float)wy - off_y) / scale;
}

static void logical_to_window(int lx, int ly, int *wx, int *wy)
{
    int out_w = 640, out_h = 480;
    if (window) SDL_GetWindowSize(window, &out_w, &out_h);
    if (out_w <= 0) out_w = 640;
    if (out_h <= 0) out_h = 480;

    if (stretch_mode) {
        *wx = (int)((double)lx * (double)out_w / 640.0);
        *wy = (int)((double)ly * (double)out_h / 480.0);
        return;
    }

    double scale_x = (double)out_w / 640.0;
    double scale_y = (double)out_h / 480.0;
    double scale = scale_x < scale_y ? scale_x : scale_y;
    double off_x = ((double)out_w - 640.0 * scale) * 0.5;
    double off_y = ((double)out_h - 480.0 * scale) * 0.5;
    *wx = (int)(off_x + (double)lx * scale);
    *wy = (int)(off_y + (double)ly * scale);
}

static NativeSurface *as_surface(DxBallDDSurface *surface)
{
    return (NativeSurface *)surface;
}

static void present_now(void)
{
    if (!renderer || !texture || !dxball_primary_surface || !current_palette) return;
    NativeSurface *front = as_surface(dxball_primary_surface);
    if (front->pitch == 640 && front->width == 640 && front->height == 480) {
        const uint8_t *src = front->pixels;
        uint32_t *dst = rgba;
        for (int i = 0; i < 640 * 480; ++i) {
            dst[i] = palette_argb[src[i]];
        }
    } else {
        for (int y = 0; y < 480; ++y) {
            const uint8_t *row = front->pixels + y * front->pitch;
            uint32_t *dst = rgba + y * 640;
            for (int x = 0; x < 640; ++x) {
                dst[x] = palette_argb[row[x]];
            }
        }
    }
    SDL_UpdateTexture(texture, NULL, rgba, 640 * (int)sizeof(uint32_t));
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, texture, NULL, NULL);
    SDL_RenderPresent(renderer);
    last_present_ms = SDL_GetTicks();
}

static void collect_events(void);

static void pace_frame(int do_present)
{
    if (do_present) {
        present_now();
    }
    collect_events();
    if (quit_requested || !running) {
        return;
    }

    if (perf_freq == 0) {
        perf_freq = SDL_GetPerformanceFrequency();
    }
    uint64_t frame_ticks = perf_freq / 60u;
    uint64_t now = SDL_GetPerformanceCounter();

    if (next_frame_counter == 0) {
        next_frame_counter = now + frame_ticks;
        return;
    }

    if (now < next_frame_counter) {
        uint64_t remain = next_frame_counter - now;
        uint32_t sleep_ms = (uint32_t)((remain * 1000u) / perf_freq);
        if (sleep_ms > 1u) {
            SDL_Delay(sleep_ms - 1u);
        }
        while (SDL_GetPerformanceCounter() < next_frame_counter) {
            SDL_Delay(0);
        }
        next_frame_counter += frame_ticks;
    } else {
        /* Hardware VSync (e.g. 59.55 Hz on RG34XXSP) already paced this frame. */
        next_frame_counter = now + frame_ticks;
    }
}

static DxBallUInt DXBALL_DDCALL surface_release(DxBallDDSurface *surface)
{
    NativeSurface *item = as_surface(surface);
    if (item->attached) surface_release((DxBallDDSurface *)item->attached);
    free(item->pixels);
    free(item);
    return 0;
}

static DxBallInt DXBALL_DDCALL surface_desc(DxBallDDSurface *surface, DxBallSurfaceDesc *desc)
{
    NativeSurface *item = as_surface(surface);
    desc->width = (DxBallUInt)item->width;
    desc->height = (DxBallUInt)item->height;
    desc->pitch = item->pitch;
    desc->pixels = item->pixels;
    return 0;
}

static DxBallInt DXBALL_DDCALL surface_lock(DxBallDDSurface *surface, DxBallRect *rect,
    DxBallSurfaceDesc *desc, DxBallUInt flags, void *event)
{
    (void)rect;
    (void)flags;
    (void)event;
    return surface_desc(surface, desc);
}

static DxBallInt DXBALL_DDCALL surface_ok(DxBallDDSurface *surface)
{
    (void)surface;
    return 0;
}

static DxBallInt DXBALL_DDCALL surface_unlock(DxBallDDSurface *surface, void *ptr)
{
    (void)surface;
    (void)ptr;
    return 0;
}

static DxBallInt DXBALL_DDCALL surface_status(DxBallDDSurface *surface, DxBallUInt flags)
{
    (void)surface;
    (void)flags;
    return 0;
}

static DxBallInt DXBALL_DDCALL surface_key(DxBallDDSurface *surface, DxBallUInt flags, DxBallColorKey *key)
{
    (void)surface;
    (void)flags;
    (void)key;
    return 0;
}

static DxBallInt DXBALL_DDCALL surface_palette(DxBallDDSurface *surface, DxBallDDPalette *palette)
{
    as_surface(surface)->palette = palette;
    current_palette = (NativePalette *)palette;
    rebuild_palette_lut(current_palette);
    return 0;
}

static void copy_pixels(NativeSurface *dst, DxBallRect target,
    NativeSurface *src, DxBallRect source, int keyed)
{
    int tw = target.right - target.left;
    int th = target.bottom - target.top;
    int sw = source.right - source.left;
    int sh = source.bottom - source.top;
    if (tw <= 0 || th <= 0 || sw <= 0 || sh <= 0) return;

    /* Fast 1:1 unscaled path (covers >98% of blits in DX-Ball) */
    if (tw == sw && th == sh) {
        int x0 = 0, y0 = 0, x1 = tw, y1 = th;
        if (target.left + x0 < 0) x0 = -target.left;
        if (source.left + x0 < 0) { int d = -source.left; if (d > x0) x0 = d; }
        if (target.top + y0 < 0) y0 = -target.top;
        if (source.top + y0 < 0) { int d = -source.top; if (d > y0) y0 = d; }
        if (target.left + x1 > dst->width) x1 = dst->width - target.left;
        if (source.left + x1 > src->width) { int d = src->width - source.left; if (d < x1) x1 = d; }
        if (target.top + y1 > dst->height) y1 = dst->height - target.top;
        if (source.top + y1 > src->height) { int d = src->height - source.top; if (d < y1) y1 = d; }
        if (x0 >= x1 || y0 >= y1) return;

        int span = x1 - x0;
        if (!keyed) {
            if (dst == src && target.top > source.top) {
                for (int y = y1 - 1; y >= y0; --y) {
                    memmove(dst->pixels + (target.top + y) * dst->pitch + (target.left + x0),
                            src->pixels + (source.top + y) * src->pitch + (source.left + x0),
                            (size_t)span);
                }
            } else {
                for (int y = y0; y < y1; ++y) {
                    memmove(dst->pixels + (target.top + y) * dst->pitch + (target.left + x0),
                            src->pixels + (source.top + y) * src->pitch + (source.left + x0),
                            (size_t)span);
                }
            }
        } else {
            for (int y = y0; y < y1; ++y) {
                uint8_t *drow = dst->pixels + (target.top + y) * dst->pitch + (target.left + x0);
                const uint8_t *srow = src->pixels + (source.top + y) * src->pitch + (source.left + x0);
                for (int x = 0; x < span; ++x) {
                    uint8_t val = srow[x];
                    if (val != 0) drow[x] = val;
                }
            }
        }
        return;
    }

    for (int y = 0; y < th; ++y) {
        int dy = target.top + y;
        int sy = source.top + (int)((int64_t)y * sh / th);
        if (dy < 0 || dy >= dst->height || sy < 0 || sy >= src->height) continue;
        for (int x = 0; x < tw; ++x) {
            int dx = target.left + x;
            int sx = source.left + (int)((int64_t)x * sw / tw);
            if (dx < 0 || dx >= dst->width || sx < 0 || sx >= src->width) continue;
            uint8_t value = src->pixels[sy * src->pitch + sx];
            if (!keyed || value != 0) dst->pixels[dy * dst->pitch + dx] = value;
        }
    }
}

static DxBallInt DXBALL_DDCALL surface_blt(DxBallDDSurface *destination, DxBallRect *target,
    DxBallDDSurface *source, DxBallRect *source_rect, DxBallUInt flags, void *effect)
{
    NativeSurface *dst = as_surface(destination);
    DxBallRect dst_rect = target ? *target : (DxBallRect){0, 0, dst->width, dst->height};
    if (flags & 0x400u) {
        uint8_t color = effect ? (uint8_t)((DxBallUInt *)effect)[20] : 0;
        int y0 = dst_rect.top < 0 ? 0 : dst_rect.top;
        int y1 = dst_rect.bottom > dst->height ? dst->height : dst_rect.bottom;
        int x0 = dst_rect.left < 0 ? 0 : dst_rect.left;
        int x1 = dst_rect.right > dst->width ? dst->width : dst_rect.right;
        if (x0 < x1) {
            for (int y = y0; y < y1; ++y) {
                memset(dst->pixels + y * dst->pitch + x0, color, (size_t)(x1 - x0));
            }
        }
        return 0;
    }
    if (!source) return 0;
    NativeSurface *src = as_surface(source);
    DxBallRect src_rect = source_rect ? *source_rect : (DxBallRect){0, 0, src->width, src->height};
    copy_pixels(dst, dst_rect, src, src_rect, (flags & 0x8000u) != 0);
    return 0;
}

static DxBallInt DXBALL_DDCALL surface_blt_fast(DxBallDDSurface *destination, DxBallUInt x, DxBallUInt y,
    DxBallDDSurface *source, DxBallRect *source_rect, DxBallUInt flags)
{
    NativeSurface *src = as_surface(source);
    DxBallRect sr = source_rect ? *source_rect : (DxBallRect){0, 0, src->width, src->height};
    DxBallRect dr = {(int)x, (int)y, (int)x + sr.right - sr.left, (int)y + sr.bottom - sr.top};
    copy_pixels(as_surface(destination), dr, src, sr, (flags & 0x1u) != 0);
    return 0;
}

static DxBallInt DXBALL_DDCALL surface_attached(DxBallDDSurface *surface,
    const DxBallUInt *caps, DxBallDDSurface **out)
{
    (void)caps;
    *out = (DxBallDDSurface *)as_surface(surface)->attached;
    return *out ? 0 : -1;
}

static DxBallInt DXBALL_DDCALL surface_flip(DxBallDDSurface *surface,
    DxBallDDSurface *other, DxBallUInt flags)
{
    (void)other;
    (void)flags;
    NativeSurface *front = as_surface(surface);
    if (front->attached) {
        uint8_t *pixels = front->pixels;
        front->pixels = front->attached->pixels;
        front->attached->pixels = pixels;
    }
    pace_frame(1);
    return 0;
}

static const DxBallDDSurfaceVTable surface_methods = {
    .release = surface_release,
    .blt = surface_blt,
    .blt_fast = surface_blt_fast,
    .flip = surface_flip,
    .slot_12 = (DxBallUnknownDDMethod)surface_attached,
    .get_blt_status = surface_status,
    .get_desc = surface_desc,
    .is_lost = (DxBallUnknownDDMethod)surface_ok,
    .lock = surface_lock,
    .restore = surface_ok,
    .set_color_key = surface_key,
    .set_palette = surface_palette,
    .unlock = surface_unlock
};

static DxBallUInt DXBALL_DDCALL palette_release(DxBallDDPalette *palette)
{
    free(palette);
    current_palette = NULL;
    return 0;
}

static DxBallInt DXBALL_DDCALL palette_set(DxBallDDPalette *palette, DxBallUInt flags,
    DxBallUInt start, DxBallUInt count, DxBallPaletteEntry *entries)
{
    (void)flags;
    if (start > 256 || count > 256 - start) return -1;
    NativePalette *pal = (NativePalette *)palette;
    memcpy(pal->colors + start, entries, (size_t)count * sizeof(*entries));
    if (pal == current_palette) {
        for (DxBallUInt i = 0; i < count; ++i) {
            DxBallPaletteEntry c = entries[i];
            palette_argb[start + i] = 0xff000000u |
                ((uint32_t)c.red << 16) |
                ((uint32_t)c.green << 8) |
                (uint32_t)c.blue;
        }
    }
    return 0;
}

static const DxBallDDPaletteVTable palette_methods = {
    .slots_0_to_5 = {[2] = (DxBallUnknownDDMethod)palette_release},
    .set_entries = palette_set
};

static DxBallInt DXBALL_DDCALL create_palette(DxBallDDraw *draw, DxBallUInt flags,
    DxBallPaletteEntry *entries, DxBallDDPalette **out, void *outer)
{
    (void)draw;
    (void)flags;
    (void)outer;
    NativePalette *palette = (NativePalette *)calloc(1, sizeof(*palette));
    if (!palette) return -1;
    palette->vtable = &palette_methods;
    if (entries) memcpy(palette->colors, entries, sizeof(palette->colors));
    *out = (DxBallDDPalette *)palette;
    current_palette = palette;
    rebuild_palette_lut(palette);
    return 0;
}

static NativeSurface *new_surface(int width, int height)
{
    NativeSurface *surface = (NativeSurface *)calloc(1, sizeof(*surface));
    if (!surface) return NULL;
    surface->pixels = (uint8_t *)calloc((size_t)width * (size_t)height, 1);
    if (!surface->pixels) {
        free(surface);
        return NULL;
    }
    surface->vtable = &surface_methods;
    surface->width = surface->pitch = width;
    surface->height = height;
    return surface;
}

static DxBallInt DXBALL_DDCALL create_surface(DxBallDDraw *draw, DxBallSurfaceDesc *desc,
    DxBallDDSurface **out, void *outer)
{
    (void)draw;
    (void)outer;
    int width = (desc->flags & 0x4u) ? (int)desc->width : 640;
    int height = (desc->flags & 0x2u) ? (int)desc->height : 480;
    if (width <= 0 || height <= 0 || width > 4096 || height > 4096) return -1;
    NativeSurface *surface = new_surface(width, height);
    if (!surface) return -1;
    if ((desc->caps & 0x200u) && (desc->caps & 0x18u)) {
        surface->attached = new_surface(width, height);
        if (!surface->attached) {
            surface_release((DxBallDDSurface *)surface);
            return -1;
        }
    }
    *out = (DxBallDDSurface *)surface;
    return 0;
}

static DxBallInt DXBALL_DDCALL draw_caps(DxBallDDraw *draw, void *caps, void *hal)
{
    (void)draw;
    (void)hal;
    DxBallDrawCaps *record = (DxBallDrawCaps *)caps;
    record->caps = 0;
    record->free_video_memory = 16u * 1024u * 1024u;
    return 0;
}

static DxBallInt DXBALL_DDCALL draw_cooperative(DxBallDDraw *draw, size_t handle, DxBallUInt flags)
{
    (void)draw;
    (void)handle;
    (void)flags;
    return 0;
}

static DxBallInt DXBALL_DDCALL draw_mode(DxBallDDraw *draw, DxBallUInt width, DxBallUInt height, DxBallUInt depth)
{
    (void)draw;
    return (width == 640 && height == 480 && depth == 8) ? 0 : -1;
}

static DxBallInt DXBALL_DDCALL vertical_blank(DxBallDDraw *draw, DxBallUInt flags, void *event)
{
    (void)draw;
    (void)flags;
    (void)event;
    /* Present during palette fade transitions and wait cleanly at 60 Hz so
       startup hardware detection enables full particles & smooth fades. */
    pace_frame(current_palette != NULL);
    return 0;
}

static const DxBallDDrawVTable draw_methods = {
    .create_palette = create_palette,
    .create_surface = create_surface,
    .slots_7_to_21 = {
        [4] = (DxBallUnknownDDMethod)draw_caps,
        [13] = (DxBallUnknownDDMethod)draw_cooperative,
        [14] = (DxBallUnknownDDMethod)draw_mode
    },
    .wait_vertical_blank = vertical_blank
};

static DxBallInt DXBALL_DDCALL create_draw(void *guid, DxBallDDraw **out, void *outer)
{
    (void)guid;
    (void)outer;
    *out = (DxBallDDraw *)&draw_device;
    return 0;
}

/* Controller management */
static void open_controller_index(int device_index)
{
    if (SDL_IsGameController(device_index)) {
        for (int i = 0; i < PM_MAX_PADS; ++i) {
            if (controllers[i] != NULL) {
                SDL_Joystick *j = SDL_GameControllerGetJoystick(controllers[i]);
                if (j && SDL_JoystickInstanceID(j) == SDL_JoystickGetDeviceInstanceID(device_index)) {
                    return;
                }
            }
        }
        for (int i = 0; i < PM_MAX_PADS; ++i) {
            if (controllers[i] == NULL) {
                controllers[i] = SDL_GameControllerOpen(device_index);
                if (controllers[i]) {
                    char *mapping = SDL_GameControllerMapping(controllers[i]);
                    fprintf(stderr, "[dxball] Opened GameController %d: %s\n",
                        device_index, SDL_GameControllerName(controllers[i]));
                    if (mapping) {
                        fprintf(stderr, "[dxball] Mapping: %s\n", mapping);
                        SDL_free(mapping);
                    }
                }
                return;
            }
        }
    } else {
        for (int i = 0; i < PM_MAX_PADS; ++i) {
            if (raw_joysticks[i] == NULL) {
                raw_joysticks[i] = SDL_JoystickOpen(device_index);
                if (raw_joysticks[i]) {
                    fprintf(stderr, "[dxball] Opened fallback Joystick %d: %s\n",
                        device_index, SDL_JoystickName(raw_joysticks[i]));
                }
                return;
            }
        }
    }
}

static void close_controller_id(SDL_JoystickID id)
{
    for (int i = 0; i < PM_MAX_PADS; ++i) {
        if (controllers[i]) {
            SDL_Joystick *j = SDL_GameControllerGetJoystick(controllers[i]);
            if (j && SDL_JoystickInstanceID(j) == id) {
                SDL_GameControllerClose(controllers[i]);
                controllers[i] = NULL;
            }
        }
        if (raw_joysticks[i] && SDL_JoystickInstanceID(raw_joysticks[i]) == id) {
            SDL_JoystickClose(raw_joysticks[i]);
            raw_joysticks[i] = NULL;
        }
    }
}

static void init_controllers(void)
{
    int count = SDL_NumJoysticks();
    for (int i = 0; i < count; ++i) {
        open_controller_index(i);
    }
}

static void close_all_controllers(void)
{
    for (int i = 0; i < PM_MAX_PADS; ++i) {
        if (controllers[i]) {
            SDL_GameControllerClose(controllers[i]);
            controllers[i] = NULL;
        }
        if (raw_joysticks[i]) {
            SDL_JoystickClose(raw_joysticks[i]);
            raw_joysticks[i] = NULL;
        }
    }
}

static void poll_pad_axes_and_held(void)
{
    SDL_GameControllerUpdate();
    pad_dpad_left = pad_dpad_right = pad_dpad_up = pad_dpad_down = 0;
    pad_btn_a = pad_btn_b = pad_btn_x = pad_btn_y = 0;
    pad_btn_l1 = pad_btn_r1 = pad_btn_l2 = pad_btn_r2 = 0;
    pad_btn_start = pad_btn_select = pad_btn_guide = 0;
    pad_lx = pad_ly = pad_rx = pad_ry = 0.0;

    for (int i = 0; i < PM_MAX_PADS; ++i) {
        SDL_GameController *gc = controllers[i];
        if (!gc) continue;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) pad_dpad_left = 1;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) pad_dpad_right = 1;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_UP)) pad_dpad_up = 1;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) pad_dpad_down = 1;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_A)) pad_btn_a = 1;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_B)) pad_btn_b = 1;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_X)) pad_btn_x = 1;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_Y)) pad_btn_y = 1;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) pad_btn_l1 = 1;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) pad_btn_r1 = 1;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_START)) pad_btn_start = 1;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_BACK)) pad_btn_select = 1;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_GUIDE)) pad_btn_guide = 1;

        if (SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 8000) pad_btn_l2 = 1;
        if (SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 8000) pad_btn_r2 = 1;

        double lx = (double)SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0;
        double ly = (double)SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0;
        double rx = (double)SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_RIGHTX) / 32767.0;
        double ry = (double)SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_RIGHTY) / 32767.0;
        if (fabs(lx) > fabs(pad_lx)) pad_lx = lx;
        if (fabs(ly) > fabs(pad_ly)) pad_ly = ly;
        if (fabs(rx) > fabs(pad_rx)) pad_rx = rx;
        if (fabs(ry) > fabs(pad_ry)) pad_ry = ry;
    }

    /* Fallback raw joystick support if CFW lacks a controller mapping entry */
    for (int i = 0; i < PM_MAX_PADS; ++i) {
        SDL_Joystick *js = raw_joysticks[i];
        if (!js) continue;
        Uint8 hat = SDL_JoystickGetHat(js, 0);
        if (hat & SDL_HAT_LEFT) pad_dpad_left = 1;
        if (hat & SDL_HAT_RIGHT) pad_dpad_right = 1;
        if (hat & SDL_HAT_UP) pad_dpad_up = 1;
        if (hat & SDL_HAT_DOWN) pad_dpad_down = 1;
        double lx = (double)SDL_JoystickGetAxis(js, 0) / 32767.0;
        double ly = (double)SDL_JoystickGetAxis(js, 1) / 32767.0;
        if (fabs(lx) > fabs(pad_lx)) pad_lx = lx;
        if (fabs(ly) > fabs(pad_ly)) pad_ly = ly;
        if (SDL_JoystickGetButton(js, 0)) pad_btn_a = 1;
        if (SDL_JoystickGetButton(js, 1)) pad_btn_b = 1;
        if (SDL_JoystickGetButton(js, 2)) pad_btn_x = 1;
        if (SDL_JoystickGetButton(js, 3)) pad_btn_y = 1;
        if (SDL_JoystickGetButton(js, 4)) pad_btn_l1 = 1;
        if (SDL_JoystickGetButton(js, 5)) pad_btn_r1 = 1;
        if (SDL_JoystickGetButton(js, 6)) pad_btn_select = 1;
        if (SDL_JoystickGetButton(js, 7)) pad_btn_start = 1;
    }
}

static void send_click_left(void)
{
    /* Only push WM_LBUTTONDOWN now; defer WM_LBUTTONUP by 60 ms so dxball_win_main
       drains 0x201 and runs dxball_dispatch_frame() while dxball_mouse_action == 1. */
    mouse_press_at = SDL_GetTicks();
    push_message(0x201, 0, 0);
    mouse_release_kind = 0x202;
    mouse_release_at = mouse_press_at + 60u;
}

static void send_key_tap(DxBallUInt vk)
{
    push_message(0x100, vk, 0);
    push_message(0x101, vk, 0);
}

/* High-score arcade character picker for controller play */
static void name_entry_step_char(int delta)
{
    int len = (int)(sizeof(NAME_CHARSET) - 1);
    if (name_slot_active && dxball_score_name_length > 0) {
        name_char_index = (name_char_index + delta + len) % len;
        send_key_tap(8); /* backspace */
    } else {
        if (!name_slot_active) {
            name_char_index = (delta < 0) ? (len - 1) : 0;
        }
        name_slot_active = 1;
    }
    send_key_tap((DxBallUInt)(unsigned char)NAME_CHARSET[name_char_index]);
}

static void handle_controller_button_down(SDL_GameControllerButton btn)
{
    Uint32 now = SDL_GetTicks();
    if (input_debug_count < 12) {
        fprintf(stderr, "[dxball] Pad btn down=%d mode=%d paused=%d\n",
            (int)btn, (int)dxball_display_mode, (int)dxball_paused);
        ++input_debug_count;
    }

    /* Global Select+Start or Guide+Start clean exit combo */
    if ((pad_btn_select || pad_btn_guide) && pad_btn_start) {
        if (!combo_exit_armed) {
            combo_exit_armed = 1;
            quit_requested = 1;
            push_message(0x10, 0, 0);
        }
        return;
    }

    /* Ignore accidental presses within 220 ms of a screen mode switch */
    if (mode_change_guard_until && (int32_t)(now - mode_change_guard_until) < 0) {
        return;
    }

    /* Mode 4: Splash screen (any face/start/select advances) */
    if (dxball_display_mode == 4) {
        if (btn == SDL_CONTROLLER_BUTTON_A || btn == SDL_CONTROLLER_BUTTON_B ||
            btn == SDL_CONTROLLER_BUTTON_X || btn == SDL_CONTROLLER_BUTTON_Y ||
            btn == SDL_CONTROLLER_BUTTON_START || btn == SDL_CONTROLLER_BUTTON_BACK) {
            send_click_left();
        }
        return;
    }

    /* Mode 0: Main Menu */
    if (dxball_display_mode == 0) {
        switch (btn) {
        case SDL_CONTROLLER_BUTTON_A:
        case SDL_CONTROLLER_BUTTON_START:
            send_click_left();
            break;
        case SDL_CONTROLLER_BUTTON_Y:
            /* Open secret Board Editor (Ctrl + F1 = 0x70) */
            push_message(0x100, 0x11, 0);
            push_message(0x100, 0x70, 0);
            push_message(0x101, 0x70, 0);
            push_message(0x101, 0x11, 0);
            break;
        case SDL_CONTROLLER_BUTTON_BACK:
            send_key_tap(0x1b);
            break;
        default:
            break;
        }
        return;
    }

    /* Mode 3: Game Over & High Score Name Entry */
    if (dxball_display_mode == 3) {
        if (dxball_entering_score_name == 1) {
            switch (btn) {
            case SDL_CONTROLLER_BUTTON_DPAD_UP:
                name_entry_step_char(+1);
                name_repeat_dir = +1;
                name_repeat_next_ms = SDL_GetTicks() + 300;
                break;
            case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
                name_entry_step_char(-1);
                name_repeat_dir = -1;
                name_repeat_next_ms = SDL_GetTicks() + 300;
                break;
            case SDL_CONTROLLER_BUTTON_A:
            case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
                if (!name_slot_active) {
                    name_entry_step_char(0);
                } else {
                    name_slot_active = 0;
                    name_char_index = 0;
                    name_entry_step_char(0);
                }
                break;
            case SDL_CONTROLLER_BUTTON_B:
            case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
                send_key_tap(8);
                name_slot_active = 0;
                break;
            case SDL_CONTROLLER_BUTTON_X:
                /* Toggle UPPER / lower case */
                dxball_shift_pressed = 1 - dxball_shift_pressed;
                break;
            case SDL_CONTROLLER_BUTTON_START:
                if (dxball_score_name_length == 0) {
                    dxball_shift_pressed = 1;
                    send_key_tap('P');
                    dxball_shift_pressed = 0;
                    send_key_tap('L');
                    send_key_tap('A');
                    send_key_tap('Y');
                    send_key_tap('E');
                    send_key_tap('R');
                }
                send_key_tap(0x0d);
                name_slot_active = 0;
                break;
            case SDL_CONTROLLER_BUTTON_BACK:
                send_key_tap(0x1b);
                break;
            default:
                break;
            }
        } else {
            if (btn == SDL_CONTROLLER_BUTTON_A || btn == SDL_CONTROLLER_BUTTON_B ||
                btn == SDL_CONTROLLER_BUTTON_START) {
                send_click_left();
            } else if (btn == SDL_CONTROLLER_BUTTON_BACK) {
                send_key_tap(0x1b);
            }
        }
        return;
    }

    /* Mode 2: Secret Board Editor */
    if (dxball_display_mode == 2) {
        switch (btn) {
        case SDL_CONTROLLER_BUTTON_A:
            mouse_press_at = SDL_GetTicks();
            push_message(0x201, 0, 0);
            break;
        case SDL_CONTROLLER_BUTTON_B:
            mouse_press_at = SDL_GetTicks();
            push_message(0x204, 0, 0);
            break;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
            /* Hold L1 = Hold Ctrl for continuous brick painting */
            push_message(0x100, 0x11, 0);
            break;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
            send_key_tap(0xbb); /* Next board (+) */
            break;
        case SDL_CONTROLLER_BUTTON_X:
            send_key_tap('S'); /* Save boards */
            break;
        case SDL_CONTROLLER_BUTTON_Y:
            send_key_tap('L'); /* Load boards */
            break;
        case SDL_CONTROLLER_BUTTON_BACK:
            send_key_tap(0x1b);
            break;
        default:
            break;
        }
        return;
    }

    /* Mode 1: Gameplay */
    if (dxball_display_mode == 1) {
        if (dxball_paused == 1) {
            if (btn == SDL_CONTROLLER_BUTTON_START || btn == SDL_CONTROLLER_BUTTON_A ||
                btn == SDL_CONTROLLER_BUTTON_B) {
                send_key_tap('P');
            } else if (btn == SDL_CONTROLLER_BUTTON_BACK) {
                send_key_tap(0x1b);
            }
            return;
        }

        switch (btn) {
        case SDL_CONTROLLER_BUTTON_A:
        case SDL_CONTROLLER_BUTTON_B:
            send_click_left();
            last_fire_ms = SDL_GetTicks();
            break;
        case SDL_CONTROLLER_BUTTON_START:
            send_key_tap('P');
            break;
        case SDL_CONTROLLER_BUTTON_X:
            /* Play / cycle in-game random MDS music track (F5) */
            send_key_tap(0x74);
            break;
        case SDL_CONTROLLER_BUTTON_Y:
            /* Stop / mute in-game music (F6) */
            send_key_tap(0x75);
            break;
        case SDL_CONTROLLER_BUTTON_BACK:
            send_key_tap(0x1b);
            break;
        default:
            break;
        }
    }
}

static void handle_controller_button_up(SDL_GameControllerButton btn)
{
    if (dxball_display_mode == 3 &&
        (btn == SDL_CONTROLLER_BUTTON_DPAD_UP || btn == SDL_CONTROLLER_BUTTON_DPAD_DOWN)) {
        name_repeat_dir = 0;
    }
    if (dxball_display_mode == 2) {
        if (btn == SDL_CONTROLLER_BUTTON_A) {
            if ((SDL_GetTicks() - mouse_press_at) < 60u) {
                mouse_release_kind = 0x202;
                mouse_release_at = mouse_press_at + 60u;
            } else {
                push_message(0x202, 0, 0);
            }
        }
        if (btn == SDL_CONTROLLER_BUTTON_B) {
            if ((SDL_GetTicks() - mouse_press_at) < 60u) {
                mouse_release_kind = 0x205;
                mouse_release_at = mouse_press_at + 60u;
            } else {
                push_message(0x205, 0, 0);
            }
        }
        if (btn == SDL_CONTROLLER_BUTTON_LEFTSHOULDER) push_message(0x101, 0x11, 0);
    }
}

static void dispatch_polled_pad_edges(void)
{
    static const SDL_GameControllerButton map[15] = {
        SDL_CONTROLLER_BUTTON_A,
        SDL_CONTROLLER_BUTTON_B,
        SDL_CONTROLLER_BUTTON_X,
        SDL_CONTROLLER_BUTTON_Y,
        SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
        SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
        SDL_CONTROLLER_BUTTON_START,
        SDL_CONTROLLER_BUTTON_BACK,
        SDL_CONTROLLER_BUTTON_GUIDE,
        SDL_CONTROLLER_BUTTON_DPAD_UP,
        SDL_CONTROLLER_BUTTON_DPAD_DOWN,
        SDL_CONTROLLER_BUTTON_DPAD_LEFT,
        SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
        SDL_CONTROLLER_BUTTON_INVALID,
        SDL_CONTROLLER_BUTTON_INVALID
    };
    const int curr[15] = {
        pad_btn_a, pad_btn_b, pad_btn_x, pad_btn_y,
        pad_btn_l1, pad_btn_r1, pad_btn_start, pad_btn_select, pad_btn_guide,
        pad_dpad_up, pad_dpad_down, pad_dpad_left, pad_dpad_right,
        pad_btn_l2, pad_btn_r2
    };

    for (int i = 0; i < 13; ++i) {
        if (curr[i] && !prev_pad_btns[i]) {
            handle_controller_button_down(map[i]);
        } else if (!curr[i] && prev_pad_btns[i]) {
            handle_controller_button_up(map[i]);
        }
        prev_pad_btns[i] = curr[i];
    }
    prev_pad_btns[13] = curr[13];
    prev_pad_btns[14] = curr[14];
}

static void update_gamepad_controls(void)
{
    Uint32 now = SDL_GetTicks();
    if (dxball_display_mode != last_seen_mode) {
        last_seen_mode = dxball_display_mode;
        mode_change_guard_until = now + 220u;
    }

    if (last_control_update_ms == 0) {
        last_control_update_ms = now;
        poll_pad_axes_and_held();
        dispatch_polled_pad_edges();
        return;
    }
    Uint32 dt_ms = now - last_control_update_ms;
    if (dt_ms < 8u) return;
    if (dt_ms > 50u) dt_ms = 50u;
    last_control_update_ms = now;
    double dt_frames = (double)dt_ms / 16.6666667;

    poll_pad_axes_and_held();
    dispatch_polled_pad_edges();

    /* Reset combo latches when released */
    if (!((pad_btn_select || pad_btn_guide) && pad_btn_start)) {
        combo_exit_armed = 0;
    }

    /* L2 + R2 together toggles 4:3 Pixel-Perfect <-> Fullscreen Stretch */
    if (pad_btn_l2 && pad_btn_r2) {
        if (!combo_aspect_armed) {
            combo_aspect_armed = 1;
            stretch_mode = !stretch_mode;
            apply_aspect_mode();
        }
    } else {
        combo_aspect_armed = 0;
    }

    /* Track entering/leaving High Score Name Entry */
    int entering = (dxball_display_mode == 3 && dxball_entering_score_name == 1);
    if (entering && !name_entry_was_active) {
        name_char_index = 0;
        name_slot_active = 0;
        name_repeat_dir = 0;
        dxball_shift_pressed = 1; /* Default UPPERCASE initials on handheld */
    }
    name_entry_was_active = entering;

    if (entering) {
        int dir = name_repeat_dir;
        if (dir == 0) {
            if (pad_ly < -0.55) dir = +1;
            else if (pad_ly > 0.55) dir = -1;
        }
        if (dir != 0 && (int32_t)(now - name_repeat_next_ms) >= 0) {
            name_entry_step_char(dir);
            name_repeat_next_ms = now + 140;
        }
        return;
    }

    /* Editor L2 = Previous Board (-) trigger */
    static int editor_l2_prev = 0;
    if (dxball_display_mode == 2) {
        if (pad_btn_l2 && !editor_l2_prev) {
            send_key_tap(0xbd);
        }
        editor_l2_prev = pad_btn_l2;
    } else {
        editor_l2_prev = 0;
    }

    /* Gameplay paddle movement (Mode 1, unpaused) */
    if (dxball_display_mode == 1 && dxball_paused == 0) {
        double mult = 1.0;
        if (pad_btn_l1 || pad_btn_l2) mult = 0.45;
        else if (pad_btn_r1 || pad_btn_r2) mult = 1.75;

        double vx = 0.0;

        /* D-Pad with smooth 4-frame acceleration ramp for crisp nudges + wide saves */
        int dpad_dir = (pad_dpad_right ? 1 : 0) - (pad_dpad_left ? 1 : 0);
        if (dpad_dir != 0) {
            if (dpad_hold_frames < 8) ++dpad_hold_frames;
            double ramp = 5.5 + 5.0 * ((double)dpad_hold_frames / 8.0);
            vx += (double)dpad_dir * ramp * mult;
        } else {
            dpad_hold_frames = 0;
        }

        /* Left Analog Stick: quadratic curve for precision center + fast edges */
        if (fabs(pad_lx) > 0.12) {
            double sign = pad_lx > 0.0 ? 1.0 : -1.0;
            double t = (fabs(pad_lx) - 0.12) / 0.88;
            if (t > 1.0) t = 1.0;
            vx += sign * (2.5 + 11.5 * (0.4 * t + 0.6 * t * t)) * mult;
        }

        /* Right Analog Stick: fast turbo sweep on dual-stick handhelds */
        if (fabs(pad_rx) > 0.15) {
            double sign = pad_rx > 0.0 ? 1.0 : -1.0;
            double t = (fabs(pad_rx) - 0.15) / 0.85;
            if (t > 1.0) t = 1.0;
            vx += sign * (5.0 + 16.0 * t) * mult;
        }

        if (fabs(vx) > 0.001) {
            if (!cursor_initialized) {
                cursor_x = (double)(dxball_paddle_x > 0 ? dxball_paddle_x : 320);
                cursor_y = 450.0;
                cursor_initialized = 1;
            }
            cursor_x += vx * dt_frames;
            int half_w = dxball_paddle_width > 0 ? (dxball_paddle_width / 2) : 32;
            double min_x = (double)(21 + half_w);
            double max_x = (double)(618 - half_w);
            if (cursor_x < min_x) cursor_x = min_x;
            if (cursor_x > max_x) cursor_x = max_x;
            dxball_mouse_x = (DxBallInt)(cursor_x + 0.5);
            push_message(0x200, 0, 0);
        }

        /* Comfortable auto-fire while holding A/B with shooting paddle */
        if ((pad_btn_a || pad_btn_b) && dxball_bonus_8_active == 1 &&
            (now - last_fire_ms) >= 140u) {
            send_click_left();
            last_fire_ms = now;
        }
        return;
    }

    /* Board Editor 2D cursor navigation (Mode 2) */
    if (dxball_display_mode == 2) {
        double speed = pad_btn_r2 ? 9.0 : 4.5;
        double vx = (double)((pad_dpad_right ? 1 : 0) - (pad_dpad_left ? 1 : 0)) * speed;
        double vy = (double)((pad_dpad_down ? 1 : 0) - (pad_dpad_up ? 1 : 0)) * speed;
        if (fabs(pad_lx) > 0.15) vx += pad_lx * speed * 1.4;
        if (fabs(pad_ly) > 0.15) vy += pad_ly * speed * 1.4;
        if (fabs(vx) > 0.001 || fabs(vy) > 0.001) {
            cursor_x += vx * dt_frames;
            cursor_y += vy * dt_frames;
            if (cursor_x < 8.0) cursor_x = 8.0;
            if (cursor_x > 599.0) cursor_x = 599.0;
            if (cursor_y < 8.0) cursor_y = 8.0;
            if (cursor_y > 447.0) cursor_y = 447.0;
            dxball_mouse_x = (DxBallInt)(cursor_x + 0.5);
            dxball_mouse_y = (DxBallInt)(cursor_y + 0.5);
            push_message(0x200, 0, 0);
        }
    }
}

static void toggle_mouse_capture(void)
{
    if (!windowed_mode) return;
    mouse_confined = !mouse_confined;
    SDL_SetWindowGrab(window, mouse_confined ? SDL_TRUE : SDL_FALSE);
    SDL_ShowCursor(mouse_confined ? SDL_DISABLE : SDL_ENABLE);
}

static void activate_cheat(int slot)
{
    if (dxball_display_mode != 1 || dxball_paused != 0) return;
    if (slot == 5) {
        dxball_destroy_hard_tiles = 1;
        return;
    }
    if (slot < 1 || slot > 4) return;
    DxBallInt prev = dxball_control_pressed;
    dxball_control_pressed = 1;
    dxball_game_key((char)(0x6f + slot));
    dxball_control_pressed = prev;
}

static DxBallUInt virtual_key(SDL_Keycode key)
{
    if (key >= SDLK_a && key <= SDLK_z) return (DxBallUInt)('A' + key - SDLK_a);
    if (key >= SDLK_0 && key <= SDLK_9) return (DxBallUInt)key;
    if (key >= SDLK_F1 && key <= SDLK_F12) return 0x70u + (DxBallUInt)(key - SDLK_F1);
    switch (key) {
    case SDLK_LCTRL: case SDLK_RCTRL: return 0x11;
    case SDLK_LSHIFT: case SDLK_RSHIFT: return 0x10;
    case SDLK_ESCAPE: return 0x1b;
    case SDLK_SPACE: return ' ';
    case SDLK_BACKSPACE: return 8;
    case SDLK_RETURN: case SDLK_KP_ENTER: return 0x0d;
    case SDLK_EQUALS: case SDLK_PLUS: case SDLK_KP_PLUS: return 0xbb;
    case SDLK_MINUS: case SDLK_KP_MINUS: return 0xbd;
    case SDLK_LEFT: return 0x25;
    case SDLK_UP: return 0x26;
    case SDLK_RIGHT: return 0x27;
    case SDLK_DOWN: return 0x28;
    default: return 0;
    }
}

static void collect_events(void)
{
    static int signal_close_sent = 0;
    if (quit_requested && !signal_close_sent) {
        signal_close_sent = 1;
        push_message(0x10, 0, 0);
    }
    SDL_Event event;
    if (mouse_release_kind && (int32_t)(SDL_GetTicks() - mouse_release_at) >= 0) {
        push_message(mouse_release_kind, 0, 0);
        mouse_release_kind = 0;
    }
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
        case SDL_QUIT:
            quit_requested = 1;
            push_message(0x10, 0, 0);
            break;
        case SDL_CONTROLLERDEVICEADDED:
            open_controller_index(event.cdevice.which);
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            close_controller_id(event.cdevice.which);
            break;
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP:
        case SDL_JOYBUTTONDOWN:
            /* Handled uniformly via rising/falling edge polling in dispatch_polled_pad_edges()
               so buttons work even on fbdev/Mali drivers that omit window focus flags. */
            break;
        case SDL_KEYDOWN:
            if (event.key.repeat) break;
            if (event.key.keysym.sym == SDLK_F11) {
                stretch_mode = !stretch_mode;
                apply_aspect_mode();
                break;
            }
            if (event.key.keysym.sym == SDLK_F12) {
                toggle_mouse_capture();
                break;
            }
            if (event.key.keysym.mod & KMOD_CTRL) {
                if (event.key.keysym.sym >= SDLK_1 && event.key.keysym.sym <= SDLK_5) {
                    activate_cheat((int)(event.key.keysym.sym - SDLK_0));
                    break;
                }
                if (event.key.keysym.sym == SDLK_F5) {
                    activate_cheat(5);
                    break;
                }
            }
            if (virtual_key(event.key.keysym.sym)) {
                push_message(0x100, virtual_key(event.key.keysym.sym), 0);
            }
            break;
        case SDL_KEYUP:
            if (virtual_key(event.key.keysym.sym)) {
                push_message(0x101, virtual_key(event.key.keysym.sym), 0);
            }
            break;
        case SDL_MOUSEMOTION:
            if (stretch_mode) {
                float lx, ly;
                window_to_logical(event.motion.x, event.motion.y, &lx, &ly);
                cursor_x = (double)lx;
                cursor_y = (double)ly;
            } else {
                /* SDL_RenderSetLogicalSize already scales motion coordinates */
                cursor_x = (double)event.motion.x;
                cursor_y = (double)event.motion.y;
            }
            cursor_initialized = 1;
            push_message(0x200, 0, 0);
            break;
        case SDL_MOUSEBUTTONDOWN:
            mouse_press_at = SDL_GetTicks();
            if (event.button.button == SDL_BUTTON_LEFT) push_message(0x201, 0, 0);
            if (event.button.button == SDL_BUTTON_RIGHT) push_message(0x204, 0, 0);
            break;
        case SDL_MOUSEBUTTONUP:
            {
                DxBallUInt kind = event.button.button == SDL_BUTTON_LEFT ? 0x202u :
                    (event.button.button == SDL_BUTTON_RIGHT ? 0x205u : 0u);
                if (kind && (SDL_GetTicks() - mouse_press_at) < 30u) {
                    mouse_release_kind = kind;
                    mouse_release_at = SDL_GetTicks() + 30u;
                } else if (kind) {
                    push_message(kind, 0, 0);
                }
            }
            break;
        case SDL_WINDOWEVENT:
            if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) push_message(0x1c, 1, 0);
            if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST && windowed_mode) push_message(0x1c, 0, 0);
            if (event.window.event == SDL_WINDOWEVENT_CLOSE) {
                quit_requested = 1;
                push_message(0x10, 0, 0);
            }
            break;
        default:
            break;
        }
    }
}

static DxBallInt DXBALL_DDCALL cursor_position(DxBallPoint *point)
{
    if (!cursor_initialized) {
        int x = 320, y = 240;
        float lx = 320.0f, ly = 240.0f;
        SDL_GetMouseState(&x, &y);
        window_to_logical(x, y, &lx, &ly);
        cursor_x = (double)lx;
        cursor_y = (double)ly;
        if (cursor_x < 1.0 && cursor_y < 1.0) {
            cursor_x = 320.0;
            cursor_y = 240.0;
        }
        cursor_initialized = 1;
    }
    point->x = (DxBallInt)(cursor_x + 0.5);
    point->y = (DxBallInt)(cursor_y + 0.5);
    return 1;
}

static DxBallInt DXBALL_DDCALL set_cursor_position(DxBallInt x, DxBallInt y)
{
    cursor_x = (double)x;
    cursor_y = (double)y;
    cursor_initialized = 1;
    if (windowed_mode && mouse_confined && window) {
        int wx, wy;
        logical_to_window(x, y, &wx, &wy);
        SDL_WarpMouseInWindow(window, wx, wy);
    }
    return 1;
}

static DxBallInt DXBALL_DDCALL peek_message(DxBallMessage *message, DxBallHandle window_handle,
    DxBallUInt first, DxBallUInt last, DxBallUInt remove)
{
    (void)message;
    (void)window_handle;
    (void)first;
    (void)last;
    (void)remove;
    collect_events();
    update_gamepad_controls();
    /* When paused, core's game_frame returns early without flipping; pace here
       so the animated PAUSED palette shimmer runs smoothly with minimal CPU. */
    if (dxball_paused == 1 && (SDL_GetTicks() - last_present_ms) >= 16u) {
        pace_frame(1);
    }
    return message_head != message_tail;
}

static DxBallInt DXBALL_DDCALL get_message(DxBallMessage *message, DxBallHandle window_handle,
    DxBallUInt first, DxBallUInt last)
{
    (void)window_handle;
    (void)first;
    (void)last;
    if (message_head == message_tail) return 1;
    *message = messages[message_head];
    message_head = (message_head + 1) % 128;
    return message->message == 0x12u ? 0 : 1;
}

static DxBallInt DXBALL_DDCALL wait_message(void)
{
    SDL_Delay(10);
    collect_events();
    update_gamepad_controls();
    return 1;
}

static DxBallInt DXBALL_DDCALL translate_message(const DxBallMessage *message)
{
    (void)message;
    return 1;
}

static DxBallWindowResult DXBALL_DDCALL dispatch_message(const DxBallMessage *message)
{
    return game_proc(message->window, message->message, message->wparam, message->lparam);
}

static DxBallWindowResult DXBALL_DDCALL default_proc(DxBallHandle handle, DxBallUInt kind,
    DxBallHandle wparam, DxBallWindowResult lparam)
{
    (void)handle;
    (void)wparam;
    (void)lparam;
    if (kind == 0x10u) push_message(2, 0, 0);
    return 0;
}

static DxBallInt DXBALL_DDCALL post_message(DxBallHandle handle, DxBallUInt kind,
    DxBallHandle wparam, DxBallWindowResult lparam)
{
    (void)handle;
    push_message(kind, wparam, lparam);
    return 1;
}

static void DXBALL_DDCALL post_quit(DxBallInt result)
{
    push_message(0x12, (DxBallHandle)result, 0);
    running = 0;
}

static DxBallHandle DXBALL_DDCALL load_icon(DxBallHandle instance, DxBallHandle name)
{
    (void)instance;
    (void)name;
    return 1;
}

static DxBallHandle DXBALL_DDCALL stock_object(DxBallInt number)
{
    (void)number;
    return 1;
}

static DxBallUInt DXBALL_DDCALL register_class(const DxBallWindowClass *klass)
{
    game_proc = klass->procedure;
    return 1;
}

static DxBallHandle DXBALL_DDCALL create_window(DxBallUInt ex, const char *klass, const char *title,
    DxBallUInt style, DxBallInt x, DxBallInt y, DxBallInt width, DxBallInt height,
    DxBallHandle parent, DxBallHandle menu, DxBallHandle instance, void *param)
{
    (void)ex;
    (void)klass;
    (void)style;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)parent;
    (void)menu;
    (void)instance;
    (void)param;

    const char *env_win = getenv("DXBALL_WINDOWED");
    if (env_win && env_win[0] == '1') windowed_mode = 1;
    const char *env_stretch = getenv("DXBALL_STRETCH");
    if (env_stretch && env_stretch[0] == '1') stretch_mode = 1;

    if (windowed_mode) {
        window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
            1280, 960, SDL_WINDOW_RESIZABLE | SDL_WINDOW_SHOWN);
    } else {
        window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
            0, 0, SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_SHOWN);
        if (!window) {
            int dw = 640, dh = 480;
            const char *ew = getenv("DISPLAY_WIDTH");
            const char *eh = getenv("DISPLAY_HEIGHT");
            if (ew && atoi(ew) >= 320) dw = atoi(ew);
            if (eh && atoi(eh) >= 240) dh = atoi(eh);
            window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                dw, dh, SDL_WINDOW_FULLSCREEN | SDL_WINDOW_SHOWN);
        }
        if (!window) {
            window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                640, 480, SDL_WINDOW_SHOWN);
        }
    }
    if (!window) {
        fprintf(stderr, "[dxball] SDL_CreateWindow failed: %s\n", SDL_GetError());
        return 0;
    }

    if (windowed_mode) {
        SDL_SetWindowGrab(window, SDL_TRUE);
    }
    SDL_ShowCursor(SDL_DISABLE);

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, stretch_mode ? "1" : "0");
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
    }
    if (!renderer) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!renderer) {
        fprintf(stderr, "[dxball] SDL_CreateRenderer failed: %s\n", SDL_GetError());
        return 0;
    }

    apply_aspect_mode();
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING, 640, 480);
    if (!texture) {
        fprintf(stderr, "[dxball] SDL_CreateTexture failed: %s\n", SDL_GetError());
        return 0;
    }

    return (DxBallHandle)window;
}

static DxBallInt DXBALL_DDCALL show_window(DxBallHandle handle, DxBallInt show)
{
    (void)handle;
    if (windowed_mode && window) {
        if (show) SDL_ShowWindow(window);
        else SDL_HideWindow(window);
    }
    return 1;
}

static DxBallInt DXBALL_DDCALL update_window(DxBallHandle handle)
{
    (void)handle;
    present_now();
    return 1;
}

static DxBallHandle DXBALL_DDCALL set_focus(DxBallHandle handle)
{
    if (window) SDL_RaiseWindow(window);
    return handle;
}

static DxBallInt DXBALL_DDCALL destroy_window(DxBallHandle handle)
{
    (void)handle;
    push_message(2, 0, 0);
    return 1;
}

static DxBallInt DXBALL_DDCALL message_box(DxBallHandle handle, const char *message,
    const char *title, DxBallUInt flags)
{
    (void)handle;
    (void)flags;
    fprintf(stderr, "[dxball] %s: %s\n", title ? title : "DX-Ball", message ? message : "");
    return 6;
}

static DxBallHandle DXBALL_DDCALL set_cursor(DxBallHandle handle)
{
    (void)handle;
    return 0;
}

static DxBallHandle DXBALL_DDCALL set_capture(DxBallHandle handle)
{
    (void)handle;
    return 0;
}

static DxBallInt DXBALL_DDCALL release_capture(void)
{
    return 1;
}

static DxBallHandle DXBALL_DDCALL open_semaphore(DxBallUInt access_mode,
    DxBallInt inherit, const char *name)
{
    (void)access_mode;
    (void)inherit;
    (void)name;
    return 0;
}

static DxBallHandle DXBALL_DDCALL create_semaphore(const DxBallSecurityAttributes *attr,
    DxBallInt initial, DxBallInt maximum, const char *name)
{
    (void)attr;
    (void)initial;
    (void)maximum;
    (void)name;
    return 1;
}

/* Report Win95 platform=1 so dxball_detect_clock() uses timeGetTime() (32-bit ms,
   wraps after 49.7 days) instead of truncating Linux 1 GHz nanoseconds at 4.29s! */
static DxBallInt DXBALL_DDCALL version_info(DxBallVersionInfo *version)
{
    version->major = 4;
    version->minor = 0;
    version->platform = 1;
    return 1;
}

static DxBallUInt DXBALL_DDCALL time_ms(void)
{
    return SDL_GetTicks();
}

static DxBallInt DXBALL_DDCALL counter_frequency(DxBallCounter *counter)
{
    counter->low = 1000u;
    counter->high = 0;
    return 1;
}

static DxBallInt DXBALL_DDCALL counter_now(DxBallCounter *counter)
{
    counter->low = SDL_GetTicks();
    counter->high = 0;
    return 1;
}

static DxBallInt DXBALL_DDCALL muldiv(DxBallInt value, DxBallInt factor, DxBallInt divisor)
{
    return divisor ? (DxBallInt)((int64_t)value * factor / divisor) : 0;
}

static DxBallHandle DXBALL_DDCALL file_create(const char *path, DxBallUInt access_mode,
    DxBallUInt share, void *security, DxBallUInt creation, DxBallUInt flags,
    DxBallHandle template_handle)
{
    (void)access_mode;
    (void)share;
    (void)security;
    (void)creation;
    (void)flags;
    (void)template_handle;
    FILE *file = dxball_pm_fopen_ci(path, "rb");
    return file ? (DxBallHandle)file : (DxBallHandle)-1;
}

static DxBallUInt DXBALL_DDCALL file_size(DxBallHandle handle, DxBallUInt *high)
{
    FILE *file = (FILE *)handle;
    long position = ftell(file);
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fseek(file, position, SEEK_SET);
    if (high) *high = 0;
    return size >= 0 ? (DxBallUInt)size : (DxBallUInt)-1;
}

static DxBallInt DXBALL_DDCALL file_read(DxBallHandle handle, void *buffer,
    DxBallUInt bytes, DxBallUInt *read_count, void *overlap)
{
    (void)overlap;
    size_t count = fread(buffer, 1, bytes, (FILE *)handle);
    if (read_count) *read_count = (DxBallUInt)count;
    return 1;
}

static DxBallInt DXBALL_DDCALL file_close(DxBallHandle handle)
{
    if (handle != 1 && handle != 0 && handle != (DxBallHandle)-1) {
        fclose((FILE *)handle);
    }
    return 1;
}

static void *DXBALL_DDCALL local_alloc(DxBallUInt flags, size_t size)
{
    (void)flags;
    return calloc(1, size);
}

static void *DXBALL_DDCALL local_free(void *pointer)
{
    free(pointer);
    return NULL;
}

static void bind_portmaster(void)
{
    draw_device.vtable = &draw_methods;
    dxball_draw_factory_backend = create_draw;
    dxball_window_get_cursor_pos = cursor_position;
    dxball_window_peek_message = peek_message;
    dxball_window_wait_message = wait_message;
    dxball_window_get_message = get_message;
    dxball_window_translate_message = translate_message;
    dxball_window_dispatch_message = dispatch_message;
    dxball_window_default_window_proc = default_proc;
    dxball_window_post_message = post_message;
    dxball_window_post_quit_message = post_quit;
    dxball_window_set_cursor = set_cursor;
    dxball_window_set_capture = set_capture;
    dxball_window_release_capture = release_capture;
    dxball_window_get_version_ex = version_info;
    dxball_window_load_icon = load_icon;
    dxball_window_load_cursor = load_icon;
    dxball_window_stock_object = stock_object;
    dxball_window_register_class = register_class;
    dxball_window_create_window_ex = create_window;
    dxball_window_show_window = show_window;
    dxball_window_update_window = update_window;
    dxball_window_set_focus = set_focus;
    dxball_window_destroy_window = destroy_window;
    dxball_window_message_box = message_box;
    dxball_window_open_semaphore = open_semaphore;
    dxball_window_create_semaphore = create_semaphore;
    dxball_clock_ops.time_ms = time_ms;
    dxball_clock_ops.frequency = counter_frequency;
    dxball_clock_ops.counter = counter_now;
    dxball_time_get_time = time_ms;
    dxball_query_performance_frequency = counter_frequency;
    dxball_query_performance_counter = counter_now;
    dxball_set_cursor_position = set_cursor_position;
    dxball_raster_ops.muldiv = muldiv;
    dxball_file_create = file_create;
    dxball_file_size = file_size;
    dxball_file_read = file_read;
    dxball_file_close = file_close;
    dxball_local_alloc = local_alloc;
    dxball_local_free = local_free;
    dxball_sound_api.create_device = dxball_sdl_sound_create;
    dxball_display_buffer_count = 1;
    dxball_clip_regions = 0;
    dxball_wait_vertical_blank = 1;
    dxball_application_active = 1;
}

static int verify_music_tracks(void)
{
    static const char *const tracks[] = {
        "12flight.mds", "acker-gs.mds", "brain.mds",
        "ethno_pa.mds", "freebee.mds", "gmfigaro.mds"
    };
    float pcm[4800 * 2];
    for (size_t i = 0; i < sizeof(tracks) / sizeof(tracks[0]); ++i) {
        if (!dxball_load_music(tracks[i], 1)) {
            fprintf(stderr, "FAIL: cannot decode %s\n", tracks[i]);
            return 1;
        }
        memset(pcm, 0, sizeof(pcm));
        double peak = 0.0;
        int nonzero = 0;
        /* Render 2 seconds in 100 ms chunks */
        for (int chunk = 0; chunk < 20; ++chunk) {
            memset(pcm, 0, sizeof(pcm));
            dxball_sdl_music_mix(pcm, 4800, 48000);
            for (int s = 0; s < 4800 * 2; ++s) {
                float v = pcm[s];
                if (!isfinite(v)) {
                    fprintf(stderr, "FAIL: non-finite sample in %s\n", tracks[i]);
                    dxball_close_music();
                    return 1;
                }
                double a = fabs((double)v);
                if (a > 1e-5) ++nonzero;
                if (a > peak) peak = a;
            }
        }
        dxball_close_music();
        if (nonzero == 0) {
            fprintf(stderr, "FAIL: silent output for %s\n", tracks[i]);
            return 1;
        }
        printf("OK %-14s nonzero=%d peak=%.4f\n", tracks[i], nonzero, peak);
    }
    puts("All 6 MDS tracks decoded and synthesized cleanly.");
    return 0;
}

static int verify_required_assets(void)
{
    static const char *const files[] = {
        "default.bds", "bigbolt.pcx", "highscor.pcx", "intro.pcx",
        "mainmenu.pcx", "mbbkgrnd.pcx", "candy.sbk", "chisel2.sbk",
        "mainmenu.sbk", "mball2.sbk", "sfont.sbk", "sysfont.sbk", "thefont.sbk",
        "12flight.mds", "acker-gs.mds", "brain.mds", "ethno_pa.mds",
        "freebee.mds", "gmfigaro.mds",
        "ao-laser.wav", "bang.wav", "bassdrum.wav", "boing.wav", "byeball.wav",
        "effect.wav", "effect2.wav", "fanfare.wav", "glass.wav", "gunfire.wav",
        "humm.wav", "orchblas.wav", "orchestr.wav", "padexplo.wav", "peow!.wav",
        "ricochet.wav", "saucer.wav", "sweepdow.wav", "swordswi.wav", "tank.wav",
        "thudclap.wav", "voltage.wav", "whine.wav", "wowpulse.wav",
        "xploshor.wav", "xplosht1.wav"
    };
    int missing = 0;
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i) {
        FILE *f = dxball_pm_fopen_ci(files[i], "rb");
        if (!f) {
            fprintf(stderr, "MISSING: %s\n", files[i]);
            ++missing;
        } else {
            fclose(f);
        }
    }
    if (missing > 0) {
        fprintf(stderr, "FAIL: %d required asset(s) missing.\n", missing);
        return 1;
    }
    printf("OK: all %zu required DX-Ball v1.07 assets present.\n",
        sizeof(files) / sizeof(files[0]));
    return 0;
}

int main(int argc, char **argv)
{
    int verify_music = argc > 1 && strcmp(argv[1], "--verify-music") == 0;
    int verify_assets = argc > 1 && strcmp(argv[1], "--verify-assets") == 0;
    const char *assets = (verify_music || verify_assets) ?
        (argc > 2 ? argv[2] : "gamedata") :
        (argc > 1 ? argv[1] : "gamedata");

    if (chdir(assets) != 0) {
        perror(assets);
        return 1;
    }

    if (verify_assets) {
        return verify_required_assets();
    }
    if (verify_music) {
        return verify_music_tracks();
    }

    {
        FILE *probe1 = dxball_pm_fopen_ci("intro.pcx", "rb");
        FILE *probe2 = dxball_pm_fopen_ci("default.bds", "rb");
        int ok = (probe1 != NULL && probe2 != NULL);
        if (probe1) fclose(probe1);
        if (probe2) fclose(probe2);
        if (!ok) {
            fprintf(stderr, "[dxball] Missing DX-Ball assets in %s\n", assets);
            return 1;
        }
    }

#if !defined(_WIN32)
    /* Ensure score.dat is writable so high scores persist cleanly */
    if (access("score.dat", F_OK) == 0) {
        (void)chmod("score.dat", 0666);
    }
#endif

    /* Allow controller/joystick input even when fbdev/Mali doesn't report window focus */
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_AUDIO |
                 SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) {
        fprintf(stderr, "[dxball] SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    const char *db_path = getenv("SDL_GAMECONTROLLERDB");
    if (db_path && db_path[0]) {
        SDL_GameControllerAddMappingsFromFile(db_path);
    }

    init_controllers();
    bind_portmaster();
    signal(SIGTERM, handle_termination_signal);
    signal(SIGINT, handle_termination_signal);

    int result = (int)dxball_win_main(1, 0, 0, 5);

    close_all_controllers();
    if (texture) SDL_DestroyTexture(texture);
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    dxball_sdl_sound_close();
    SDL_Quit();
    return result;
}
