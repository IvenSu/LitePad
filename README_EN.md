# LitePad

[简体中文](README.md) · Windows 10 / 11 x64 · v1.4.0 · [GPL-3.0-only](LICENSE)

**Take notes, read code and inspect logs in a single portable executable.** LitePad is a native C++20 and Win32 text editor with a Simplified Chinese interface. The x64 executable is about 1.68 MiB and runs offline.

**[Portable ZIP](https://github.com/IvenSu/LitePad/releases/download/v1.4.0/LitePad-1.4.0-win-x64.zip)** · [Standalone EXE](https://github.com/IvenSu/LitePad/releases/download/v1.4.0/LitePad.exe) · [All releases](https://github.com/IvenSu/LitePad/releases) · [Report an issue](https://github.com/IvenSu/LitePad/issues)

![A Python script open in LitePad with syntax highlighting and code folding](docs/images/代码高亮.png)

## Get started

1. Download the ZIP or EXE for Windows 10 version 1903 or later on x64, or Windows 11 x64. The binaries are unsigned. Compare `Get-FileHash .\LitePad.exe -Algorithm SHA256` with the corresponding line in the release's `SHA256SUMS.txt`.
2. Extract to a writable folder. Run `LitePad.exe` without an installer or extra runtime packages.
3. Drop files into the editor, use `Ctrl+S` to save and press `Alt+S` for settings. To upgrade, close LitePad and replace only the executable.

## Features

- Open multiple tabs, reorder them, and restore all tabs, just unsaved drafts, or a blank page.
- Apply three heading levels, bold and italic to plain text. Numbered and bulleted lists continue on Enter. Press Enter on an empty item to leave the list.
- Search with regular expressions and replace groups. Switch between UTF-8, UTF-16 and GB18030. Preserve mixed line endings.
- Highlight code with Lexilla. Large-file protection suspends highlighting, wrapping and folding above 20 MiB or 100,000 bytes per line by default. Files over 1 GiB are refused.
- Choose a theme, font, line spacing and toolbar buttons. Optionally register LitePad with Windows Open With.

[Light theme](docs/images/浅色笔记.png) · [Dark theme](docs/images/深色笔记.png) · [Find and replace](docs/images/查找替换.png) · [Font settings](docs/images/字体和行距.png)

**Local data.** Heading and character styles are stored in `LitePad.ini` next to the EXE. Only visible list prefixes are written to the document. The same INI can contain absolute paths and recent files. Drafts are plain text under `session/`. Keep both private and save important documents explicitly.

## Performance

On one Windows 11 x64 machine, a blank editor was ready in 11.72 ms and a 50 MiB UTF-8 log in 78.07 ms. These are medians of 15 warm-cache runs with a hidden window, measured until the editor responded with the expected byte count. They exclude desktop presentation and cold-start time. [Method and data in Chinese](docs/性能测试.md)

## Build and test

Extract the [complete v1.4.0 source](https://github.com/IvenSu/LitePad/releases/download/v1.4.0/LitePad-1.4.0-source.zip) or check out this tag. On Windows x64, use Python 3.10+ and put the [pinned LLVM-MinGW archive](https://github.com/mstorsjo/llvm-mingw/releases/download/20250114/llvm-mingw-20250114-ucrt-x86_64.zip) under `packages/`. Alternatively set `LITEPAD_TOOLCHAIN` to the extracted toolchain directory containing `bin/`. Run these commands from the repository root.

```powershell
python -B tools/build.py --clean
python -B tools/build.py --check
.\build\checks\LitePadChecks.exe
python -X utf8 -B tests/portable.py
```

The build creates `LitePad.exe` in the project root. The source tree includes the Scintilla 5.7.0 and Lexilla 5.6.0 files required for this build. [Build instructions](docs/构建说明.md) · [Contributing](CONTRIBUTING.md) · [Security](SECURITY.md)

## License

Copyright (C) 2026 IvenSu. You may modify and redistribute LitePad under the [GNU General Public License, version 3 only](LICENSE) (`GPL-3.0-only`). LitePad comes without warranty. [Third-party components](THIRD_PARTY_NOTICES.txt) retain their respective licenses.
