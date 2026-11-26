# Windows installers and updates

The language-bar settings menu launches the native `JyutpingUpdater.exe` from `Program Files\Jyutping\Updater`. The helper uses WinSparkle 0.9.4 and checks `https://jyutping.app/windows.xml` only when the user selects **Check for updates**. Automatic checks and their permission prompt are disabled before every initialization. Downloaded installers open with the full existing Inno Setup UI and request elevation through the installer.

## Build and staging

`version.txt` supplies the default product version. Build from a Visual Studio 2026 Developer PowerShell with .NET 10, the `x86_64-pc-windows-msvc` and `aarch64-pc-windows-msvc` Rust targets, and the generated `Jyutping\Resources\ime.sqlite3`. The script switches Visual Studio's target architecture before building each native server and Settings publish. It copies the app-local VC145 runtime from `VCToolsRedistDir`.

Install Inno Setup 7 with the official `ChineseSimplified.isl` and `ChineseTraditional.isl` files in its `Languages` directory. The script finds the compiler in the usual Program Files locations or on `PATH`. Use `-InnoSetupCompiler <path>` to select it explicitly.

```powershell
pwsh -File packaging\Build-Installers.ps1
pwsh -File packaging\Build-Installers.ps1 -AppVersion 0.13.0
```

The default invocation builds the required Release payloads and stages them under `packaging\stage`. The DLL builds used for installers go to `backend\target\installer-Release\IME\<platform>`. The native server and Settings publish for each architecture go to `backend\target\installer-Release\<architecture>`. The updater comes from `JyutpingUpdater\bin\<platform>\Release`. Use `-SkipBuild` with a complete, matching set of these outputs and the generated dictionary. Packaging checks available version metadata, binary architectures, and Settings startup resources even with `-SkipBuild`.

| Staged under `packaging\stage` | x64 package | ARM64 package |
| --- | --- | --- |
| TSF DLLs | `x64\Jyutping.dll` and `x86\Jyutping.dll` | ARM64X `Jyutping.dll` from the ARM64EC build |
| Bundled dictionary | `ime.sqlite3` | `ime.sqlite3` |
| Backend and Settings | Native `JyutpingServer.exe` and complete `Settings\` publish | Native `JyutpingServer.exe` and complete `Settings\` publish |
| App-local Visual C++ runtime | `CRT\` and `CRT-x86\` | `CRT\` |
| Manual updater | Native executable, WinSparkle DLL, and notices under `Updater\` | Native executable, WinSparkle DLL, and notices under `Updater\` |

The x64 package requires Windows 10 version 1809 (build 17763) or later. The ARM64 package requires Windows 11 (build 22000) or later because it ships the ARM64X IME. The generated appcast declares the corresponding minimum for each package.

The installer records its native location in the `InstallPath` value under `HKLM\Software\Jyutping` in the 64-bit registry view. Clients of every architecture read that location. Use a test installation for end-to-end updater checks.

The updater stores its preferences under `HKCU\Software\Jyutping\WinSparkle`. Repeat invocations in the same logon activate the existing dialog.

## Backend and Settings

Both packages include the shared dictionary, a native Rust backend, and an unpackaged WinUI 3 Settings app with self-contained .NET and Windows App SDK runtimes and bundled notices. The x64 package puts its x86 TSF DLL, dictionary, and runtime under 32-bit Program Files. Both packages put the native server, Settings, updater, and primary TSF DLL under native Program Files.

Windows starts the backend at user sign-in. Open Settings from the Start menu or **More Settings** in the IME language bar. Upgrades and uninstall ask the current session's backend to finish outstanding requests and exit. If another session or a host still holds a required file, switch input methods, close Settings, or sign out of the affected sessions before retrying. Uninstall preserves durable preferences and learned words.

## Upgrading while files are in use

Before unregistering or copying files, the installer checks whether existing IME, dictionary, updater, and Settings files can be replaced. It then signals the current session's backend and checks its executable. If files remain in use, the installer asks the user to close applications and retry. Switching to another input method and signing out or restarting Windows may be necessary. Follow any restart prompt before relying on the new IME version. [Rollback and installed checks](../plans/21.client-server-production-cutover.md#production-cutover)

## Sign and prepare a release

Build final installers first. If Authenticode signing is used, apply it to staged product binaries and final installers through `-SignToolCommand` before generating Ed25519 signatures. The checksum file is generated from the final installer bytes.

The two installers and `SHA256SUMS.txt` are written to `packaging\output`. Archive them with the verified `windows.xml` generated from the same installer bytes.

The shared public key is defined in `Shared\UpdateConfiguration.h`. Provision the existing Mac release private key in the signing environment; the public key alone cannot sign a Windows release. Never generate a replacement production key or put private key material in this repository. `winsparkle-tool` accepts Sparkle's base64 seed and legacy key formats.

To sign the installers and generate the feed, supply the private key file and release notes.

```powershell
pwsh -File packaging\New-WindowsAppcast.ps1 -PrivateKeyFile C:\ReleaseSecrets\jyutping-ed25519 -ReleaseNotes 'Release notes for this version.'
```

If the Mac release environment already produced installer signatures, pass both signatures to generate the feed.

```powershell
pwsh -File packaging\New-WindowsAppcast.ps1 -X64Signature '<base64 signature>' -Arm64Signature '<base64 signature>' -ReleaseNotes 'Release notes for this version.'
```

By default, generation includes only the current release's x64 and ARM64 items. Pass `-PreviousAppcast <path>` only when earlier signed release items need to be retained. Generation verifies both final installers against the embedded production public key, checks version and architecture metadata, and writes `packaging\output\windows.xml` with correct lengths and HTTPS URLs. Regenerate the feed from the final installer bytes before archiving or uploading a release.

Upload installers under `https://dl.jyutping.app/jyutping-windows/<version>/` first, verify the downloaded bytes, then copy the generated feed to the website repository's root `windows.xml` and publish through its usual process. Coordinate the four localized Windows download pages, checksums, release notes, and sitemap dates. Feed publication is a release operation; ordinary development builds do not publish files or require a signing key.

Earlier installations without the updater helper must first update through the website's installer.

## Validation

Routine native verification uses `msbuild Jyutping.sln /p:Configuration=Debug /p:Platform=ARM64`. `Build-Installers.ps1` builds and checks the Release payloads for both installers. [0.13.0 validation record](../plans/21.client-server-production-cutover.md#production-cutover)

```powershell
pwsh -File tests\Test-UpdateRelease.ps1
pwsh -File tests\Test-UpdateRelease.ps1 -CreateFixtures
pwsh -File tests\Test-UpdaterInteraction.ps1
```

The release tests use temporary keys and an isolated copy of the release scripts to exercise valid and invalid signatures, modified installer bytes, product versions, architecture metadata, feed regeneration, XML escaping, dates, and lengths against the actual built installers. Production configuration is unchanged.

`-CreateFixtures` runs the same release tests with small version-resource fixtures instead of built installers; CI uses this mode without needing Inno Setup or production secrets. The interaction test briefly opens and closes the helper's own dialogs, checks repeat activation and subsequent launch, and confirms that the saved automatic-check state is disabled. It contacts the configured feed and never selects Install.

The installed validation matrix covers host architectures, Settings and updater activation, upgrade and cancellation, files in use, sign-in, and uninstall. See Plan 21 for the cutover follow-up and Plan 19 for the original updater scenarios. [Installed validation](../plans/21.client-server-production-cutover.md#deferred-installed-validation) · [WinSparkle roadmap](../plans/19.winsparkle-updates.md#milestone-6-validation-and-rollout)
