# ac-srv-manager — Technical & Functional Specification

> All domain terms in bold or capitalized refer to [GLOSSARY.md](../GLOSSARY.md). Architectural rationales live in [docs/adr/](./adr/).

---

## 1. Scope & Non-Goals

### In Scope (v1)
- Native Windows 10 (19041+) / Windows 11 desktop application built with **WinUI 3 (Windows App SDK)** in **C++20 / C++/WinRT**, packaged as **Unpackaged + Self-Contained (`x64`)**.
- Full configuration coverage for official Kunos **`acServer.exe`** (`server_cfg.ini`, `entry_list.ini`, `welcome_message.txt`, `blacklist.txt`) plus **CSP / Sol / Pure / Content Manager** extensions (`TRACK=csp/<ver>/../<track>`, `csp_extra_options.ini`, extended physics, Sol/Pure weather controllers, `cm_content` **Mod Download Link** entries).
- Local **Game Root** detection (Steam registry + `libraryfolders.vdf` across drives) and first-run setup wizard, editable in Settings.
- Asynchronous, cached **Mod Library** scanner with tolerant JSON parsing and explicit hot **Library Refresh** (without restarting the app).
- Multi-preset management in `%LocalAppData%\ac-srv-manager\presets\` with hybrid **Committed Snapshot** + debounced **Draft State** auto-save, import from INI / Content Manager presets, and **Server Package** export (Windows & Linux).
- Multi-instance **Server Instance** execution in isolated **Runtime Stage** directories, live **Console Stream**, HTTP `INFO` status polling, and binary **UDP Plugin Relay** (supporting concurrent live admin/monitoring and an **External UDP Plugin**).
- Integrated helpers: **Preflight Check** engine, 1-click join link (`acmanager://race/online/join?...` + `IP:port` copy + optional public IP lookup), visual **Entry List** auto-generator, `welcome_message.txt` & `blacklist.txt` editors, and System Tray minimization while servers run.
- Open-source repository readiness: English UI (`.resw`-backed for future localization), MIT License, `README.md`, `CONTRIBUTING.md`, `SECURITY.md`, issue templates, and GitHub Actions CI.

### Explicitly Out of Scope (v1)
- AssettoServer or non-`acServer.exe` server engines ([ADR 0001](./adr/0001-acserver-only-with-csp-extensions.md)).
- Automatic router port forwarding (UPnP).
- MSIX / Microsoft Store packaging ([ADR 0004](./adr/0004-unpackaged-self-contained-winui3-core-split.md)).
- Built-in non-English UI translations (architecture is `.resw`-ready; English ships in v1).

---

## 2. System & Deep-Module Architecture

The codebase is split across a strict **Seam** between a pure C++20 static library (`ac_srv_core`) and the WinUI 3 presentation executable (`ac_srv_app`), with a headless unit test binary (`ac_srv_core_tests`) exercising `ac_srv_core` across its public **Interfaces**.

```
┌──────────────────────────────────────────────────────────────────────────┐
│                         ac_srv_app (WinUI 3 / C++/WinRT)                 │
│  MainWindow (Mica/Acrylic, System Tray) • NavigationView • 10 Views      │
│  ViewModels (Observable state, UI-thread dispatch, .resw localization)   │
└────────────────────────────────────┬─────────────────────────────────────┘
                                     │  Core Seam (pure C++20 interfaces)
┌────────────────────────────────────▼─────────────────────────────────────┐
│                        ac_srv_core (Static Lib, C++20)                   │
│                                                                          │
│  ┌─────────────────────┐  ┌─────────────────────┐  ┌──────────────────┐  │
│  │   ModLibraryModule  │  │  PresetStoreModule  │  │ ConfigCodecModule│  │
│  │  • SteamDetector    │  │  • Snapshot + Draft │  │  • INI/CSP/Entry │  │
│  │  • TolerantJSON     │  │  • CM/INI Import    │  │  • Diff Engine   │  │
│  │  • SQLite Index     │  │  • AppSettings      │  │  • JoinLinkGen   │  │
│  └─────────────────────┘  └─────────────────────┘  └──────────────────┘  │
│                                                                          │
│  ┌─────────────────────┐  ┌─────────────────────┐  ┌──────────────────┐  │
│  │   PreflightModule   │  │  StageExportModule  │  │ ServerRuntimeMod │  │
│  │  • Port conflicts   │  │  • Checksum extract │  │  • ProcessSpawn  │  │
│  │  • Pitbox/Mod check │  │  • Runtime Stage    │  │  • ConsoleStream │  │
│  │  • EntryList Gen    │  │  • Win/Linux Export │  │  • HttpInfo +    │  │
│  └─────────────────────┘  └─────────────────────┘  │    UdpPluginRelay│  │
│                                                    └──────────────────┘  │
└──────────────────────────────────────────────────────────────────────────┘
```

