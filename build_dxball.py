import concurrent.futures
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(r"C:\Users\lpriy\.gemini\antigravity\scratch\dxball-portmaster")
UPSTREAM = ROOT / "_upstream"
SRC_PM = ROOT / "src_pm"
TOOLCHAIN = ROOT / "_toolchain"
ZIG = TOOLCHAIN / "zig-windows-x86_64-0.13.0" / "zig.exe"
SDL_DIR = TOOLCHAIN / "SDL2-2.30.11" / "x86_64-w64-mingw32"
SDL_INC = SDL_DIR / "include" / "SDL2"
BUILD = ROOT / "build"

CORE_C_FILES = [
    "src/allocator.c",
    "src/runtime_absolute.c",
    "src/random.c",
    "src/allocator_host.c",
    "src/boards.c",
    "src/bitmap.c",
    "src/gameplay.c",
    "src/effects.c",
    "src/particles.c",
    "src/geometry.c",
    "src/paddle.c",
    "src/round.c",
    "src/trig.c",
    "src/core.c",
    "src/platform.c",
    "src/platform_host.c",
    "src/startup.c",
    "src/ui.c",
    "src/gameover.c",
    "src/editor.c",
    "src/file.c",
    "src/memory.c",
    "src/sound.c",
    "src/runtime_text_host.c",
    "src/directx_factory_host.c",
]

CORE_CPP_FILES = [
    "src/resources.cpp",
    "src/blt_keyed_sprite.cpp",
    "src/blt_sprite.cpp",
    "src/capture_sprite.cpp",
    "src/draw_keyed_sprite.cpp",
    "src/draw_rotated_sprite.cpp",
    "src/draw_sprite.cpp",
    "src/glyphs.cpp",
    "src/load_live_palette.cpp",
    "src/load_saved_palette.cpp",
    "src/load_surface_palette.cpp",
    "src/load_sprite_bank.cpp",
    "src/release_sprite.cpp",
    "src/release_sprite_bank.cpp",
    "src/select_font_bank.cpp",
    "src/select_sprite_bank.cpp",
    "src/stretch_keyed_sprite.cpp",
    "src/rotation.cpp",
    "src/raster.cpp",
    "src/fill_polygon.cpp",
    "src/fill_polygon_clipped.cpp",
    "src/raster_host.cpp",
    "src/list_initializers.cpp",
    "src/bonuses.cpp",
    "src/balls.cpp",
    "src/runtime.cpp",
    "src/paddle_render.cpp",
    "src/clock.cpp",
    "src/round_reset.cpp",
    "src/display.cpp",
    "src/last_brick.cpp",
    "src/frame_wait.cpp",
    "src/device.cpp",
    "src/drawing_primitives.cpp",
    "src/intro.cpp",
]

WRAPV_FILES = {
    "src/runtime_absolute.c",
    "src/resources.cpp",
    "src/rotation.cpp",
    "src/blt_keyed_sprite.cpp",
    "src/blt_sprite.cpp",
    "src/capture_sprite.cpp",
    "src/draw_keyed_sprite.cpp",
    "src/draw_rotated_sprite.cpp",
    "src/draw_sprite.cpp",
    "src/glyphs.cpp",
    "src/load_live_palette.cpp",
    "src/load_saved_palette.cpp",
    "src/load_sprite_bank.cpp",
    "src/load_surface_palette.cpp",
    "src/release_sprite.cpp",
    "src/release_sprite_bank.cpp",
    "src/select_font_bank.cpp",
    "src/select_sprite_bank.cpp",
    "src/stretch_keyed_sprite.cpp",
}

SDL2_STUB_SYMBOLS = [
    "SDL_Init",
    "SDL_Quit",
    "SDL_GetError",
    "SDL_SetHint",
    "SDL_CreateWindow",
    "SDL_DestroyWindow",
    "SDL_ShowWindow",
    "SDL_HideWindow",
    "SDL_RaiseWindow",
    "SDL_SetWindowGrab",
    "SDL_GetWindowSize",
    "SDL_CreateRenderer",
    "SDL_DestroyRenderer",
    "SDL_RenderSetLogicalSize",
    "SDL_SetRenderDrawColor",
    "SDL_RenderClear",
    "SDL_RenderCopy",
    "SDL_RenderPresent",
    "SDL_CreateTexture",
    "SDL_DestroyTexture",
    "SDL_UpdateTexture",
    "SDL_PollEvent",
    "SDL_ShowCursor",
    "SDL_GetMouseState",
    "SDL_WarpMouseInWindow",
    "SDL_GetTicks",
    "SDL_Delay",
    "SDL_GetPerformanceFrequency",
    "SDL_GetPerformanceCounter",
    "SDL_OpenAudioDevice",
    "SDL_CloseAudioDevice",
    "SDL_PauseAudioDevice",
    "SDL_LockAudioDevice",
    "SDL_UnlockAudioDevice",
    "SDL_NumJoysticks",
    "SDL_IsGameController",
    "SDL_GameControllerOpen",
    "SDL_GameControllerClose",
    "SDL_GameControllerName",
    "SDL_GameControllerGetJoystick",
    "SDL_GameControllerGetButton",
    "SDL_GameControllerGetAxis",
    "SDL_GameControllerMapping",
    "SDL_GameControllerUpdate",
    "SDL_GameControllerAddMappingsFromRW",
    "SDL_free",
    "SDL_RWFromFile",
    "SDL_JoystickOpen",
    "SDL_JoystickClose",
    "SDL_JoystickName",
    "SDL_JoystickInstanceID",
    "SDL_JoystickGetDeviceInstanceID",
    "SDL_JoystickGetHat",
    "SDL_JoystickGetAxis",
    "SDL_JoystickGetButton",
]


