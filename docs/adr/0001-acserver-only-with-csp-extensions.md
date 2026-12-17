# Target acServer.exe exclusively with first-class CSP extensions

We target the official Kunos `acServer.exe` binary exclusively—with no multi-engine abstraction layer for AssettoServer—while supporting Custom Shaders Patch (CSP), Sol/Pure, and Content Manager extensions that layer onto `acServer.exe`. Modeling a single server engine keeps the configuration schema, validation rules, runtime staging, and binary UDP protocol exact instead of diluting them behind a lowest-common-denominator interface.

## Considered Options

- **Multi-engine abstraction (acServer + AssettoServer)**: rejected because AssettoServer uses divergent YAML configs (`extra_cfg.yml`), AI traffic plugins, and a different lifecycle; supporting both or pre-abstracting for it would add speculative complexity across every UI page and serializer.
- **Kunos vanilla only**: rejected because modern Assetto Corsa multiplayer relies heavily on CSP extensions (minimum CSP version, `csp_extra_options.ini`, Sol/Pure weather controllers, extended physics, and missing-mod download links) while still running on `acServer.exe`.
