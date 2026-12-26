<p align="center">
  <img src="resources/icon.png" width="96" alt="">
</p>

<h1 align="center">Transparent</h1>

<p align="center">Free AI photo tools that run on your own computer.<br>No cloud, no account, no telemetry.</p>

![The editor, with the background removed from half of a photo](resources/screenshot-remove.webp)

## What it does

- **Erase objects** by painting over them.
- **Clean up** noise and JPEG artifacts.
- **Change the background**: remove it, replace it with a color, or blur it like a camera lens would. Two brushes correct the cutout.
- **Enlarge** photos 2× or 4×.

Open one photo, a whole folder, or an animated GIF. The edits you choose apply to every open photo, and the preview updates as you work. Export to PNG, JPEG, WebP, or GIF.

![The same photo with a blurred background](resources/screenshot-blur.webp)

## Download

| System | File | Needs |
| - | - | - |
| Linux | [AppImage](https://forge.db-serve.com/dbajan/transparent/releases) | 64-bit x86, and Ubuntu 24.04, Debian 13, Fedora 40, or anything newer |
| Windows | [Installer](https://github.com/dbajan/transparent/releases), on the GitHub mirror | 64-bit x86 |
| macOS | [Disk image](https://github.com/Gnardisitor/transparent/releases), on the GitHub mirror | Apple Silicon (M1 or newer), and macOS 14.4 or newer |

The builds are unsigned. Nothing else has to be installed. Each tool downloads its model the first time you use it, and works offline from then on.

On macOS, drag Transparent to Applications and open it once. macOS blocks it because it is unsigned, so go to System Settings > Privacy & Security and click "Open Anyway".

Transparent runs on graphics cards of any brand, through Vulkan on Linux, Direct3D 12 on Windows, and Metal on macOS. Without a suitable card it uses the processor, which is slower.

## Models

| Tool | Model | Size | License |
| - | - | - | - |
| Background | [BEN2](https://huggingface.co/PramaLLC/BEN2) | 115 MB | MIT |
| Background, smaller | [BiRefNet lite](https://github.com/ZhengPeng7/BiRefNet) | 73 MB | MIT |
| Background edges | [ViTMatte](https://github.com/hustvl/ViTMatte) | 28 MB | Apache-2.0 |
| Blur by distance | [Depth Anything V2 Small](https://github.com/DepthAnything/Depth-Anything-V2) | 26 MB | Apache-2.0 |
| Erase | [LaMa](https://github.com/advimman/lama) | 58 MB | Apache-2.0 |
| Clean up | [SCUNet](https://github.com/cszn/SCUNet) | 25 MB | Apache-2.0 |
| Enlarge, best | [2xNomosUni ESRGAN](https://github.com/Phhofm/models) by Philip Hofmann | 17 MB | CC-BY-4.0 |
| Enlarge, fast | [2xNomosUni Compact](https://github.com/Phhofm/models) by Philip Hofmann | 1 MB | CC-BY-4.0 |

The files are converted from the originals: weights are stored as 8-bit integers, and pre-processing is part of the model. `tools/convert_models.py` rebuilds all of them:

```bash
uv run tools/convert_models.py -o models
```

Any ONNX file that follows the same contract, described at the top of that script, can be added in the settings.

## Command line

```bash
transparent-cli photo.jpg cutout.png --remove-background
transparent-cli scan.jpg large.png --denoise 80 --upscale 4
```

`transparent-cli --help` lists every option.

## Shortcuts

| Key | Action |
| - | - |
| Ctrl+O, Ctrl+V | Open, paste |
| Ctrl+S, Ctrl+C | Export, copy the result |
| Ctrl+Z, Esc | Undo a brush stroke, put the brush away |
| `[` and `]` | Brush size |
| Left, Right | Previous and next photo |
| W | Compare before and after |
| F, 1, +, - | Fit, actual size, zoom |

## Building

You need CMake 3.28, Ninja, a C++20 compiler, and Qt 6.12 or newer. CMake downloads ONNX Runtime.

On Debian 13, whose own Qt is too old, this script installs everything, with Qt in `/opt/qt`:

```bash
sudo packaging/setup-debian.sh
export PATH=/opt/qt/6.12.1/gcc_64/bin:$PATH
```

On Arch:

```bash
sudo pacman -S --needed base-devel cmake ninja qt6-declarative qt6-svg qt6-imageformats qt6-wayland
```

Then, on either:

```bash
cmake --preset default
cmake --build build
ctest --test-dir build
./build/bin/transparent
```

Tests that run models are skipped unless `-DTRANSPARENT_TEST_MODELS=<folder>` points at the converted models. `packaging/build-appimage.sh` builds the AppImage.

On Windows, install the tools first, along with Visual Studio 2022 or newer and its "Desktop development with C++" workload, which includes CMake and Ninja:

```bat
winget install -e --id Git.Git
winget install -e --id astral-sh.uv
winget install -e --id JRSoftware.InnoSetup
```

Then open "x64 Native Tools Command Prompt for VS" in the project folder. The long address is a version of aqtinstall that already knows Qt 6.12 for Windows.

```bat
uvx --from git+https://github.com/miurahr/aqtinstall@4c759852b1108cc801d8e24979136b895b5155d4 aqt install-qt windows desktop 6.12.1 win64_msvc2022_64 -m qtimageformats -O C:\Qt
set PATH=C:\Qt\6.12.1\msvc2022_64\bin;%PATH%
cmake --preset default
cmake --build build
ctest --test-dir build
build\bin\transparent.exe
```

This builds the installer in `build\dist`:

```bat
powershell -ExecutionPolicy Bypass -File packaging\build-installer.ps1
```

On an Apple Silicon Mac, install Xcode 16 or newer, then:

```bash
brew install cmake ninja pipx
pipx run --spec aqtinstall==3.3.0 aqt install-qt mac desktop 6.12.1 clang_64 -m qtimageformats -O ~/Qt
export PATH=~/Qt/6.12.1/macos/bin:$PATH
cmake --preset default
cmake --build build
ctest --test-dir build
open build/bin/transparent.app
```

`packaging/build-macos.sh` builds the disk image in `build/dist`.

[PLAN.md](PLAN.md) explains how the project is organized and why.

## License

The code is [GPLv3](LICENSE). Qt (LGPLv3), ONNX Runtime (MIT), and the models keep their own licenses.

The photo in the screenshots is [Cat November 2010-1a](https://commons.wikimedia.org/wiki/File:Cat_November_2010-1a.jpg) by Alvesgaspar, edited here, under [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0). Both screenshots carry the same license.
