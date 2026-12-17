# Contributing to ac-srv-manager

Thanks for your interest in improving ac-srv-manager. This document explains how to set up a
development environment and how changes are proposed and reviewed.

## Ground rules

- Be respectful and constructive in issues, reviews and discussions.
- Use the project's domain language. The terms defined in [GLOSSARY.md](GLOSSARY.md)
  (**Game Root**, **Server Preset**, **Runtime Stage**, ...) are the names used in code, UI
  and docs. Avoid the synonyms the glossary lists under *Avoid*.
- Respect the Architecture Decision Records in [`docs/adr/`](docs/adr/). If a change conflicts with
  an ADR, open an issue to discuss a new or superseding ADR first.

## Finding work

Work is tracked in [GitHub Issues](https://github.com/itsmrma/ac-srv-manager/issues).
Issues labelled `ready-for-human` or `ready-for-agent` are specified and ready to pick up.
Comment on an issue before starting so work isn't duplicated.

## Development setup

1. Install Visual Studio 2022 (17.14+) or Visual Studio 2026, or the matching Build Tools, with the
   **Desktop development with C++** workload and a Windows SDK 10.0.26100 or newer.
2. Clone the repository and build:

   ```powershell
   .\scripts\build.ps1 -Configuration Debug
   ```

   The first build restores the Windows App SDK and C++/WinRT from nuget.org.
3. Run the app: `build\bin\x64\Debug\ac_srv_app\ac-srv-manager.exe`.

You can also open `ac-srv-manager.sln` in Visual Studio and build the `x64` platform.

## Architecture in one paragraph

All domain logic (INI parsing and rendering, mod scanning, presets, preflight checks, staging,
process supervision, the UDP protocol) lives in **`ac_srv_core`**, a pure C++20 static library with
no WinUI/WinRT dependencies. **`ac_srv_app`** is a thin WinUI 3 layer on top of it. Keep new logic
in the core so it can be tested headlessly (see ADR 0004).

## Tests

- Tests live in `tests/core/` and use Catch2 v3 (vendored in `third_party/catch2/`).
- Test **observable behavior through the public `ac_srv_core` interface**: given inputs or
  fixtures, assert outputs, files written, packets relayed or state transitions. Don't test private
  helpers or internal data structures.
- Use real temporary directories and real loopback sockets. Only the Process/HTTP and the Steam
  registry/public IP boundaries are replaced with test adapters.
- Write the failing test first, then the minimal code that makes it pass (red, then green).
- Run the suite with `.\scripts\build.ps1 -CoreOnly` or
  `build\bin\x64\<Configuration>\ac_srv_core_tests\ac_srv_core_tests.exe`.

## Coding conventions

- C++20, `/W4`, warnings as errors in `ac_srv_core` and the tests.
- Namespaces: `ac_srv::core` for the core library, `AcSrvApp` for the app.
- Every user-visible string goes in `src/app/Strings/en-US/Resources.resw`, never hard-coded,
  so the UI can be translated later.
- No global package managers: new C++ dependencies are vendored under `third_party/` with their
  license, or restored per-project from NuGet.

## Commits and pull requests

- Keep commits small and focused. Use [Conventional Commits](https://www.conventionalcommits.org/)
  style subjects (`feat(core): ...`, `fix(app): ...`, `docs: ...`, `build: ...`, `ci: ...`).
- Open a pull request against `main` and fill in the template. Link the issue it closes.
- CI must pass: the solution builds for x64 and the core tests pass on `windows-latest`.
- By contributing you agree that your contributions are licensed under the [MIT License](LICENSE).