def make_env():
    env = os.environ.copy()
    gcache = BUILD / "zig-global-cache"
    lcache = BUILD / "zig-local-cache"
    tmp = BUILD / "tmp"
    gcache.mkdir(parents=True, exist_ok=True)
    lcache.mkdir(parents=True, exist_ok=True)
    tmp.mkdir(parents=True, exist_ok=True)
    env["ZIG_GLOBAL_CACHE_DIR"] = str(gcache)
    env["ZIG_LOCAL_CACHE_DIR"] = str(lcache)
    env["TMP"] = str(tmp)
    env["TEMP"] = str(tmp)
    return env


def run(cmd, cwd=None):
    res = subprocess.run(cmd, cwd=cwd, env=make_env(), text=True, capture_output=True)
    if res.returncode != 0:
        print("FAILED:", " ".join(str(x) for x in cmd), file=sys.stderr)
        if res.stdout:
            print(res.stdout, file=sys.stderr)
        if res.stderr:
            print(res.stderr, file=sys.stderr)
        sys.exit(res.returncode)
    return res


def build_sdl2_stub(stub_dir: Path):
    stub_dir.mkdir(parents=True, exist_ok=True)
    stub_c = stub_dir / "sdl2_stub.c"
    lines = ["#include <stddef.h>"]
    for sym in SDL2_STUB_SYMBOLS:
        lines.append(f"__attribute__((visibility(\"default\"))) void {sym}(void) {{}}")
    stub_c.write_text("\n".join(lines) + "\n", encoding="utf-8")
    stub_so = stub_dir / "libSDL2-2.0.so.0"
    run([
        str(ZIG), "cc",
        "-target", "aarch64-linux-gnu.2.17",
        "-shared", "-fPIC", "-nostdlib",
        "-Wl,-soname,libSDL2-2.0.so.0",
        "-o", str(stub_so),
        str(stub_c),
    ])
    print("Built aarch64 SDL2 stub:", stub_so)
    return stub_so


