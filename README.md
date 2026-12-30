<div align="center">

<img src="port/dxball/cover.png" alt="DX-Ball cover" width="460">

# DX-Ball (v1.07)

**The classic 1996 Amiga-inspired breakout arcade game — native ARM64 SDL2 port**

A [PortMaster](https://portmaster.games) port by [ROARPTHEGREAT](https://github.com/ROARPTHEGREAT)

[![Latest release](https://img.shields.io/github/v/release/ROARPTHEGREAT/dxball-portmaster?style=flat-square&label=release&color=2ea44f)](https://github.com/ROARPTHEGREAT/dxball-portmaster/releases/latest) [![Downloads](https://img.shields.io/github/downloads/ROARPTHEGREAT/dxball-portmaster/total?style=flat-square&color=1f6feb)](https://github.com/ROARPTHEGREAT/dxball-portmaster/releases) ![Tested on RG34XXSP](https://img.shields.io/badge/tested_on-RG34XXSP-8957e5?style=flat-square) [![License: MIT](https://img.shields.io/badge/license-MIT-6e7681?style=flat-square)](LICENSE)

[**Download**](https://github.com/ROARPTHEGREAT/dxball-portmaster/releases/latest) &nbsp;·&nbsp; [**Install**](#install) &nbsp;·&nbsp; [**Controls**](#controls) &nbsp;·&nbsp; [**Report a problem**](https://github.com/ROARPTHEGREAT/dxball-portmaster/issues) &nbsp;·&nbsp; [**More ports**](#more-ports)

</div>

## Screenshots

<table>
  <tr>
    <td width="50%"><a href="port/dxball/screenshot_menu.png"><img src="port/dxball/screenshot_menu.png" alt="DX-Ball main menu and power-ups" width="100%"></a></td>
    <td width="50%"><a href="port/dxball/screenshot.png"><img src="port/dxball/screenshot.png" alt="DX-Ball Board 1 gameplay" width="100%"></a></td>
  </tr>
</table>

<sub>Cover and screenshots are rendered from the original DX-Ball v1.07 graphics by Michael P. Welch & Seumas McNally.</sub>

## About

A native ARM64 (`aarch64`) SDL2 PortMaster port of **DX-Ball v1.07 (1996)** — 50 boards, 18 power-ups, 60 FPS hardware-paced animation, full particles, smooth Amiga palette fades, built-in 48-voice General MIDI music synthesis for all 6 `.MDS` tracks, stereo-panned `.WAV` sound effects, arcade high-score entry, and the secret level editor.

Built on the byte-exact MIT C/C++ reconstruction ([N0zoM1z0/dx-ball](https://github.com/N0zoM1z0/dx-ball)) with a custom PortMaster handheld SDL2 backend. **Zero external runtimes** (no Wine, Box86/Box64, or Westonpack).

## Compatibility

| Status | Details |
|---|---|
| **Tested & Confirmed** | **Anbernic RG34XXSP** (Modified Stock OS, Mali-G31 fbdev 720×480 @ 60 FPS) |
| **Expected to work** | Other Anbernic H700 models (RG35XXSP / H / Plus / 2024, RG40XX H / V, RG CubeXX, RG28XX) and other 64-bit PortMaster handhelds (muOS, Knulli, ROCKNIX, ArkOS, AmberELEC, JELOS, CrossMix) |
| **Engine / Binary** | Native `dxball.aarch64` (`GLIBC_2.17+`, links only `libSDL2-2.0.so.0`, `libm`, `libc`) |
| **PortMaster Runtime** | None required |
| **You need** | Original **DX-Ball v1.07** Windows game data files (`default.bds`, `*.pcx`, `*.sbk`, `*.wav`, `*.mds`) |

> [!IMPORTANT]
> **No original DX-Ball game files are included.** Supply your own copy of DX-Ball v1.07 (originally released as freely distributable freeware in 1996 by Michael P. Welch).

## Download

Get **`dxball.zip`** from [Releases](../../releases/latest) (`v1.0.0`).

## Install

1. Download `dxball.zip` from [Releases](../../releases/latest) and unzip it on your PC.
2. Copy the data files from your **DX-Ball v1.07** installation (`default.bds`, `*.pcx`, `*.sbk`, `*.wav`, `*.mds`, and optionally `score.dat`) into `dxball/gamedata/`. Uppercase Windows filenames are automatically normalized on launch.
3. Copy `DX-Ball.sh` and the `dxball` folder into your handheld's ports folder:
   - **Anbernic Modified Stock OS:** `Roms/PORTS/` (optional box art: copy `Imgs/DX-Ball.png` to `Roms/PORTS/Imgs/`)
   - **Knulli / ROCKNIX / ArkOS / AmberELEC:** `roms/ports/`
   - **muOS:** `ROMS/Ports/`
4. Launch **DX-Ball** from the Ports menu. **Select + Start** quits cleanly from anywhere.

See the **[full port guide](port/dxball/dxball.md)** for optional overrides (`dxball/dxball.env`, e.g., `DXBALL_STRETCH=1`).

## Controls

### Gameplay & Menus
| Action | Button |
|---|---|
| Move Paddle | **D-Pad Left / Right** or **Left Analog Stick** |
| Fast Paddle Sweep | **Right Analog Stick** (dual-stick devices) |
| Precision Slow / Turbo Speed | Hold **L1 / L2** (`0.45×`) / Hold **R1 / R2** (`1.75×`) |
| Launch Ball / Release / Fire Lasers | **A** or **B** (hold for laser auto-fire) |
| Pause / Resume | **Start** |
| Play / Cycle In-Game Music | **X** (`F5`) |
| Stop / Mute In-Game Music | **Y** (`F6`) |
| Open Secret Level Editor | **Y** (from Main Menu) |
| Toggle 4:3 Crisp ↔ Fullscreen Stretch | **L2 + R2** |
| Back / Main Menu | **Select** |
| Exit to PortMaster | **Select + Start** |

### High-Score Name Entry
- **D-Pad Up / Down:** Cycle character (`A–Z`, `0–9`, Space)
- **A / D-Pad Right:** Confirm character & advance
- **B / D-Pad Left:** Backspace
- **X:** Toggle UPPER / lower case
- **Start:** Save high score (`score.dat`)

### Secret Level Editor (`Y` from Main Menu)
- **D-Pad / Left Stick:** Move cursor
- **A:** Place brick / pick tile from palette (hold **L1 + A** for continuous paint)
- **B:** Erase brick
- **R1 / L2:** Next / Previous board
- **X / Y:** Save (`default.bds`) / Reload boards
- **Select:** Return to Main Menu

> [!TIP]
> If it doesn't start, open an issue with your device, your firmware, and `dxball/log.txt`.

## Building from source

`port/dxball/dxball.aarch64` is cross-compiled from [N0zoM1z0/dx-ball](https://github.com/N0zoM1z0/dx-ball) + [`src_pm/`](src_pm/) using Zig (`aarch64-linux-gnu.2.17`) via [`build_dxball.py`](build_dxball.py) and validated with [`package_port.py`](package_port.py).

## Credits and licences

- **Michael P. Welch**, **Seumas McNally**, and **Sarah Welch** for **DX-Ball v1.07 (1996)**
- [N0zoM1z0/dx-ball](https://github.com/N0zoM1z0/dx-ball) (MIT) for the byte-exact C/C++ reconstruction, and [dublado](https://github.com/N0zoM1z0/dx-ball/pull/6) for the initial Linux SDL2 port
- The [PortMaster](https://portmaster.games) team

The PortMaster launcher, SDL2 handheld adapter, and build scripts are MIT ([LICENSE](LICENSE)). The upstream reconstruction license is included at [`port/dxball/LICENSE.N0zoM1z0.txt`](port/dxball/LICENSE.N0zoM1z0.txt).

## Main contributor

<table>
  <tr>
    <td align="center"><a href="https://github.com/ROARPTHEGREAT"><img src="https://github.com/ROARPTHEGREAT.png?size=160" alt="ROARPTHEGREAT" width="80" height="80"><br><b>ROARPTHEGREAT</b></a><br><sub>Port creator and maintainer</sub></td>
  </tr>
</table>

Want to help? Read the [contributing guide](https://github.com/ROARPTHEGREAT/.github/blob/main/CONTRIBUTING.md).

## More ports

<table>
  <tr>
    <td align="center" width="25%"><a href="https://github.com/ROARPTHEGREAT/altos-adventure-portmaster"><img src="https://is1-ssl.mzstatic.com/image/thumb/Purple221/v4/6c/59/e8/6c59e8a7-4f22-b9be-1845-90068e9d3416/AppIcon-0-0-1x_U007emarketing-0-8-0-85-220.png/256x256bb.jpg" alt="" height="56"><br><sub><b>Alto's Adventure</b></sub></a></td>
    <td align="center" width="25%"><a href="https://github.com/ROARPTHEGREAT/altos-odyssey-portmaster"><img src="https://is1-ssl.mzstatic.com/image/thumb/Purple221/v4/c7/ab/8b/c7ab8bfc-54af-0115-f322-fcc09edeb2b0/AppIcon-0-0-1x_U007emarketing-0-8-0-85-220.png/256x256bb.jpg" alt="" height="56"><br><sub><b>Alto's Odyssey</b></sub></a></td>
    <td align="center" width="25%"><a href="https://github.com/ROARPTHEGREAT/portmaster-altocollection"><img src="https://cdn.cloudflare.steamstatic.com/steam/apps/2837600/header.jpg" alt="" height="56"><br><sub><b>The Alto Collection</b></sub></a></td>
    <td align="center" width="25%"><a href="https://github.com/ROARPTHEGREAT/darkside-detective-portmaster"><img src="https://is1-ssl.mzstatic.com/image/thumb/Purple211/v4/a3/20/28/a3202848-ec1c-7442-0029-b85c649d07b4/AppIcon-0-0-1x_U007emarketing-0-8-0-85-220.png/256x256bb.jpg" alt="" height="56"><br><sub><b>The Darkside Detective</b></sub></a></td>
  </tr>
  <tr>
    <td align="center" width="25%"><a href="https://github.com/ROARPTHEGREAT/darkside-detective-2-portmaster"><img src="https://is1-ssl.mzstatic.com/image/thumb/Purple221/v4/b8/10/a9/b810a9d2-15d1-09cf-684d-09a332c7f67d/AppIcon-0-0-1x_U007emarketing-0-8-0-85-220.png/256x256bb.jpg" alt="" height="56"><br><sub><b>The Darkside Detective 2</b></sub></a></td>
    <td align="center" width="25%"><a href="https://github.com/ROARPTHEGREAT/gtasa-portmaster"><img src="https://is1-ssl.mzstatic.com/image/thumb/Purple221/v4/c0/02/f2/c002f295-cf73-0278-8e73-d8d1f9e7a9af/AppIcon-0-0-1x_U007emarketing-0-7-0-85-220.png/256x256bb.jpg" alt="" height="56"><br><sub><b>Grand Theft Auto: San Andreas</b></sub></a></td>
    <td align="center" width="25%"><a href="https://github.com/ROARPTHEGREAT/happywheels-portmaster"><img src="https://play-lh.googleusercontent.com/1kcsMeVcPtBj6bV3wQWuLBcpfdWekxjMt3eXo5dRXr9NfEt2i5lIe-mKSLrPwyfTt40Fctysl-jZnZdsiB9CkQ=s256" alt="" height="56"><br><sub><b>Happy Wheels</b></sub></a></td>
    <td align="center" width="25%"><a href="https://github.com/ROARPTHEGREAT/lasthorizon-portmaster"><img src="https://is1-ssl.mzstatic.com/image/thumb/Purple69/v4/55/6c/6c/556c6c7f-bb08-b9d9-2821-0781a730be15/mzl.gkcplfbf.png/256x256bb.jpg" alt="" height="56"><br><sub><b>Last Horizon</b></sub></a></td>
  </tr>
  <tr>
    <td align="center" width="25%"><a href="https://github.com/ROARPTHEGREAT/portmaster-mutazione"><img src="https://is1-ssl.mzstatic.com/image/thumb/Purple211/v4/ab/cc/d3/abccd300-0a6c-426f-15d7-b6bf43b70bce/AppIcon-0-0-1x_U007emarketing-0-8-0-85-220.png/256x256bb.jpg" alt="" height="56"><br><sub><b>Mutazione</b></sub></a></td>
    <td align="center" width="25%"><a href="https://github.com/ROARPTHEGREAT/pikuniku-portmaster"><img src="https://cdn.cloudflare.steamstatic.com/steam/apps/572890/header.jpg" alt="" height="56"><br><sub><b>Pikuniku</b></sub></a></td>
    <td align="center" width="25%"><a href="https://github.com/ROARPTHEGREAT/spacegrunts-portmaster"><img src="https://is1-ssl.mzstatic.com/image/thumb/Purple221/v4/a9/35/21/a9352153-73f2-292c-7a5e-002e3a1881d2/AppIcon-1x_U007emarketing-0-11-0-85-220-0.png/256x256bb.jpg" alt="" height="56"><br><sub><b>Space Grunts</b></sub></a></td>
    <td align="center" width="25%"><a href="https://github.com/ROARPTHEGREAT/spacegrunts2-portmaster"><img src="https://is1-ssl.mzstatic.com/image/thumb/Purple221/v4/30/c8/c8/30c8c883-0025-c6aa-c382-020ff0be6798/AppIcon-1x_U007emarketing-0-11-0-85-220-0.png/256x256bb.jpg" alt="" height="56"><br><sub><b>Space Grunts 2</b></sub></a></td>
  </tr>
  <tr>
    <td align="center" width="25%"><a href="https://github.com/ROARPTHEGREAT/abyssal-portmaster"><img src="https://raw.githubusercontent.com/TheWWWorm/abyssal/61e700fce5bac36065c9a1143732c5bff08a2a74/game/ui/abyssal-icon.png" alt="" height="56"><br><sub><b>Abyssal</b></sub></a></td>
    <td align="center" width="25%"><a href="https://github.com/ROARPTHEGREAT/galaxyonfire-portmaster"><img src="https://raw.githubusercontent.com/TheWWWorm/galaxian/61cabf492fb54c1655cbba8ab10a94c80fc6fc0b/docs/branding/icon.png" alt="" height="56"><br><sub><b>Galaxy on Fire</b></sub></a></td>
  </tr>
</table>

<div align="center">

### Follow me

[![Facebook](https://img.shields.io/badge/Facebook-1877F2?style=for-the-badge&logo=facebook&logoColor=white)](https://www.facebook.com/rafiqurrahmanpriyam) [![Instagram](https://img.shields.io/badge/Instagram-E4405F?style=for-the-badge&logo=instagram&logoColor=white)](https://www.instagram.com/rafiqurrahmanpriyam) [![Reddit profile](https://img.shields.io/badge/Reddit-FF4500?style=for-the-badge&logo=reddit&logoColor=white)](https://www.reddit.com/user/Dull-Gate-9567/) [![r/RG34XXSP community](https://img.shields.io/badge/r%2FRG34XXSP-FF4500?style=for-the-badge&logo=reddit&logoColor=white)](https://www.reddit.com/r/RG34XXSP/)

If this port works for you, a star helps other players find it.

</div>
