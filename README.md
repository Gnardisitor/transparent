# Transparent

Free AI photo tools that run on your own computer. No cloud, no account, no telemetry.

![The editor with half of a photo's background removed](resources/screenshot.png)

- **Erase objects** by painting over them.
- **Clean up** noise and JPEG artifacts.
- **Background**: remove it, replace it with a color, or blur it like a camera lens would. Two brushes correct the cutout.
- **Enlarge** photos 2× or 4×.

Open one photo, a whole folder, or an animated GIF. The edits you choose apply to every open photo, and the preview updates as you work. Export to PNG, JPEG, WebP, or GIF.

It runs on the graphics card through Vulkan (Direct3D 12 on Windows), whatever the brand, and falls back to the processor. The program needs no other software installed. Each tool downloads its model the first time you use it, and works offline from then on.

## Download

Linux (AppImage) and Windows (installer) builds are on the [GitHub mirror](https://github.com/dbajan/transparent). They are unsigned.

## Models

| Tool | Model | Size | License |
| - | - | - | - |
| Background | [BEN2](https://huggingface.co/PramaLLC/BEN2) | 115 MB | MIT |
| Background, smaller | [BiRefNet lite](https://github.com/ZhengPeng7/BiRefNet) | 73 MB | MIT |
| Background edges | [ViTMatte](https://github.com/hustvl/ViTMatte) | 28 MB | Apache-2.0 |
| Blur by distance | [Depth Anything V2 Small](https://github.com/DepthAnything/Depth-Anything-V2) | 26 MB | Apache-2.0 |
| Erase | [LaMa](https://github.com/advimman/lama) | 57 MB | Apache-2.0 |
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

You need CMake 3.28, Ninja, a C++20 compiler, and Qt 6.8 or newer. CMake downloads ONNX Runtime.

Debian 13 and newer:

```bash
sudo apt install build-essential cmake ninja-build qt6-declarative-dev qt6-svg-dev qt6-image-formats-plugins qt6-wayland \
  qt6-xdgdesktopportal-platformtheme qml6-module-qtquick-controls qml6-module-qtquick-dialogs qml6-module-qtquick-layouts qml6-module-qtcore
```

Arch:

```bash
sudo pacman -S --needed base-devel cmake ninja qt6-declarative qt6-svg qt6-imageformats qt6-wayland
```

Then:

```bash
cmake --preset default
cmake --build build
ctest --test-dir build
./build/bin/transparent
```

Tests that run models are skipped unless `-DTRANSPARENT_TEST_MODELS=<folder>` points at the converted models. `packaging/build-appimage.sh` builds the AppImage.

Windows, from a Visual Studio 2022 developer prompt:

```powershell
uvx --from aqtinstall aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 -m qtimageformats -O C:\Qt
set PATH=C:\Qt\6.8.3\msvc2022_64\bin;%PATH%
cmake --preset default
cmake --build build
powershell -ExecutionPolicy Bypass -File packaging\build-installer.ps1
```

The installer script needs Inno Setup (`winget install -e --id JRSoftware.InnoSetup`).

## License

The code is [GPLv3](LICENSE). Qt (LGPLv3), ONNX Runtime (MIT), and the models keep their own licenses.
