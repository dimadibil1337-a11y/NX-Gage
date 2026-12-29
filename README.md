<div align="center">
  <img src="assets/icon.jpg" width="128" alt="NX Gage">
  <h1>NX Gage</h1>
  <p><strong>A native Nokia N-Gage emulator for Nintendo Switch</strong></p>
  <p><a href="../../releases/latest">Download latest release</a> · <a href="docs/BUILD.md">Build from source</a> · <a href="docs/README-RU.md">Русский</a></p>
  <p><img alt="GPL-3.0" src="https://img.shields.io/badge/license-GPL--3.0-blue"> <img alt="Switch" src="https://img.shields.io/badge/platform-Nintendo%20Switch-red"></p>
</div>

NX Gage is a native **Horizon OS** port of [EKA2L1](https://github.com/EKA2L1/EKA2L1) focused on the original Nokia N-Gage / N-Gage QD. No Linux, Android, or PC streaming is required.

![NX Gage launcher preview](assets/launcher.png)

*The launcher preview is rendered by the same UI code on a host computer; it is not a console screenshot.*

## Features

- Native ARM guest emulation using the upstream EKA2L1 core and Dynarmic JIT.
- Native Switch audio output, with SDL audio fallback.
- Four Frutiger Aero-inspired themes, controller-driven settings and game selection.
- Render scale options: 1×, 2×, 3×, 5× and 10×, where the game rendering path supports them.
- Nearest, bilinear, 2xBR, sharpening and LCD filters, original aspect, fill and integer scale.
- Support for game-card ZIPs or extracted folders and a SIS homebrew installer.
- Optional PNG texture dumping and replacement for compatible static GPU texture uploads (limited coverage).

## Installation

1. Download `NX-Gage-0.0.16.nro` from Releases.
2. Place it in `sdmc:/switch/EKA2L1/`. The data directory retains its old name for compatibility.
3. Supply your own legally obtained original N-Gage firmware dump as `firmware.rom` (optional `firmware.rpkg`) or `firmware.zip` in the same folder.
4. Put your own game card dumps in `games/`. Put compatible Symbian 6.1 SIS apps in `homebrew/` or `games/`.
5. Launch from the homebrew menu using full-memory title takeover (hold R while opening an installed Switch title). Import the firmware once, select the device, then select a game.

No firmware, commercial game, ROM dump or save file is included. No repartition or system NAND modification is required.

## Controls

| Switch | N-Gage |
|---|---|
| D-pad / left stick | Directions |
| A / B / X / Y | 5 / 7 / 1 / 3 |
| L / R / ZL / ZR | 4 / 6 / 2 / 8 |
| L3 / R3 | 9 / 0 |
| Plus | Enter |
| Right stick left / right | Left / right soft key |
| Right stick up / down | Pencil/Edit / C/Clear |
| Minus | Right soft key |
| Plus + Minus together | Exit |

In launcher menus: A Select, B Back, X Settings, Y Theme.

## HD texture packs

Enable **Dump + replace** in Settings and run a game. Compatible RGB/RGBA texture uploads are saved to `textures/<application UID>/dump/`; the exact directory is printed in `boot.log`. Edit or upscale an extracted image, preserve its filename, and place the replacement PNG directly in that UID directory (not in `dump/`). The loader validates dimensions and falls back when a texture is unsuitable. Start with 1× and texture replacement off if a game encounters problems. Software-rendered sprites or textures that are modified dynamically may not be replaceable.

## Compatibility

This release has been launched on a physical Switch Lite. Sonic N game play, native sound and controls were confirmed by the tester using the earlier 0.0.12 core; the Aero edition was subsequently reported working normally. Full library compatibility, every rendering scale, all shader modes and texture packs across games are not yet verified.

If a title fails, include the emulator version, game/firmware version, `boot.log`, `EKA2L1.log`, and if present an Atmosphère crash report. Do not upload ROMs or personal data.

## Source and credits

The original EKA2L1 project is GPL-3.0. NX Gage is a downstream port, not an official release of EKA2L1 or Nokia.
- Upstream commit: `e01eaebc8d4fe5128d363e99da4478855e575477`.
- [EKA2L1 developers and contributors](https://github.com/EKA2L1/EKA2L1), [Dynarmic](https://github.com/lioncash/dynarmic), [devkitPro/libnx](https://github.com/switchbrew/libnx), Mesa, SDL, and the Horizon libuv port by the upstream contributors.
- Full corresponding source for the Switch application, including the prepared upstream sources and build scripts, is distributed with the release. The repository's `port/` folder shows the modified source files and `patches/` records the base adaptation and pinned revisions.
- Third-party libraries and shaders retain their own licenses. Noto Sans Display glyphs are from Noto under the SIL OFL.

Nintendo Switch, Nokia and N-Gage are trademarks of their respective owners; this project is not affiliated with them.