### Deep Module Catalog (`ac_srv_core`)

Each **Module** hides substantial complexity behind a small, testable **Interface** accepting injected **Adapters** (filesystem, process launcher, socket I/O, clock) where behavior varies between production and tests:

1. **`ModLibraryModule`**
   - **Interface**: `DetectGameRoots()`, `ValidateGameRoot(path)`, `LoadCachedIndex()`, `RefreshAsync(mode, progressCb, cancelToken)`, `QueryCars(filter)`, `QueryTracks(filter)`, `QueryWeathers()`, `ResolvePreviewPaths(...)`.
   - **Hidden Implementation**: Windows registry + Valve VDF parser (`libraryfolders.vdf`), multi-threaded directory scanner, tolerant AC JSON sanitizer (BOM strip, raw control-char escaping inside strings, trailing comma removal, Windows-1252 → UTF-8 conversion), SQLite3 local cache with folder mtime invalidation, tyre compound extractor (`data/tyres.ini` & `data.acd` header/entry scan), multi-layout track resolution (`ui/ui_track.json` vs `ui/<layout>/ui_track.json`).
2. **`ConfigCodecModule`**
   - **Interface**: `ParseServerCfg(text)`, `RenderServerCfg(preset, renderOpts)`, `ParseEntryList(text)`, `RenderEntryList(entryList)`, `ParseCspExtraOptions(text)`, `RenderCspExtraOptions(csp)`, `ComputeUnifiedDiff(committed, draft)`, `BuildJoinLink(preset, host)`.
   - **Hidden Implementation**: Order-preserving INI parser/writer with unknown-key preservation (so hand-edited or exotic keys are never silently lost), CSP track prefix encoding (`csp/<minVer>/../<track>`), Sol/Pure `GRAPHICS` string codec (`<weather>_type=<id>_time=<sec>_mult=<n>_start=<unix>`), CM `cm_content` link encoding, lossless round-trip formatting.
