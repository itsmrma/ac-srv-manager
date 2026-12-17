# ac-srv-manager

A native Windows desktop application for creating, configuring, running, monitoring and
exporting **Assetto Corsa** dedicated servers (Kunos `acServer.exe`).

Built with WinUI 3 / Windows App SDK in C++20 / C++/WinRT, with a Fluent Design shell
(Mica on Windows 11, Acrylic fallback, system light/dark theme).

> **Status:** v0.1.0 (pre-release). The repository currently contains the buildable
> application shell, the core library and its test harness. Feature work is tracked in
> [GitHub Issues](https://github.com/itsmrma/ac-srv-manager/issues); see the
> [v1 specification](https://github.com/itsmrma/ac-srv-manager/issues/1).

## Planned for v1

- Automatic **Game Root** detection across all Steam libraries, plus a manual picker.
- Cached **Mod Library** (cars, tracks, layouts, skins, weather) with one-click **Library Refresh**.
- Isolated **Server Presets** with auto-saved **Draft State** and explicit **Committed Snapshots**.
- Full `server_cfg.ini` / `entry_list.ini` coverage, including **CSP Extensions**.
- **Preflight Checks**, concurrent **Server Instances** in isolated **Runtime Stages**,
  a live **Console Stream** and Live Monitor.
- A transparent **UDP Plugin Relay**, so built-in monitoring works alongside sTracker,
  RealPenalty or Kissmyrank.
- **Server Package** export for remote Windows and Linux hosts.

Terms in bold are defined in the [glossary](GLOSSARY.md). Architectural decisions are recorded in
[`docs/adr/`](docs/adr/).

## Using the app

1. **First run.** The app looks for Assetto Corsa in all your Steam libraries and picks the
   installation as the **Game Root**. If none is found, or you want another, choose the folder in
   **Settings**. The **Mod Library** (cars, tracks, layouts, skins, weather) is scanned once and
   cached; use **Refresh** in the library control to load newly installed or removed content without restarting. Your files in the Game Root are
   never modified.
2. **Server Presets.** The **Dashboard** lists your presets. Create a new one, duplicate or rename
   one, or import an existing `server_cfg.ini` + `entry_list.ini` or a Content Manager server
   preset. Every preset is stored separately under `%LocalAppData%\ac-srv-manager`. Edits are kept
   as a draft automatically; **Save** makes the current state a snapshot and **Revert** goes back to
   the last one.
3. **Editing.** The pages in the left menu cover the whole configuration: **Server** (name,
   passwords, ports, plugins, welcome message, blacklist, join link), **Track & Cars**, **Entry
   List**, **Sessions**, **Weather & Conditions**, **Rules & Realism** and **CSP Extensions**.
   **Raw INI & Diff** shows the exact files that will be written and what changed since the last
   save; lines the app does not model (comments, unknown keys) are preserved.
4. **Preflight.** The **Preflight** button checks ports, installed content, the entry list,
   checksum files, sessions and CSP fields. Errors block starting and exporting; warnings let you
   continue. Select a problem to jump to the page that fixes it.
5. **Run and monitor.** **Start** runs the Game Root's `acServer.exe` in a **Runtime Stage**
   (a private copy of the files it needs), so several presets can run side by side if their ports
   differ. **Stop** asks the server to shut down cleanly and ends it if it does not. The console
   output is searchable and filterable, and the **Live Monitor** shows connected drivers, chat and the session status, with chat and next-session controls. A built-in UDP relay lets plugins such as sTracker keep receiving their
   data.
6. **Export.** **Export Server Package** on the Dashboard writes a self-contained server (folder
   or ZIP, for Windows or Linux) with the preset's configuration, only the needed content, and
   checksum files, ready to upload to a remote host.
## Requirements

**To run:** Windows 10 version 2004 (build 19041) or later, x64. The app is distributed
**unpackaged and self-contained**, so you don't need to install the Windows App Runtime
separately.

**To build:**

- Visual Studio 2022 (17.14+) or Visual Studio 2026, any edition, or the matching Build Tools,
  with the **Desktop development with C++** workload (MSVC v143 or v145 toolset).
- Windows 10/11 SDK 10.0.26100 or newer.
- Internet access on the first build so NuGet can restore the Windows App SDK and C++/WinRT.

You don't need vcpkg, the UWP workload or the WinUI project templates. Third-party C++
dependencies are vendored under [`third_party/`](third_party/).

## Building

From a PowerShell prompt at the repository root:

```powershell
.\scripts\build.ps1                      # Release build of everything + core unit tests
.\scripts\build.ps1 -Configuration Debug
.\scripts\build.ps1 -CoreOnly            # core library + tests only (no WinUI)
.\scripts\build.ps1 -PlatformToolset v145
```

The script finds MSBuild through `vswhere`. To call MSBuild yourself:

```powershell
msbuild ac-srv-manager.sln -restore -m -p:Configuration=Release -p:Platform=x64
build\bin\x64\Release\ac_srv_core_tests\ac_srv_core_tests.exe
```

The platform toolset is picked from the Visual Studio version (v143 on VS 2022, v145 on VS 2026).
To override it, pass `-p:PlatformToolset=...` or set the `AC_SRV_PLATFORM_TOOLSET` environment
variable for the script.

The app is written to `build\bin\x64\<Configuration>\ac_srv_app\ac-srv-manager.exe`, alongside
the Windows App SDK runtime files it needs. You can copy that folder as a whole.

## Installing

Download from the [Releases](https://github.com/itsmrma/ac-srv-manager/releases) page:

- `ac-srv-manager-<version>-win-x64-setup.exe`: Inno Setup installer (per-user by default, Start Menu shortcut, uninstaller; your presets in `%LocalAppData%\ac-srv-manager` are kept on uninstall).
- `ac-srv-manager-<version>-win-x64-portable.zip`: extract anywhere and run `ac-srv-manager.exe`. No prerequisites, the Windows App Runtime is bundled.

## Packaging a release

```powershell
.\scripts\build.ps1                          # Release build + core tests
.\scripts\package.ps1 -Version 1.0.0         # dist\*.zip and dist\*-setup.exe (needs Inno Setup 6: winget install JRSoftware.InnoSetup)
.\scripts\package.ps1 -Version 1.0.0 -SkipInstaller
.\scripts\tests\smoke-portable.ps1 -Zip dist\ac-srv-manager-1.0.0-win-x64-portable.zip
```

Pushing a tag `vMAJOR.MINOR.PATCH` runs `.github/workflows/release.yml`, which builds, runs the
tests, packages both artefacts and attaches them to a GitHub Release. The workflow can also be run
manually (`workflow_dispatch`) as a dry run that only uploads workflow artefacts.

## Repository layout

| Path | Contents |
| --- | --- |
| `src/core/` | `ac_srv_core`: pure C++20 static library with all domain logic. No WinUI/WinRT dependencies. |
| `src/app/` | `ac_srv_app`: WinUI 3 presentation layer (`ac-srv-manager.exe`). |
| `src/app/Strings/en-US/` | English UI strings (`Resources.resw`). |
| `tests/core/` | Headless Catch2 tests for the public `ac_srv_core` interface. |
| `third_party/` | Vendored dependencies (Catch2, SQLite, nlohmann/json). |
| `scripts/` | Build tooling. |
| `docs/adr/` | Architecture Decision Records. |

## Contributing

Contributions are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md). To report a security issue,
see [SECURITY.md](SECURITY.md).

## License

[MIT](LICENSE). Vendored third-party components keep their own licenses: Catch2 is under the
Boost Software License 1.0 (see `third_party/catch2/LICENSE.txt`), nlohmann/json under the MIT
License (see `third_party/nlohmann_json/LICENSE.MIT`), and SQLite is in the public domain
(see `third_party/sqlite/LICENSE.md`). Assetto Corsa is a trademark of
Kunos Simulazioni. This project is not affiliated with or endorsed by Kunos Simulazioni.