def compile_target(target_name: str, zig_target: str, is_windows: bool):
    out_dir = BUILD / target_name
    obj_dir = out_dir / "obj"
    obj_dir.mkdir(parents=True, exist_ok=True)

    common_flags = [
        "-target", zig_target,
        "-O2",
        "-fno-sanitize=undefined",
        "-fsigned-char",
        "-I", str(UPSTREAM / "src"),
        "-I", str(SDL_INC),
    ]
    if not is_windows:
        common_flags += ["-fvisibility=hidden", "-fPIE"]
    else:
        common_flags += ["-DSDL_MAIN_HANDLED"]

    objs = []
    compile_jobs = []

    # Queue core C files
    for rel in CORE_C_FILES:
        if is_windows and rel == "src/runtime_text_host.c":
            continue
        src = UPSTREAM / rel
        obj = obj_dir / (Path(rel).stem + ".o")
        flags = common_flags + ["-std=c11", "-Wall", "-Wextra", "-Wpedantic", "-Werror"]
        if rel in WRAPV_FILES:
            flags.append("-fwrapv")
        if rel == "src/boards.c":
            flags += ["-fno-builtin-memmove", "-Wno-error=uninitialized"]
        if rel == "src/sound.c":
            flags += ["-Wno-error=uninitialized"]
        compile_jobs.append(([str(ZIG), "cc"] + flags + ["-c", str(src), "-o", str(obj)], rel, src, obj))
        objs.append(obj)

    # Queue core C++ files
    for rel in CORE_CPP_FILES:
        src = UPSTREAM / rel
        obj = obj_dir / (Path(rel).stem + ".o")
        std_flag = "-std=c++17" if rel == "src/balls.cpp" else "-std=c++11"
        flags = common_flags + [
            std_flag, "-fno-exceptions", "-fno-rtti",
            "-Wall", "-Wextra", "-Wpedantic", "-Werror",
        ]
        if rel in WRAPV_FILES:
            flags.append("-fwrapv")
        if rel == "src/list_initializers.cpp":
            flags += ["-fcheck-new", "-Wno-missing-braces"]
        if rel == "src/balls.cpp":
            flags.append("-Wno-unsequenced")
        if rel == "src/last_brick.cpp":
            flags.append("-Wno-error=uninitialized")
        compile_jobs.append(([str(ZIG), "c++"] + flags + ["-c", str(src), "-o", str(obj)], rel, src, obj))
        objs.append(obj)

    # Queue PortMaster C++ hidden allocator
    alloc_obj = obj_dir / "pm_cpp_allocator.o"
    compile_jobs.append((
        [str(ZIG), "c++"] + common_flags + [
            "-std=c++11", "-fno-exceptions", "-fno-rtti",
            "-Wall", "-Wextra", "-Wpedantic", "-Werror",
            "-c", str(SRC_PM / "pm_cpp_allocator.cpp"), "-o", str(alloc_obj),
        ],
        "src_pm/pm_cpp_allocator.cpp",
        SRC_PM / "pm_cpp_allocator.cpp",
        alloc_obj,
    ))
    objs.append(alloc_obj)

    # Queue PortMaster C adapter files
    for name in ("pm_port.c", "pm_audio.c", "pm_music.c"):
        src = SRC_PM / name
        obj = obj_dir / (Path(name).stem + ".o")
        compile_jobs.append((
            [str(ZIG), "cc"] + common_flags + [
                "-std=c11", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
                "-c", str(src), "-o", str(obj),
            ],
            f"src_pm/{name}",
            src,
            obj,
        ))
        objs.append(obj)

    # Filter out already up-to-date objects
    pending_jobs = []
    for cmd, label, src_path, obj_path in compile_jobs:
        if obj_path.exists() and obj_path.stat().st_mtime >= src_path.stat().st_mtime:
            continue
        pending_jobs.append((cmd, label))

    if pending_jobs:
        run(pending_jobs[0][0])
        if len(pending_jobs) > 1:
            with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
                futs = {pool.submit(run, cmd): label for cmd, label in pending_jobs[1:]}
                for fut in concurrent.futures.as_completed(futs):
                    fut.result()

    if not is_windows:
        stub_dir = out_dir / "stubs"
        build_sdl2_stub(stub_dir)
        ver_map = out_dir / "hide-all.map"
        ver_map.write_text("{\n  local: *;\n};\n", encoding="utf-8")
        exe = out_dir / "dxball.aarch64"
        run([
            str(ZIG), "cc",
            "-target", zig_target,
            "-pie", "-s",
            f"-Wl,-T,{UPSTREAM / 'config' / 'board-storage.ld'}",
            f"-Wl,--version-script,{ver_map}",
            "-Wl,--gc-sections",
            "-Wl,--as-needed",
            "-o", str(exe),
        ] + [str(o) for o in objs] + [
            "-L", str(stub_dir),
            "-l:libSDL2-2.0.so.0",
            "-lm",
        ])
        print("Built ARM64 PortMaster binary:", exe, f"({exe.stat().st_size} bytes)")
        return exe
    else:
        exe = out_dir / "dxball_win_test.exe"
        run([
            str(ZIG), "cc",
            "-target", zig_target,
            "-o", str(exe),
        ] + [str(o) for o in objs] + [
            str(SDL_DIR / "lib" / "libSDL2.dll.a"),
            "-lwinmm",
            "-lm",
        ])
        shutil.copy2(SDL_DIR / "bin" / "SDL2.dll", out_dir / "SDL2.dll")
        print("Built Windows test binary:", exe, f"({exe.stat().st_size} bytes)")
        return exe


if __name__ == "__main__":
    targets = sys.argv[1:] or ["aarch64", "win_test"]
    if "aarch64" in targets:
        compile_target("aarch64", "aarch64-linux-gnu.2.17", is_windows=False)
    if "win_test" in targets:
        compile_target("win_test", "x86_64-windows-gnu", is_windows=True)
        # Also compile standalone audio + GM music unit test executable
        test_exe = BUILD / "win_test" / "test_pm_audio_music.exe"
        run([
            str(ZIG), "cc",
            "-target", "x86_64-windows-gnu",
            "-O2", "-fno-sanitize=undefined", "-DSDL_MAIN_HANDLED",
            "-std=c11", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
            "-I", str(UPSTREAM / "src"),
            "-I", str(SDL_INC),
            str(SRC_PM / "test_pm_audio_music.c"),
            str(SDL_DIR / "lib" / "libSDL2.dll.a"), "-lm",
            "-o", str(test_exe),
        ])
        print("Built audio/music unit test:", test_exe)