3. **`PresetStoreModule`**
   - **Interface**: `ListPresets()`, `LoadPreset(id)`, `SaveDraft(preset)`, `CommitSnapshot(id)`, `RevertToSnapshot(id)`, `CreatePreset(...)`, `DuplicatePreset(id)`, `DeletePreset(id)`, `ImportFromIniPair(cfgPath, entryPath)`, `ImportFromContentManager(cmDir)`.
   - **Hidden Implementation**: Atomic file writes (`tmp` + `ReplaceFileW`), JSON metadata + INI snapshot/draft layout under `%LocalAppData%\ac-srv-manager\presets\<uuid>\`, debounced auto-save coordination, Content Manager server preset parser.
4. **`PreflightModule`**
   - **Interface**: `Validate(preset, modLibrary, activeInstances)` → `PreflightReport { errors[], warnings[] }`, `GenerateEntryList(spec, modLibrary)` → `EntryList`.
   - **Hidden Implementation**: Cross-preset port collision check (`UDP_PORT`, `TCP_PORT`, `HTTP_PORT`, `UDP_PLUGIN_LOCAL_PORT`), OS port-bind probe, pitbox capacity check against active **Track Layout**, missing **Car**/**Track**/**Skin** detection, checksum source verification (`data.acd` or `data/`, `surfaces.ini`, `models*.ini`), `MAX_CLIENTS` vs `EntryList.size()` checks, CSP version syntax checks, and pitbox-aware **Entry List** generation with round-robin skin assignment and CSV/GUID import.
5. **`StageExportModule`**
   - **Interface**: `PrepareRuntimeStage(preset, gameRoot, relayOverride)` → `RuntimeStagePaths`, `ExportServerPackage(preset, gameRoot, targetOs, outputDirOrZip, progressCb)`.
   - **Hidden Implementation**: Extracts minimal checksum payload from **Game Root** (`content/cars/<id>/data.acd` or `data/*`, `content/tracks/<id>/models*.ini`, `surfaces.ini`, `drs_zones.ini`, `system/data/surfaces.ini`), writes rendered `cfg/server_cfg.ini`, `cfg/entry_list.ini`, `blacklist.txt`, `welcome_message.txt`, `csp_extra_options.ini`, and (for **Server Package** export) bundles `acServer.exe` (Windows) or `acServer` (Linux) + startup scripts (`start.bat` / `start.sh`) + optional ZIP packaging.
6. **`ServerRuntimeModule`**
   - **Interface**: `Start(presetId, stagePaths, relayConfig)`, `Stop(presetId)`, `Restart(presetId)`, `GetStatus(presetId)`, `SendAdminCommand(presetId, cmd)`, `SubscribeLogs(presetId, cb)`, `SubscribeTelemetry(presetId, cb)`, `RunningCount()`, `StopAll()`.
   - **Hidden Implementation**: Win32 `CreateProcessW` + Job Object (`JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE` optionally toggled, clean Ctrl-Break/Terminate shutdown), async pipe readers for `stdout`/`stderr` into ring-buffered **Console Stream**, WinHTTP poller for `http://127.0.0.1:<HTTP_PORT>/INFO`, and the Winsock2 **UDP Plugin Relay** implementing the Kunos `acServer` binary UDP protocol.

---

## 3. Complete `acServer.exe` & CSP Configuration Model

Every documented `acServer.exe` parameter is modeled as a strongly typed field, plus an **Extra / Preserved Keys** map per INI section so unrecognized or future keys round-trip losslessly.

### 3.1 `server_cfg.ini` — `[SERVER]`

| Category | INI Keys |
|---|---|
| **Identity & Access** | `NAME`, `PASSWORD`, `ADMIN_PASSWORD`, `REGISTER_TO_LOBBY`, `WELCOME_MESSAGE`, `AUTH_PLUGIN_ADDRESS`, `DESCRIPTION` (CM/CSP) |
| **Track & Cars** | `TRACK` (with optional `csp/<minVer>/../` prefix), `CONFIG_TRACK`, `CARS` (semicolon-separated), `MAX_CLIENTS`, `LEGAL_TYRES` (semicolon-separated short names) |
| **Network & Performance** | `UDP_PORT`, `TCP_PORT`, `HTTP_PORT`, `CLIENT_SEND_INTERVAL_HZ`, `SEND_BUFFER_SIZE`, `RECV_BUFFER_SIZE`, `SLEEP_TIME`, `MAX_BALLAST_KG` |
| **UDP Plugin** | `UDP_PLUGIN_LOCAL_PORT`, `UDP_PLUGIN_ADDRESS` |
| **Time & Sun** | `SUN_ANGLE` (-80..80, mapped to 08:00–18:00 in UI with live time-of-day slider), `TIME_OF_DAY_MULT` |
| **Mode & Flow** | `PICKUP_MODE_ENABLED`, `LOOP_MODE`, `LOCKED_ENTRY_LIST`, `RESULT_SCREEN_TIME`, `RACE_OVER_TIME`, `RACE_GAS_PENALTY_DISABLED`, `START_RULE` (0=Car locked, 1=Teleport to pits, 2=Drive-through), `RACE_PIT_WINDOW_START`, `RACE_PIT_WINDOW_END`, `REVERSED_GRID_RACE_POSITIONS`, `QUALIFY_MAX_WAIT_PERC`, `MAX_CONTACTS_PER_KM`, `RACE_EXTRA_LAP` |
| **Assists & Realism** | `ABS_ALLOWED` (0/1/2), `TC_ALLOWED` (0/1/2), `STABILITY_ALLOWED`, `AUTOCLUTCH_ALLOWED`, `TYRE_BLANKETS_ALLOWED`, `FORCE_VIRTUAL_MIRROR`, `FUEL_RATE`, `DAMAGE_MULTIPLIER`, `TYRE_WEAR_RATE`, `ALLOWED_TYRES_OUT` (-1..4) |
| **Voting & Moderation** | `KICK_QUORUM`, `VOTING_QUORUM`, `VOTE_DURATION`, `BLACKLIST_MODE` (0=Kick, 1=Ban until restart, 2=Ban to `blacklist.txt`) |

### 3.2 `server_cfg.ini` — Sessions, Dynamic Track, Weather & CSP

- **`[BOOK]`** (optional, when Pickup Mode = 0): `NAME`, `TIME`
- **`[PRACTICE]`** (optional): `NAME`, `TIME`, `IS_OPEN` (0/1)
- **`[QUALIFY]`** (optional): `NAME`, `TIME`, `IS_OPEN` (0/1)
- **`[RACE]`** (optional): `NAME`, `LAPS` (mutually exclusive with `TIME`), `TIME`, `EXTRA_LAP`, `WAIT_TIME`, `IS_OPEN` (0=No join, 1=Free join, 2=Free join with pit start / late join)
- **`[DYNAMIC_TRACK]`**: `SESSION_START` (%), `RANDOMNESS`, `SESSION_TRANSFER` (%), `LAP_GAIN`
- **`[WEATHER_0]` .. `[WEATHER_n]`**:
  - Vanilla: `GRAPHICS`, `BASE_TEMPERATURE_AMBIENT`, `BASE_TEMPERATURE_ROAD`, `VARIATION_AMBIENT`, `VARIATION_ROAD`, `WIND_BASE_SPEED_MIN`, `WIND_BASE_SPEED_MAX`, `WIND_BASE_DIRECTION`, `WIND_VARIATION_DIRECTION`
  - CSP / Sol / Pure extensions: structured UI builder that reads/writes the extended `GRAPHICS` descriptor (`<graphics_id>_type=<cspWeatherId>_time=<seconds>_mult=<multiplier>_start=<unixTimestamp>`) plus `__CM_GRAPHICS_OVERRIDE` / dynamic time controls.
- **`[DATA]`** (CSP/CM): `DESCRIPTION`, `EXSERVEREXE`, `EXSERVERBAT`, `EXSERVERHIDEWIN`, `WEBLINK`, `WELCOME_PATH`
- **CSP Extra Options (`csp_extra_options.ini` / inline `[CSP_EXTRA_OPTIONS]` & `[EXTRA_RULES]` / `[PITS_SPEEDING]` / `[CHAT]` / `[CUSTOM_COLOR_GRADING]` / `[PHYSICS]` / `[SCRIPT_...]`):**
  - Dedicated UI controls for common CSP server toggles:
    - Minimum CSP version (`TRACK=csp/<version>/../<track>`) with known version presets (e.g., 0.1.79, 0.2.0, 0.2.3, custom)
    - Extended Car Physics (`ALLOW_EXTENDED_PHYSICS` / CSP car/track physics flags)
    - Jump start / pit speeding penalties, wrong-way ghosting, disable headlights/horn spam, forced camera/neck/apps rules, custom rain wetness / puddles / water settings (`[RAIN_FX]`)
    - Full raw `csp_extra_options.ini` editor tab with syntax-friendly monospace input for arbitrary CSP Lua/script sections.
- **Mod Download Links (`cm_content`):**
  - Per-car and per-track URL mapping + optional version/checksum notes, exported in Content Manager-compatible format (`content.json` / `server_cfg` `[CONTENT]` metadata) so CM clients prompt one-click downloads for missing mods.

### 3.3 `entry_list.ini` — `[CAR_0]` .. `[CAR_n]`

| INI Key | Type / Notes |
|---|---|
| `MODEL` | **Car** ID |
| `SKIN` | **Skin** ID belonging to `MODEL` |
| `SPECTATOR_MODE` | `0` or `1` |
| `DRIVERNAME` | Optional reserved driver name |
| `TEAM` | Optional team name |
| `GUID` | Optional Steam64 GUID (single or `;`-separated list) |
| `BALLAST` | Weight penalty in kg (`0..1000`) |
| `RESTRICTOR` | Air restrictor percentage (`0..100`) |
| `FIXED_SETUP` | Optional setup file path relative to `setups/` |

---

## 4. Mod Library Discovery, Caching & Hot Refresh

### 4.1 Steam Auto-Detection
1. Read `HKCU\Software\Valve\Steam\SteamPath` (and fallback `HKLM\SOFTWARE\WOW6432Node\Valve\Steam\InstallPath`).
2. Parse `<SteamPath>\steamapps\libraryfolders.vdf` (custom lightweight Valve KeyValues parser) to enumerate all library paths across drives (e.g., `C:\...`, `Z:\SteamLibrary`).
3. Check for AppID `244210` (`appmanifest_244210.acf` or `<lib>\steamapps\common\assettocorsa`) and verify presence of `content/cars`, `content/tracks`, and `server/acServer.exe`.
4. User can always override via folder picker in the First-Run Wizard or Settings.

### 4.2 Tolerant AC JSON Sanitizer
Real AC content (including official Kunos cars like `abarth500/ui/ui_car.json`) contains non-standard JSON. Before passing any `ui_car.json`, `ui_track.json`, or `ui_skin.json` to `nlohmann::json`, the sanitizer:
1. Strips UTF-8 BOM (`EF BB BF`) and converts invalid UTF-8 sequences from Windows-1252.
2. Escapes raw unescaped control characters (`\r`, `\n`, `\t`, `0x00..0x1F`) occurring inside double-quoted JSON string literals.
3. Strips `//` and `/* */` comments outside string literals.
4. Strips trailing commas before `}` or `]`.
5. On total parse failure, falls back gracefully to folder ID as display name and records a non-fatal diagnostic in the Library Health report (never crashes or drops the mod).

### 4.3 SQLite Local Index & Hot Library Refresh
- Cache file: `%LocalAppData%\ac-srv-manager\cache\mod_library.sqlite3` (bundled SQLite3 amalgamation in `ac_srv_core`, WAL mode).
- Tables: `meta` (schema version, `game_root`, last scan timestamp), `cars`, `skins`, `tracks`, `track_layouts`, `weathers`, `scan_diagnostics`.
- **Incremental Refresh (default Refresh button)**:
  - Compares directory set and folder/file `mtime` (`ui_car.json`, `skins/`, `ui_track.json`, `data.acd`) against cached rows on a worker thread pool (`std::jthread` / thread pool).
  - Re-parses only added/modified items and removes deleted items.
  - Publishes an atomic immutable snapshot to the UI thread; active preset selections remain intact (missing mods are flagged inline, never wiped).
- **Full Rescan**: triggered from the Refresh split-button dropdown; bypasses mtime checks and rebuilds all rows.
- **Image Previews**: car previews (`skins/<skin>/preview.jpg`), badges (`ui/badge.png`), track previews (`preview.png`), and outlines (`outline.png`) are loaded asynchronously on demand for virtualized visible items only.

---

## 5. Runtime Staging, Multi-Instance Process Control & UDP Plugin Relay

### 5.1 Isolated Runtime Stage
When launching a **Server Preset** `<id>`:
- Directory: `%LocalAppData%\ac-srv-manager\presets\<id>\runtime\`
- Generated/synced contents:
  - `cfg/server_cfg.ini` (with `UDP_PLUGIN_LOCAL_PORT` & `UDP_PLUGIN_ADDRESS` rewritten to the **UDP Plugin Relay** loopback ports)
  - `cfg/entry_list.ini`
  - `cfg/csp_extra_options.ini` (when CSP extra options are enabled)
  - `welcome_message.txt` (if non-empty; `WELCOME_MESSAGE` path updated accordingly)
  - `blacklist.txt`
  - `content/cars/<car>/data.acd` (or `data/` folder if unpacked mod) for every unique car in `CARS` + **Entry List**
  - `content/tracks/<track>/...` (`models.ini`, `models_<layout>.ini`, `data/surfaces.ini`, `data/drs_zones.ini`, or `<layout>/data/...`)
  - `system/data/surfaces.ini` (copied from `<Game Root>\system\data\surfaces.ini` if present)
  - `results/` directory
- Process launch:
  - Executable: `<Game Root>\server\acServer.exe`
  - Arguments: `-c cfg/server_cfg.ini -e cfg/entry_list.ini`
  - Working Directory: `<preset>\runtime\`
  - Redirected `stdout` and `stderr` pipes into `ConsoleStream` (ring buffer of 20,000 lines + optional file log export).

### 5.2 Transparent UDP Plugin Relay & Live Telemetry
- For each running **Server Instance**, `ac-srv-manager` allocates two ephemeral loopback UDP ports on `127.0.0.1`:
  - `relayRecvPort` (written to staged `UDP_PLUGIN_ADDRESS=127.0.0.1:<relayRecvPort>`)
  - `relaySendTargetPort` (written to staged `UDP_PLUGIN_LOCAL_PORT=<relaySendTargetPort>`)
- **Inbound (`acServer.exe` → Relay)**:
  1. Immediately forwards the unmodified datagram to the user's configured **External UDP Plugin** (`preset.udpPluginAddress`) if configured.
  2. Decodes standard Kunos UDP binary packets (`ACSP_VERSION`, `ACSP_NEW_SESSION`, `ACSP_SESSION_INFO`, `ACSP_NEW_CONNECTION`, `ACSP_CONNECTION_CLOSED`, `ACSP_CAR_INFO`, `ACSP_CAR_UPDATE`, `ACSP_LAP_COMPLETED`, `ACSP_CHAT`, `ACSP_CLIENT_EVENT`, `ACSP_END_SESSION`) to update live state: connected drivers, cars, lap times, session timer, and chat feed.
- **Outbound (External Plugin & Built-in Admin UI → `acServer.exe`)**:
  - If an **External UDP Plugin** is configured, the relay binds the user's `preset.udpPluginLocalPort` on `127.0.0.1` and forwards every outbound command packet from the external plugin straight to `acServer.exe`'s `relaySendTargetPort`.
  - Built-in admin commands (`ACSP_BROADCAST_CHAT`, `ACSP_SEND_CHAT`, `ACSP_KICK_USER`, `ACSP_NEXT_SESSION`, `ACSP_RESTART_SESSION`, `ACSP_REALTIMEPOS_INTERVAL`, `ACSP_GET_CAR_INFO`, `ACSP_GET_SESSION_INFO`) are injected onto the same `acServer.exe` socket.
  - Ban command combines `ACSP_KICK_USER` + appending the driver's Steam64 GUID to the preset's **Blacklist** (and staged `blacklist.txt`).
- **HTTP `INFO` Polling**:
  - Periodically polls `http://127.0.0.1:<HTTP_PORT>/INFO` (every 3s) for authoritative lobby metadata (`clients`, `maxclients`, `session`, `timeleft`, `track`, `cars`) as a secondary signal and health check.

