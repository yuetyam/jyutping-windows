# AGENTS.md

## Project Overview

Jyutping is a Windows input method for Cantonese romanization with normal Jyutping input and reverse lookup.

- `Jyutping/` builds the C++ in-process TSF COM DLL. It owns keystrokes, composition and document edits, the Direct2D/DirectWrite candidate window, and the language bar. It retains the in-process lookup engine for fallback.
- `backend/` builds the native Rust `JyutpingServer.exe`. It owns normal and reverse lookup, durable preferences, and input memory in the default path. The native client and Settings bridge share the MIDL local RPC contract. [Protocol](Shared/Protocol/README.md)
- `JyutpingSettings/` builds the self-contained C# WinUI 3 `JyutpingSettings.exe` with General, Fonts, Input Memory, and About pages. The Start menu and language-bar **More Settings** command open it. Cantonese/ABC input mode remains session-local.
- `JyutpingUpdater/` builds the separate native helper for **Check for updates**. `preparing/` generates the bundled dictionary.

## Git

Commit, revert, or push only when the user specifically requests that action.

## Build

- Develop on Windows 11 x64 or ARM64 with Visual Studio 2026, the Windows 11 SDK, the C++ desktop and WinUI toolchains, Rust, and the .NET 10 SDK for Settings.
- The x64 installer targets Windows 10 version 1809 (build 17763) or later and includes x64 and x86 TSF DLLs. The ARM64 installer targets Windows 11 (build 22000) or later and uses an ARM64X DLL for native ARM64 and emulated x64 hosts.
- `Jyutping.sln` builds the native IME and updater using MSBuild with C++23 and C17. The backend has a Cargo workspace and the Settings app publishes through its own .NET project. The IME enables the backend client by default and generates its MIDL stub during the native build.

From the repository root, generate the dictionary if it is missing or its inputs changed. For routine native verification, run only `Debug|ARM64`. The solution also supports `Win32`, `x64`, and `ARM64EC` in Debug and Release for broader builds when requested.

```powershell
cargo run --locked --release --manifest-path preparing\Cargo.toml
msbuild Jyutping.sln /p:Configuration=Debug /p:Platform=ARM64
```

The native build copies `Jyutping\Resources\ime.sqlite3` beside `Jyutping.dll`. Use a Visual Studio Developer PowerShell targeting the same architecture as Cargo or the Settings runtime identifier when building either component individually. [Backend build and tests](backend/README.md#arm64-development-build) · [Settings publish and smoke test](backend/README.md#settings-development)

## Packaging

Build both installers from a Visual Studio 2026 Developer PowerShell with the generated dictionary, the app-local Visual C++ runtime files from the toolchain, .NET 10, and the Rust targets `x86_64-pc-windows-msvc` and `aarch64-pc-windows-msvc`. Install Inno Setup 7 with the official `ChineseSimplified.isl` and `ChineseTraditional.isl` in its `Languages` directory.

```powershell
pwsh -File packaging\Build-Installers.ps1
```

The script builds the Release x64, Win32, and ARM64EC IME variants, both native server and updater binaries, and both self-contained Settings publishes. It stages the payloads under `packaging\stage` and writes the two installers and their checksums.

```text
packaging\output\jyutping-v<version>-x64.exe
packaging\output\jyutping-v<version>-arm64.exe
packaging\output\SHA256SUMS.txt
```

- `version.txt` is the default version. Pass `-AppVersion <version>` to override product metadata and installer filenames. `-SkipBuild` requires the complete matching installer payloads from an earlier build. [Staging layout and options](packaging/README.md#build-and-staging)
- Windows starts `JyutpingServer.exe --installed` at sign-in. The native install path is the `InstallPath` value under `HKLM\Software\Jyutping` in the 64-bit registry view. The x64 installer registers both TSF DLLs. Keep the ARM64 installer limited to the ARM64X DLL.
- Inno Setup owns uninstall through `unins000.exe` and Windows Apps & Features. It removes the sign-in registration and preserves user preferences and input memory.
- WinSparkle 0.9.4 is pinned under `third_party`. Automatic checks and their opt-in prompt stay disabled. `-SignToolCommand` applies Authenticode before feed generation. `packaging\New-WindowsAppcast.ps1` generates the feed after verifying the final installer signatures against the shared Mac public key. [Release workflow](packaging/README.md#sign-and-prepare-a-release)

## Debugging

Runtime logging is implemented in `Jyutping\Logger.cpp`.

- `Global::Log` writes each line to `OutputDebugStringW`.
- `Global::LogFilePath()` currently writes the file log under the temp directory, normally `%TEMP%\Jyutping\Logs\Jyutping.log`.
- Installed input memory is stored in `%LOCALAPPDATA%\Jyutping\memory.sqlite3`. The in-process engine uses `Global::UserDataDirectory()`, which prefers `%LOCALAPPDATA%\Jyutping` and falls back to the temp directory. Durable input preferences use `HKCU\Software\Jyutping\Preferences`.
- The installed backend and development listeners use the same local RPC endpoint for a given logon. Use a test logon for smoke tests that start a standalone listener. [Backend tests](backend/README.md#protocol-smoke-test)

## Coding and localization

Check the root `.editorconfig` for code style and formatting. Source code and comments have no fixed line-length limit.

### C++

- Match the style of the surrounding file, especially in COM and TSF interface implementations.
- Prefer descriptive names over cryptic abbreviations.
- For new private members, use a leading underscore, for example `_renderTarget`.
- Use camelCase for multi-word names, for example `_pageStartIndices`.
- Avoid adding Hungarian notation that only repeats type information.
- Use descriptive boolean names.
- Add comments where they clarify non-obvious behavior or important state.
- When adding/deleting source files, update both `Jyutping\Jyutping.vcxproj` and `Jyutping\Jyutping.vcxproj.filters`.

### Localization

Maintain distinct Cantonese (`yue`) and Hong Kong written Chinese (`zh-Hant-HK`) translations. Choose the Cantonese register for the audience and context.

## Porting from the Swift/macOS version of code

Keep Windows input dedicated to the 26-key QWERTY desktop layout. Use the Swift implementation in `apple-jyutping` as a reference for engine behavior and the portable memory format.
