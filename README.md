Jyutping
======

<a href="https://www.instagram.com/jyutping_app">
        <img src="images/badge-instagram.png" alt="Instagram" width="150"/>
</a>
<a href="https://www.threads.net/@jyutping_app">
        <img src="images/badge-threads.png" alt="Threads" width="150"/>
</a>
<a href="https://t.me/jyutping">
        <img src="images/badge-telegram.png" alt="Telegram" width="150"/>
</a>
<a href="https://jq.qq.com/?k=4PR17m3t">
        <img src="images/badge-qq.png" alt="QQ" width="150"/>
</a>
<br>
<br>

Cantonese input method for Windows.

Also available on other systems:
- [iOS and macOS](https://github.com/yuetyam/jyutping)
- [Android](https://github.com/yuetyam/jyutping-android)
- [HarmonyOS](https://github.com/yuetyam/jyutping-harmony)

## Screenshots
<img src="images/screenshot.png" alt="Screenshot of Jyutping for Windows" width="316"/>

## Download and install

Please visit our website: https://jyutping.app

## How to build

- Windows 11 (x64 or ARM64)
- Visual Studio 2026, Windows 11 SDK, .NET 10 SDK, C++ desktop toolchain, and WinUI toolchain
- Rust toolchain

From a Visual Studio Developer PowerShell at the repository root, generate the dictionary and build the native solution. This example builds Debug for ARM64.

```powershell
cargo run --locked --release --manifest-path preparing\Cargo.toml
msbuild Jyutping.sln /p:Configuration=Debug /p:Platform=ARM64
```

The solution supports `Win32`, `x64`, `ARM64`, and `ARM64EC` in Debug and Release. It builds the TSF DLL and the applicable native updater and copies `Jyutping\Resources\ime.sqlite3` beside the DLL. The TSF DLL owns composition and the candidate window, and the Rust backend handles lookup, durable preferences, and input memory. Build the backend and WinUI Settings separately for development or use the packaging script to build the full product. [Backend and Settings development](backend/README.md)

## Packaging

- The generated dictionary and the Rust targets `x86_64-pc-windows-msvc` and `aarch64-pc-windows-msvc`
- Inno Setup 7
- The official Inno Setup `ChineseSimplified.isl` and `ChineseTraditional.isl` language files installed in the compiler's `Languages` directory, normally `C:\Program Files\Inno Setup 7\Languages`

Create both installer EXEs from the repository root in the same Developer PowerShell.

```powershell
pwsh -File packaging\Build-Installers.ps1
```

The script builds and stages the TSF DLLs, native backend and updater, self-contained Settings, dictionary, and runtime files. It uses the version in `version.txt` by default and writes the installers and their checksums.

```text
packaging\output\jyutping-v<version>-x64.exe
packaging\output\jyutping-v<version>-arm64.exe
packaging\output\SHA256SUMS.txt
```

The x64 installer serves x64 and x86 hosts. The ARM64 installer uses ARM64X for native ARM64 and emulated x64 hosts. Uninstall through Windows Apps & Features preserves preferences and learned words. [Installer layout and release workflow](packaging/README.md)

## Credits
- [WinSparkle](https://github.com/vslavik/winsparkle) (App update framework)
- [Rime-Cantonese](https://github.com/rime/rime-cantonese) (Cantonese Lexicon)
- [OpenCC](https://github.com/BYVoid/OpenCC) (Traditional-Simplified Character Conversion)
- [JetBrains](https://www.jetbrains.com/) (Licenses for Open Source Development)

## Support this project
Website: https://jyutping.app/donate

愛發電: https://afdian.com/a/jyutping

Ko-fi: https://ko-fi.com/zheung

Patreon: https://patreon.com/bingzheung

PayPal: https://paypal.me/bingzheung

Bitcoin: `bc1qx5tjmlvq8ydmfzxt5fru7vqq0khjkhf2savheh`

<img src="images/sponsor.jpg" alt="WeChat Sponsor" width="180"/>