---

## 6. WinUI 3 Fluent Design UX Specification

### 6.1 Visual System & Shell
- **Theme**: Full Light / Dark / System-Synced theme support via `ElementTheme::Default`.
- **Backdrop**: `MicaBackdrop` (Mica Alt on shell) on Windows 11, automatic fallback to `DesktopAcrylicBackdrop` / solid theme surface on Windows 10 (19041+).
- **Custom Title Bar**: Extended title bar (`ExtendsContentIntoTitleBar = true`) with app icon, title, active **Server Preset** switcher `ComboBox`, modified draft badge (`Unsaved changes` + `Save` / `Revert`), quick `Start / Stop` button with running indicator dot, and the persistent **`Refresh Mods`** SplitButton (`Refresh` + `Full Rescan`).
- **System Tray**: Win32 `Shell_NotifyIconW` icon when minimized to tray or while servers are running; context menu shows running server count, `Open Window`, `Stop All Servers`, `Exit`. Closing the window while servers are active prompts: *Minimize to Tray*, *Stop Servers & Exit*, or *Cancel* (with a "Remember my choice" setting).

### 6.2 First-Run Setup Wizard
Shown automatically when no valid **Game Root** is configured:
1. Displays all auto-detected Steam Assetto Corsa installations (including secondary libraries like `Z:\SteamLibrary`) with car/track counts and `acServer.exe` verification badge.
2. Allows browsing to any custom folder.
3. Triggers initial **Mod Library** scan with live progress bar and lands on the Dashboard.

