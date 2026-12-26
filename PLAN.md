# Plan

## Intent

Local background removal tools were poor: broken or missing GPU support on Linux, bad fit with the desktop, and subscription nags. Transparent is a clean and simple app with AI tools for photos. It is free, works offline, and sends nothing anywhere.

- GPLv3 for this code. It is an application, so LGPL's reason to exist does not apply, and anyone who distributes a changed version has to share it.
- Model weights are only hosted if their license allows commercial use and redistribution. Restricted models such as RMBG can only come in through the user's own import.
- Linux first, then Windows and macOS on Apple Silicon.

## Layout

| Folder | Role | Depends on |
| - | - | - |
| `engine/` | Images, models, and the renderer that chains the edits | ONNX Runtime |
| `app/` | Files, model downloads, and the Qt Quick interface | engine, Qt |
| `cli/` | Command line | engine, app files |
| `tools/` | Model conversion | Python |

## Decisions

### ONNX Runtime with the WebGPU plugin

This replaced vision.cpp and ggml. There, each new architecture had to be written in C++ in a private fork. Here, a model is a file. The plugin runs on Vulkan, Direct3D 12, and Metal on every vendor's card. Earlier versions of this plan rejected ONNX Runtime because it had no such backend, and that has changed.

Measured on an RX 9070 XT with 512×512 input:

| | ggml | ONNX Runtime |
| - | - | - |
| ESRGAN 4x | 1712 ms | 942 ms |
| SCUNet | 262 ms | 157 ms |
| BiRefNet lite | 391 ms | 404 ms |

The runtime adds about 20 MB compressed to the download. The build no longer needs vcpkg, the Vulkan SDK, or submodules.

### One contract for all models

`tools/convert_models.py` moves normalization, activations, and scaling into the graph and writes metadata that says what the model does. The engine therefore has no code for any single model. Weights are int8 per channel and expand at load time, which keeps the eight models at 342 MB with no visible loss. LaMa computes in float32, because float16 breaks its Fourier transforms. Its first layer also keeps float32 weights, because rounding them tints everything it fills in teal.

### Cutouts in two steps

One model finds the subject at a fixed size, then ViTMatte redraws only the band around its edge. A single model at 1024 pixels leaves an edge that is several pixels wide on a phone photo, and sharpening that edge with a guided filter leaves a haze. The band is refined with the longest side at 2048 at most, because in larger images a tile shows too little to tell hair from the leaves behind it.

### Enlargers have to survive strong colors

RealPLKSR and SPAN scored well on ordinary photos but turned saturated yellow, green, and purple areas into garbage. The original PyTorch weights do the same, so it is the models and not the runtime. `strongColoursStayClean` in the model tests guards this. Both current models enlarge 2×, and 4× runs them twice.

### Long edits show up piece by piece

Tiles start at the part of the photo that is on screen, and the canvas shows each group as it finishes.

### Fixed order of edits

Erase, clean up, background, enlarge. Any other order gives worse results, for example enlarging noise, so the user does not have to choose one. The renderer keeps the result of each stage, so changing a late edit does not repeat the early ones.

### Qt Quick

This replaced Qt Widgets. The interface is a canvas with floating controls and a tool panel, with little left of a standard widget layout.

### Release builds on Debian 13 with Qt's own binaries

An AppImage only starts on systems at least as new as the one it was built on. The ready-made Qt 6.12 image that was tried uses Ubuntu 26.04, and what it builds does not start on Debian 13 or Ubuntu 24.04. `packaging/setup-debian.sh` therefore adds Qt 6.12 to plain Debian 13, for tests and releases alike. Forgejo builds the AppImage, and the GitHub mirror builds the AppImage, the Windows installer, and the macOS disk image.

### Models on demand

Nothing is bundled. Each tool offers its download with the size when it is first used, and the file is checked against a known SHA-256.

### GIF, no video

GIF needs only Qt's reader and a small encoder. Every frame has its own palette. Video would need FFmpeg, with its size and licensing questions.

## Models that were tried and left out

- BiRefNet HR matting: 449 MB and 3.7 s, for little gain over BEN2.
- DAT2 and HAT upscalers: too slow.
- MoSR: amplifies JPEG blocks.
- RealPLKSR and SPAN enlargers: break on saturated colors.
- RealPLKSR DeJPG: the result was further from the original than the JPEG itself. SCUNet handles both noise and JPEG artifacts.
- FBCNN: slightly better than SCUNet on JPEG artifacts, but 72 MB more to download.
- FeyNoBg: four times slower than BEN2, with a fringe of background color.
- MI-GAN: LaMa fills better.
- Moebius: sharper than LaMa, but sometimes paints a new object into the gap, takes 4.5 s instead of 0.1 s, and is a far larger download.

## Next

1. Test the Windows installer and the macOS disk image.
2. Click an object to select it for erasing, with SAM 2.1.
3. Colorize black and white photos. DDColor and DeOldify work, but both give some things odd colors, so this waits for a better model.
