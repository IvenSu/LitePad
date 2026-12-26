# LitePad

[English](README_EN.md) · Windows 10 / 11 x64 · v1.4.0 · [GPL-3.0-only](LICENSE)

**写笔记、读代码、查日志，一个 EXE 就够了。** LitePad 是用 C++ 和 Win32 开发的原生文本编辑器。约 1.68 MiB，免安装，支持离线使用。

**[下载 Windows x64 便携版](https://github.com/IvenSu/LitePad/releases/download/v1.4.0/LitePad-1.4.0-win-x64.zip)**　[单文件 EXE](https://github.com/IvenSu/LitePad/releases/download/v1.4.0/LitePad.exe)　[所有版本](https://github.com/IvenSu/LitePad/releases)　[使用说明](docs/使用说明.md)　[反馈问题](https://github.com/IvenSu/LitePad/issues)

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/深色笔记.png">
  <img src="docs/images/浅色笔记.png" alt="LitePad 打开周末手记和一份 Python 文件，手记中有标题、数字列表和圆点列表">
</picture>

## 开始使用

1. 在 [v1.4.0 发行页](https://github.com/IvenSu/LitePad/releases/tag/v1.4.0) 下载便携版 ZIP 或单文件 EXE。程序适用于 Windows 10 1903 及以上的 x64 系统和 Windows 11 x64。
2. 在可写的固定文件夹中解压并运行 `LitePad.exe`。免安装，无需另装运行库。界面为简体中文。
3. 直接输入内容，或将文件拖进窗口。按 `Ctrl+S` 保存，按 `Alt+S` 调整设置。

发行文件未做数字签名。可用 PowerShell 执行 `Get-FileHash .\LitePad.exe -Algorithm SHA256`，与同一发行页的 `SHA256SUMS.txt` 中对应文件的摘要比较。

## 用 LitePad 做什么

| 场景 | 操作 |
| --- | --- |
| 记录想法 | 可为纯文本设置三级标题、加粗和斜体。列表按回车续写，空项再按回车退出。 |
| 阅读代码 | 按扩展名选择语法高亮，支持 Python、C++、JavaScript、JSON、SQL 等。也可以从状态栏切换语言。 |
| 整理日志 | 用 `Ctrl+H` 开启查找替换，按行匹配正则表达式。超过 20 MiB 或单行超过 100,000 字节时默认暂停高亮、折叠和自动换行。 |
| 处理旧文件 | 支持 UTF-8、UTF-16、GB18030 等编码，保留混合换行。遇到乱码可先换编码重新加载。 |
| 继续上次工作 | 启动时可恢复全部会话、仅恢复未保存草稿，或打开空白页。 |
| 调整工作区 | 支持深浅主题、字体与行距、工具栏按钮显隐，以及可选的 Windows“打开方式”集成。 |

**文件与隐私。** 标题、粗体和斜体记录在程序旁的 `LitePad.ini` 中，TXT 仅包含正文和可见的列表前缀。INI 还可能包含最近文件的绝对路径。未保存的草稿以明文放在 `session/`。分享软件时请使用发行包，保留自己的配置和草稿。

## 界面预览

| 语法高亮 | 查找与替换 |
| --- | --- |
| ![Python 深色高亮](docs/images/代码高亮.png) | ![查找与替换](docs/images/查找替换.png) |

[字体与行距](docs/images/字体和行距.png) · [关于 LitePad](docs/images/关于LitePad.png) · [快捷键和数据迁移](docs/使用说明.md)

## 性能参考

在一台 Windows 11 x64 电脑上，空白窗口就绪中位数为 11.72 ms，打开 50 MiB UTF-8 日志为 78.07 ms。测试使用预热后的系统文件缓存和隐藏窗口，每个场景测量 15 次，计时到编辑器响应且内容就绪。桌面首次显示和冷启动耗时会有差异。[测试方法与内存数据](docs/性能测试.md)

## 从源码构建

需要 Windows x64、Python 3.10+ 和 [LLVM-MinGW 20250114](https://github.com/mstorsjo/llvm-mingw/releases/tag/20250114)。将 `llvm-mingw-20250114-ucrt-x86_64.zip` 放入 `packages/` 后，在仓库根目录执行以下命令。

```powershell
python -B tools/build.py --clean
```

编译成功会在根目录生成 `LitePad.exe`。仓库含编译所需的 Scintilla 5.7.0、Lexilla 5.6.0 源码，以及图标和构建脚本。[完整构建与验证方法](docs/构建说明.md)

## 贡献与许可

[更新记录](CHANGELOG.md) · [参与开发](CONTRIBUTING.md) · [报告安全问题](SECURITY.md)

Copyright (C) 2026 IvenSu。LitePad 自有代码与资源采用 [GNU GPL 第 3 版](LICENSE)（仅此版本，`GPL-3.0-only`），允许依照该协议修改和再分发。本软件不提供担保。第三方组件保留各自的版权和授权条件，详见 [第三方声明](THIRD_PARTY_NOTICES.txt)。

[下载本版本完整源码和构建脚本](https://github.com/IvenSu/LitePad/releases/download/v1.4.0/LitePad-1.4.0-source.zip)