### 6.3 NavigationView Pages (10 Sections)
1. **Dashboard / Servers**: Grid/list of all **Server Presets** with status pill (`Stopped` / `Running` / `Error`), quick Start/Stop/Duplicate/Export/Delete, import buttons (`Import INI`, `Import Content Manager`), running server overview, and 1-click Join Link panel.
2. **General & Network**: Server name, passwords, lobby registration, ports (`UDP`/`TCP`/`HTTP`), tick rate (`CLIENT_SEND_INTERVAL_HZ`), buffer sizes, `SLEEP_TIME`, `MAX_CLIENTS`, auth plugin URL, UDP plugin configuration (with relay status indicator), `welcome_message.txt` editor, and `blacklist.txt` editor (with Steam64 GUID validation & helper).
3. **Track & Cars**: Searchable/filterable **Track** & **Track Layout** selector (preview image, outline, length, pitboxes), searchable multi-select **Car** picker (brand/class/tag filters, badge & preview, `data.acd` badge), and `LEGAL_TYRES` picker derived from selected cars' tyre compounds.
4. **Entry List**: Rich visual list of **Entry Slots** with car thumbnail, skin preview/dropdown, driver name, team, Steam64 GUID, ballast/restrictor sliders, spectator toggle, fixed setup selector, drag/reorder, duplicate/remove, plus the **Auto-Generator Dialog** (fill N slots up to track pitboxes, distribute selected cars evenly, auto-rotate skins, or import drivers from CSV/GUID list).
5. **Sessions**: Pickup vs Booking mode toggle, Loop mode, Locked Entry List, Result/Race Over times, Start Rule, Pit Window, Reversed Grid, and toggleable cards for `[BOOK]`, `[PRACTICE]`, `[QUALIFY]`, `[RACE]` (laps vs timed + extra lap).
6. **Weather & Grip**: Dynamic Track grip curve settings (`SESSION_START`, `RANDOMNESS`, `SESSION_TRANSFER`, `LAP_GAIN`), Sun Angle slider with live formatted clock time (`08:00`–`18:00`), `TIME_OF_DAY_MULT`, and multi-slot `[WEATHER_n]` editor supporting both vanilla AC weather profiles and CSP/Sol/Pure weather controllers + wind controls.
7. **Realism & Rules**: Assists (`ABS`, `TC`, Stability, Auto-clutch, Tyre Blankets, Virtual Mirror), Multipliers (Fuel, Damage, Tyre Wear), Cut rules (`ALLOWED_TYRES_OUT`, `RACE_GAS_PENALTY_DISABLED`, `MAX_CONTACTS_PER_KM`), and Voting/Moderation (`KICK_QUORUM`, `VOTING_QUORUM`, `VOTE_DURATION`, `BLACKLIST_MODE`).
8. **CSP & Mod Links**: Minimum CSP version selector, Extended Physics toggle, structured CSP extra rules (rain/wetness, pit speeding, wrong-way, jump start, chat/visuals), raw `csp_extra_options.ini` editor, and **Mod Download Links** table for all cars and track in the preset (with URL validation & CM export preview).
9. **Live Console & Monitor**: Split view for the active (or selected running) **Server Instance** — live **Console Stream** (search, severity filters, auto-scroll toggle, copy/save log) alongside Live Telemetry (connected drivers table with ping/car/best lap, Kick/Ban buttons, live chat send/broadcast, `Next Session` / `Restart Session` controls, and UDP Relay packet status).
10. **Raw INI & Diff**: Read-only or editable tabbed view of rendered `server_cfg.ini`, `entry_list.ini`, and `csp_extra_options.ini`, plus side-by-side / unified **Diff** comparing the current **Draft State** against the last **Committed Snapshot** and live **Preflight Check** diagnostics drawer.
- **Footer item — Settings**: **Game Root** path & re-detect, **Mod Library** health & cache reset, Auto-save interval, Close-to-tray preference, Theme (`System` / `Light` / `Dark`), About & open-source licenses.

