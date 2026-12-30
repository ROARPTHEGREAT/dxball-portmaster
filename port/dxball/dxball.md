# DX-Ball v1.07 for PortMaster (RG34XXSP & aarch64 Handhelds)

Native ARM64 (`aarch64`) SDL2 port of **DX-Ball v1.07 (1996)** by Michael P. Welch (3D graphics by Seumas McNally), built on the byte-exact C/C++ source reconstruction ([N0zoM1z0/dx-ball](https://github.com/N0zoM1z0/dx-ball)) with a custom PortMaster handheld SDL2 backend.

## Highlights

- **100% Native ARM64 ELF binary** — zero Wine, zero Box86/Box64, zero Westonpack, zero extra runtimes.
- **Universal CFW compatibility** (`GLIBC_2.17+`, SDL 2.0.6+): runs on **Anbernic RG34XXSP Modified Stock OS** (cbepx-me StockOS MOD / Stock OS), **muOS**, **Knulli**, **ROCKNIX**, **ArkOS**, **AmberELEC**, **JELOS**, **CrossMix**, and similar aarch64 handhelds.
- **Crisp 640x480 4:3 default** (exact 1:1 vertical pixels on RG34XXSP 720x480 with clean black side borders) + live **L2 + R2** toggle to Fullscreen Stretch.
- **60 FPS hardware-paced presentation** with full particles, smooth Amiga palette fades, and zero CPU busy-wait spin.
- **Built-in 48-voice multi-timbral General MIDI synthesizer** for all 6 original `.MDS` music tracks plus original `.WAV` stereo-panned sound effects at native 48 kHz / 44.1 kHz ALSA output.
- **Native Gamepad Controls** across every screen: Splash, Main Menu, Gameplay, Pause, Arcade High-Score Name Entry, and the Secret Level Editor.

## Installation

1. Extract `dxball.zip` into your device's PortMaster ports folder:
   - **Modified Stock OS (RG34XXSP / RG35XXSP / H700):** `Roms/PORTS/` on TF1 or TF2
     - Copy `DX-Ball.sh` and the `dxball/` folder into `Roms/PORTS/`
     - (Optional box art) Copy `Imgs/DX-Ball.png` into `Roms/PORTS/Imgs/`
   - **muOS:** `ROMS/Ports/` (or `MUOS/portmaster/` depending on version)
   - **Knulli / Batocera:** `/userdata/roms/ports/`
   - **ROCKNIX / JELOS:** `/storage/roms/ports/`
   - **ArkOS / AmberELEC:** `/roms/ports/` (or `/roms2/ports/`)
2. Launch **DX-Ball** from Ports!

## Handheld Controls

### Splash & Main Menu
| Button | Action |
|---|---|
| **A / Start** | Advance / Start Game |
| **Y** | Open Secret Level Editor (from Main Menu) |
| **Select** | Exit Game (from Main Menu) |
| **Select + Start** | Instant Clean Exit (anywhere) |

### Gameplay
| Button | Action |
|---|---|
| **D-Pad Left / Right** | Move Paddle (smooth acceleration ramp) |
| **Left Analog Stick** | Move Paddle (precision analog curve) |
| **Right Analog Stick** | Fast Turbo Paddle Sweep (dual-stick devices) |
| **Hold L1 / L2** | Precision Slow Paddle Speed (`0.45x`) |
| **Hold R1 / R2** | Turbo Fast Paddle Speed (`1.75x`) |
| **A / B** | Launch Ball / Release Grabbed Ball / Fire Lasers (hold for auto-fire) |
| **Start** | Pause / Resume |
| **X** | Play / Next Random In-Game Music Track (`F5`) |
| **Y** | Stop / Mute In-Game Music (`F6`) |
| **L2 + R2** | Toggle 4:3 Pixel-Perfect <-> Fullscreen Stretch |
| **Select** | Return to Main Menu |
| **Select + Start** | Exit to PortMaster |

### High-Score Name Entry
| Button | Action |
|---|---|
| **D-Pad Up / Down** | Cycle Character (`A-Z`, `0-9`, Space) |
| **A / D-Pad Right** | Confirm Character & Advance |
| **B / D-Pad Left** | Backspace |
| **X** | Toggle UPPER / lower case |
| **Start** | Save High Score |

### Secret Level Editor (`Y` from Main Menu)
| Button | Action |
|---|---|
| **D-Pad / Left Stick** | Move Cursor |
| **A** | Place Brick / Pick Brick from Palette |
| **Hold L1 + A** | Continuous Paint Mode |
| **B** | Erase Brick |
| **R1 / L2** | Next / Previous Board |
| **X** | Save Boards (`default.bds`) |
| **Y** | Reload Boards |
| **Select** | Return to Main Menu |

## Credits

- **DX-Ball v1.07 (1996):** Michael P. Welch; 3D Graphics: Seumas McNally; Board Design: Sarah Welch.
- **Reconstructed C/C++ Core:** [N0zoM1z0/dx-ball](https://github.com/N0zoM1z0/dx-ball) (MIT License), with Linux SDL2 inspiration from [dublado/dx-ball#6](https://github.com/N0zoM1z0/dx-ball/pull/6).
- **PortMaster ARM64 Handheld Adapter & Packaging:** ROARPTHEGREAT.
