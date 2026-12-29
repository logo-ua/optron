<p><img src="docs/icon.png" width="96" height="96" alt=""></p>

# OPTRON

**English** | [Українська](README.uk.md)

Photos, video, music and documents in one light viewer. Select a file in Explorer and press Space. A RAW photo, a film, a PDF or a CorelDRAW layout opens without a search for the right program.

### [Download OPTRON-Setup.exe](https://logo-ua.github.io/optron/download/OPTRON-Setup.exe)

Version 2.2.1, 22.1 MB. Windows 10 and 11, 64-bit.<br>
Website: **[logo-ua.github.io/optron](https://logo-ua.github.io/optron/)**

[![OPTRON: a light viewer for photos, video, music and PDF](docs/shots/photo-en.webp)](https://logo-ua.github.io/optron/)

## Installing

1. **Open OPTRON-Setup.exe.** Windows may say that it does not know the publisher, because the installer has no paid signature. Press “More info”, then “Run anyway”.
2. **Press Install.** Choose a language and press the one big button. Administrator rights are not needed.
3. **Press Space.** Select any file in Explorer and press Space. To open files in OPTRON with a double click, choose this in the menu of the program.

If the browser refuses to keep an `.exe` file, take [the same installer in a ZIP archive](https://logo-ua.github.io/optron/download/OPTRON-Setup.zip).

## What it can do

- **Space in Explorer.** Shows the selected file; Space again closes it. It can be switched off.
- **Photos.** HEIC, AVIF, WebP, JPEG XL, PSD, TIFF, and RAW from Canon, Nikon, Sony, Fujifilm and others.
- **Video and music.** MKV, MP4, MOV, AVI, FLAC, MP3, OGG and dozens more. The codecs are already inside.
- **Vector.** PDF, AI, EPS, SVG, CDR, WMF and EMF.
- **Keyboard.** Arrows turn the files over, F is full screen, R rotates, C crops. F1 shows all the keys.
- **Open source.** The code is published under AGPL-3.0.

## What goes online

OPTRON sends nothing: your files are only read, on your own computer.

Made by [Gamer Centre](https://logo.ua). News: [t.me/Gamer_Centre](https://t.me/Gamer_Centre).

## Source code

Until version 2.0 the program was called Oko.

### What is where

| Folder | What is in it |
|---|---|
| `src/dash/` | shared with the other programs: what draws the “About” window, and the colours |
| `src/` | the program: words in five languages (`words.h`, `lang.cpp`), the window, drawing (Direct3D 11), viewing, cropping (`cropui.cpp`, `crop.cpp`), the player, the playlist and the equalizer (`music.cpp`), the agent for the Space key |
| `engine/` | the engines `optron-media.dll` (mpv, FFmpeg, libheif, LibRaw, libtiff, libjxl) and `optron-vector.dll` (resvg, libcdr) |
| `shaders/`, `res/` | shaders, the font Exo 2, the icons of the program and of file types, the manifest |
| `setup/` | the installer shared by all the programs: the NSIS script, its window (`gc.cpp`) and the licences |
| `native/` | what draws the window of the installer, the same as in `src/dash/` |
| `tools/` | checks of the decoders and of cropping, a test build, compiling of shaders; made for the same folders as the build of the engines |
| `third_party/` | exact versions of the libraries, changes to them, and the scripts that build them |

### Look

The style comes from the design system “Грань” (Facet): almost black glass, cobalt light, straight facets with cut corners, slanted ribs instead of bars, the font Exo 2. The colours are in `namespace pal` (`src/app.h`), the controls at the beginning of `src/app_ui.cpp`, and the shapes (cut, ribs, facet, horizon) in `shaders/ui.hlsl`.

Two opposite corners, at the start and at the end of a line, are cut off in all buttons, menus and windows, as in the other Gamer Centre programs. In Hebrew the whole interface is drawn as in a mirror (`Gfx::flip`, `App::turn`), while the picture, the time line, the buttons of the player and the curve of the equalizer stay left to right.

### Languages

All the texts are in `src/words.h`: English, Ukrainian, Russian, Romanian, Hebrew. The choice is kept in `HKCU\Software\Gamer Centre\OPTRON`, value `Language` (`en`, `uk`, `ru`, `ro`, `he`); without it the program speaks English.

The name of the program appears in the texts of the interface, in `res/optron.rc`, `res/optron.manifest`, `src/files.cpp`, `src/files.h`, `src/agent.cpp`, `src/main.cpp` and `setup/setup.nsi`. File classes in the registry are still `Oko.*` on purpose: the default programs that people chose in earlier versions are tied to them.

### Cropping without loss

The frame always shows exactly what will be in the file. `crop.cpp` cuts by format:

- **JPEG**: without compressing again (`tj3Transform`). DCT blocks are copied as they are, so the top left corner of the saved frame sits on the grid of blocks (8 or 16 pixels). Rotation is written to EXIF.
- **PNG, BMP, TIFF**: the same pixels, colour depth, palette and metadata; TIFF is cut by `ok_tiff_crop` in `optron-media.dll` with libtiff.
- **RAW**: the JPEG photo embedded in it, also without compressing again; the RAW file itself does not change.
- **HEIC, AVIF, WebP, JPEG XL and others**: a copy in PNG (16 bits if the original has more than 8), with the colour profile and EXIF.

EXIF, XMP and thumbnails are corrected to match the frame. When a file is replaced, the new one is written first, and only then the original goes to the Recycle Bin; if the drive has no Recycle Bin, the original stays next to it under another name.

### Drawing

A frame is first recorded as a list of commands, and if it does not differ from the previous one, it is not drawn (`Gfx::present`). While music plays, only the time marker, the digits and the sign of the current track are redrawn (`App::drawTick`); a film without buttons is put into the window directly by mpv. A window that is covered by another one or minimised is not drawn at all.

### Building

It is built on Linux, straight for Windows. On a Windows computer the same should work in Ubuntu 24.04 inside WSL, but this has not been tried yet.

#### Only the program, with ready-made engines

Checked on Ubuntu 24.04. This is enough to change the look, the words or the behaviour.

```sh
sudo apt install clang lld llvm cmake ninja-build nasm g++-mingw-w64-x86-64-posix git curl nsis
third_party/build/ui.sh       # once: downloads and builds what the program is compiled with
./build.sh                    # out/Optron.exe
setup/pack.sh                 # OPTRON-Setup.exe and OPTRON-Setup.zip
```

Put the ready-made engines `optron-media.dll`, `optron-vector.dll` and `gsdll64.dll` into the `out` folder: they lie next to the installed program, in `%LOCALAPPDATA%\Programs\Optron`. The fourth, `pdfium.dll`, is put there by `ui.sh`.

#### Together with the engines

With the llvm-mingw compiler (UCRT). The scripts expect the folders `/home/claude/optron` (this code), `/home/claude/src` (sources of the libraries), `/home/claude/bld` (scripts from `third_party/build`) and `/home/claude/w64` (built libraries); the paths are set in `env.sh`.

1. Download the libraries listed in `third_party/versions.txt` and apply the changes from `third_party/patches`.
2. Run `step1.sh` … `step7.sh`, then `gs.sh` (after it, `make libgs` in the build folder) and `gs2.sh`.
3. `engine/link_media.sh`, `engine/link_vector.sh`, `build.sh`.
4. `setup/pack.sh`.

Ready-made fonts and icons are already in `res/`. To make them again: `res/fonts.py path/to/Exo2[wght].ttf`, then `res/hebrew.py path/to/rubik-hebrew-wght-normal.woff2`, `res/icon.py`, `res/filetypes.py` (it needs the font Exo 2 installed in the system). Shaders are compiled by `tools/shaders.sh`.

### Environment variables for diagnostics

`OPTRON_LOG=path` writes a log; `OPTRON_HWDEC=no` decodes video on the processor; `OPTRON_AO=null` turns the sound off.

### Licence

The code of the program is under [AGPL-3.0-or-later](LICENSE). The licences of the libraries are gathered in [`setup/LICENSES.txt`](setup/LICENSES.txt).
