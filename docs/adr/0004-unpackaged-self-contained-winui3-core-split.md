# Ship Unpackaged Self-Contained WinUI 3 over a pure C++20 core seam

`ac-srv-manager` ships as an **Unpackaged, Self-Contained (`x64`) WinUI 3 (C++/WinRT)** executable distributed via portable ZIP and Windows installer, split strictly into two layers: `ac_srv_core` (a pure C++20 static library with zero WinUI/XAML dependencies) and `ac_srv_app` (the WinUI 3 UI layer). Going unpackaged avoids MSIX code-signing barriers for open-source GitHub releases and removes AppContainer filesystem virtualization friction when accessing Steam libraries, `acServer.exe`, and Content Manager presets.

## Considered Options

- **Packaged MSIX**: rejected because unsigned MSIX packages force open-source users to install self-signed certificates or enable Developer Mode, and complicate direct filesystem interop with Steam/Content Manager paths.
- **Framework-Dependent Unpackaged**: rejected because requiring end users to separately install the matching Windows App Runtime version increases first-run support friction compared to a self-contained bundle.
- **Monolithic WinUI 3 project**: rejected because coupling INI/JSON/UDP/process logic to XAML/WinRT makes unit testing in headless CI slow and brittle.

## Consequences

- All domain logic, parsers, validators, staging, and UDP protocol codecs are unit-tested headlessly through `ac_srv_core`'s interface in GitHub Actions without spinning up a WinUI window.
- Release artifacts are larger (~60–80 MB) due to bundling the Windows App SDK runtime, in exchange for zero-prerequisite first-run execution on Windows 10 (19041+) and Windows 11.