---

## 7. Build System, Dependencies & Repository Layout

### 7.1 Build & Dependencies
- **Solution**: MSBuild Visual Studio Solution (`ac-srv-manager.sln`) with three `.vcxproj` projects targeting **C++20 / `x64`**:
  - `src/core/ac_srv_core.vcxproj` — Pure C++20 static library (no WinUI/WinRT dependency).
  - `tests/core_tests/ac_srv_core_tests.vcxproj` — Headless unit test executable (Catch2).
  - `src/app/ac_srv_app.vcxproj` — WinUI 3 C++/WinRT unpackaged self-contained executable (`WindowsPackageType=None`, `WindowsAppSDKSelfContained=true`).
- **Toolset Compatibility**: Defaults to `v143` / `v145` / `v180` via a shared `Directory.Build.props` that detects the installed MSVC toolset automatically (or accepts `/p:PlatformToolset=...` in CI), so it compiles seamlessly on both Visual Studio 2022 (`windows-latest` CI) and Visual Studio Build Tools 2026 (local machine).
- **Third-Party Libraries** (zero global `vcpkg` required):
  - `Microsoft.WindowsAppSDK` & `Microsoft.Windows.CppWinRT` — NuGet `PackageReference` (restored automatically by `msbuild /t:Restore`).
  - `nlohmann/json` (MIT), `sqlite3` amalgamation (Public Domain), `Catch2` (BSL-1.0) — vendored single-file/minimal headers under `third_party/` with license attribution.
