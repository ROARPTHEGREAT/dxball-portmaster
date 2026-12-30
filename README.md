<div align="center">

<img src="port/dxball/cover.png" alt="DX-Ball cover" width="460">

# DX-Ball (v1.07)

**The classic 1996 Amiga-inspired breakout arcade game — native ARM64 SDL2 port**

A [PortMaster](https://portmaster.games) port by [ROARPTHEGREAT](https://github.com/ROARPTHEGREAT)

[![Latest release](https://img.shields.io/github/v/release/ROARPTHEGREAT/dxball-portmaster?style=flat-square&label=release&color=2ea44f)](https://github.com/ROARPTHEGREAT/dxball-portmaster/releases/latest) [![Downloads](https://img.shields.io/github/downloads/ROARPTHEGREAT/dxball-portmaster/total?style=flat-square&color=1f6feb)](https://github.com/ROARPTHEGREAT/dxball-portmaster/releases) ![Tested on RG34XXSP](https://img.shields.io/badge/tested_on-RG34XXSP-8957e5?style=flat-square) [![License: MIT](https://img.shields.io/badge/license-MIT-6e7681?style=flat-square)](LICENSE)

[**Download**](https://github.com/ROARPTHEGREAT/dxball-portmaster/releases/latest) &nbsp;·&nbsp; [**Install**](#install) &nbsp;·&nbsp; [**Controls**](#controls) &nbsp;·&nbsp; [**Report a problem**](https://github.com/ROARPTHEGREAT/dxball-portmaster/issues) &nbsp;·&nbsp; [**More ports**](#more-ports)

</div>

## Screenshot

<div align="center">
  <img src="port/dxball/screenshot.png" alt="DX-Ball gameplay screenshot" width="520">
</div>

## Features

- **100% Native ARM64 (`aarch64`) SDL2 binary** — zero Wine, Box86/Box64, Westonpack, or external PortMaster runtimes required (`GLIBC_2.17+`, `libSDL2-2.0.so.0` only).
- **60 FPS hardware-paced presentation** with full particles, smooth Amiga palette fades, and zero CPU busy-wait spin.
- **Crisp 640×480 4:3 default** (exact 1:1 vertical pixels on RG34XXSP 720×480) with live **L2 + R2** toggle to Fullscreen Stretch.
- **Built-in 48-voice multi-timbral General MIDI synthesizer** for all 6 original `.MDS` music tracks + stereo-panned `.WAV` sound effects at native 48 kHz / 44.1 kHz ALSA output.
- **Full handheld controller support** across every screen: Splash, Main Menu, Gameplay, Pause, Arcade High-Score Name Entry, and the Secret Level Editor.

## Compatibility

| Tested | Anbernic RG34XXSP (Modified Stock OS) |
|---|---|
| Expected to work, not confirmed | other Anbernic H700 models and other 64-bit PortMaster handhelds (muOS, Knulli, ROCKNIX, ArkOS, AmberELEC, CrossMix) |
| You need | Original **DX-Ball v1.07** Windows game files (`default.bds`, `*.pcx`, `*.sbk`, `*.wav`, `*.mds`) |

> [!IMPORTANT]
> **No original DX-Ball game files are included.** Supply your own copy of DX-Ball v1.07 (originally released as freely distributable freeware in 1996 by Michael P. Welch).

## Install

1. Download `dxball.zip` from [Releases](../../releases/latest) (or copy the contents of [`port/`](port/)) and unzip it on your PC.
2. Copy all data files from your **DX-Ball v1.07** installation (`default.bds`, `*.pcx`, `*.sbk`, `*.wav`, `*.mds`, and optionally `score.dat`) into `dxball/gamedata/`. Uppercase Windows filenames are automatically normalized on launch.
3. Copy `DX-Ball.sh` and the `dxball` folder into your handheld's ports folder:
   - `Roms/PORTS/` on Anbernic Modified Stock OS (optional box art: copy `Imgs/DX-Ball.png` to `Roms/PORTS/Imgs/`)
   - `roms/ports/` on Knulli, ROCKNIX, ArkOS, and AmberELEC
   - `ROMS/Ports/` on muOS
4. Launch **DX-Ball** from the Ports menu. **Select + Start** quits cleanly from anywhere.

See the **[full port guide](port/dxball/dxball.md)** for optional config (`dxball.env`) and build instructions.

## Controls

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
- **A / D-Pad Right:** Confirm letter & advance
- **B / D-Pad Left:** Backspace
- **X:** Toggle UPPER / lower case
- **Start:** Save high score

> [!TIP]
> If it doesn't start, open an issue with your device, your firmware, and `dxball/log.txt`.

## Building from source

The ARM64 binary (`port/dxball/dxball.aarch64`) is built from the MIT-licensed [N0zoM1z0/dx-ball](https://github.com/N0zoM1z0/dx-ball) C/C++ reconstruction plus the handheld SDL2 adapter in [`src_pm/`](src_pm/) using Zig (`aarch64-linux-gnu.2.17`) via [`build_dxball.py`](build_dxball.py) and validated with [`package_port.py`](package_port.py).

## Credits and licences

- **Michael P. Welch**, **Seumas McNally**, and **Sarah Welch** for the original **DX-Ball v1.07 (1996)**
- [N0zoM1z0/dx-ball](https://github.com/N0zoM1z0/dx-ball) (MIT) for the byte-exact C/C++ source reconstruction, and [dublado](https://github.com/N0zoM1z0/dx-ball/pull/6) for the initial Linux SDL2 adapter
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
