# Isolate Server Presets with per-instance Runtime Stages

Each **Server Preset** is stored in its own directory under `%LocalAppData%\ac-srv-manager\presets\<id>\`, and launching a **Server Instance** prepares an isolated **Runtime Stage** working directory rather than writing to `<Game Root>\server\cfg\`. This allows multiple servers to run concurrently with independent `blacklist.txt`, `welcome_message.txt`, `results/`, and `logs/` directories without ever mutating the user's Steam Assetto Corsa installation.

## Consequences

- Launching a server extracts only the small checksum files (`data.acd` or `data/`, `models*.ini`, `surfaces.ini`, `drs_zones.ini`, and `system/data/surfaces.ini`) from the **Game Root** into the **Runtime Stage**, keeping launch overhead low while guaranteeing checksum fidelity.
- The exact same staging pipeline powers **Server Package** export for remote Windows and Linux hosts (bundling `acServer.exe` or the Linux `acServer` binary from the **Game Root**).