- **Packaging**: Portable `.zip` script + Inno Setup script (`packaging/installer.iss`) for GitHub Releases.

### 7.2 Repository Structure
```text
ac-srv-manager/
├── .github/
│   ├── ISSUE_TEMPLATE/ (bug_report.yml, feature_request.yml, config.yml)
│   ├── PULL_REQUEST_TEMPLATE.md
│   └── workflows/ (ci.yml, release.yml)
├── docs/
│   ├── SPEC.md
│   └── adr/ (0001..0005)
├── packaging/
│   └── installer.iss
├── src/
│   ├── core/
│   │   ├── include/acsrv/   (public deep-module interfaces & domain types)
│   │   └── src/             (implementations)
│   └── app/
│       ├── Assets/
│       ├── Strings/en-US/Resources.resw
│       ├── ViewModels/
│       ├── Views/
│       └── App.xaml / MainWindow.xaml
├── tests/
│   └── core_tests/
├── third_party/
├── Directory.Build.props
├── GLOSSARY.md
├── README.md
├── LICENSE
├── CONTRIBUTING.md
├── SECURITY.md
├── .gitignore
└── ac-srv-manager.sln
```

---

## 8. Phased Implementation Roadmap

1. **Phase 1 — Open-Source Repo Bootstrap & Build Skeleton**: Initialize Git (`main` → GitHub remote), create OSS files (`README.md`, `LICENSE`, `SECURITY.md`, `CONTRIBUTING.md`, `.gitignore`, templates, CI workflow), `Directory.Build.props`, solution skeleton, and verify green local build + empty Catch2 test run.
2. **Phase 2 — Core Domain, Config Codec & Preset Store (`ac_srv_core`)**: Implement domain types, lossless INI/CSP/Entry List parser & serializer, diff engine, hybrid **Committed Snapshot** + **Draft State** store, INI/Content Manager importers, and comprehensive unit tests.
3. **Phase 3 — Mod Library, Steam Detector, Preflight & Export (`ac_srv_core`)**: Implement Steam `libraryfolders.vdf` detector, tolerant AC JSON sanitizer, multi-thread scanner + SQLite cache + incremental/full **Library Refresh**, **Preflight Check**, **Entry List** auto-generator, and **Runtime Stage** / **Server Package** exporter (Windows & Linux), with unit tests against realistic fixtures.
4. **Phase 4 — Runtime Supervisor, HTTP `INFO` & UDP Plugin Relay (`ac_srv_core`)**: Implement multi-instance `acServer.exe` process launcher, async **Console Stream**, HTTP `INFO` client, binary Kunos UDP codec, and transparent **UDP Plugin Relay** with automated loopback relay tests.
5. **Phase 5 — WinUI 3 Fluent App Shell, Setup Wizard & All 10 Pages (`ac_srv_app`)**: Build Mica/Acrylic shell, custom title bar, System Tray, First-Run Wizard, hot **Refresh Mods** flow, all 10 editor/monitor pages, `.resw` strings, and end-to-end verification against the local Assetto Corsa installation.
6. **Phase 6 — Polish, Packaging & GitHub Release Readiness**: Verify clean local Release build (`x64` self-contained), portable ZIP + Inno Setup script, documentation review, and push to `https://github.com/itsmrma/ac-srv-manager.git`.
