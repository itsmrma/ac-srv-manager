# Assetto Corsa Server Management

The domain of configuring, validating, staging, running, monitoring, and exporting dedicated Assetto Corsa multiplayer servers powered by `acServer.exe` using a local game installation's content library.

## Language

### Game Installation & Mod Library

**Game Root**:
The local Assetto Corsa installation directory containing `content/`, `system/`, and `server/acServer.exe`.
_Avoid_: AC folder, install path, game dir

**Mod Library**:
The indexed catalog of locally installed **Car** items, **Track** items, **Track Layout** variants, **Skin** liveries, and **Weather Profile** definitions discovered under the **Game Root**.
_Avoid_: Asset cache, content DB, mod list

**Car**:
A playable vehicle identified by its folder ID under `content/cars/`, exposing metadata, available **Skin** entries, tyre compounds, and checksum data.
_Avoid_: Vehicle, model, car mod

**Skin**:
A livery variant belonging to a single **Car**, identified by its folder ID under `content/cars/<car_id>/skins/`.
_Avoid_: Livery, paint, texture

**Track**:
A circuit identified by its folder ID under `content/tracks/`, containing one default or multiple named **Track Layout** variants.
_Avoid_: Map, circuit, course

**Track Layout**:
A specific drivable configuration of a **Track** (empty config ID for single-layout tracks, or a named subfolder ID), carrying its own pitbox count, length, preview, and surface checksum files.
_Avoid_: Variant, config, sub-track

**Weather Profile**:
A weather preset identified by its folder ID under `content/weather/` or by a CSP/Sol/Pure weather controller descriptor.
_Avoid_: Weather slot, climate

**Library Refresh**:
An explicit user-triggered re-scan of the **Game Root** that updates the **Mod Library** in place without restarting the application.
_Avoid_: Reload, sync, re-index

### Server Configuration & Presets

**Server Preset**:
An isolated, named server configuration managed by the application, owning its `server_cfg.ini` settings, **Entry List**, **Session Schedule**, **Weather Slot** list, **CSP Extension** settings, **Welcome Message**, **Blacklist**, and **Mod Download Link** entries.
_Avoid_: Profile, server config, workspace

**Committed Snapshot**:
The last explicitly saved state of a **Server Preset** that can be restored via rollback or used as the diff baseline.
_Avoid_: Checkpoint, saved version, backup

**Draft State**:
The continuously auto-saved working copy of a **Server Preset** containing edits made since the last **Committed Snapshot**.
_Avoid_: Working copy, dirty state, unsaved buffer

**Entry List**:
The ordered list of **Entry Slot** records defining which **Car** and **Skin** combinations, optional driver reservations, and handicap settings are available on the server.
_Avoid_: Car list, grid, roster

**Entry Slot**:
A single car slot (`[CAR_n]`) in an **Entry List**, specifying a **Car**, a **Skin**, optional driver identity (name, team, Steam64 GUID), spectator flag, ballast, restrictor, and fixed setup.
_Avoid_: Car entry, grid slot, seat

**Session Schedule**:
The configured sequence of `acServer.exe` sessions (Booking, Practice, Qualifying, Race) and loop/pickup rules for a **Server Preset**.
_Avoid_: Event flow, race weekend

**Weather Slot**:
One numbered `[WEATHER_n]` stage inside a **Server Preset**, pairing a **Weather Profile** with ambient/road temperatures, variations, wind, and optional CSP/Sol/Pure dynamic time/weather fields.
_Avoid_: Weather entry, forecast

**CSP Extension**:
Server configuration features supported by Custom Shaders Patch and Content Manager on top of `acServer.exe`, including minimum CSP version encoding in `TRACK`, `csp_extra_options.ini`, extended physics, Sol/Pure weather controllers, and **Mod Download Link** metadata.
_Avoid_: CM hack, patch config, extra cfg

**Mod Download Link**:
A URL mapping associated with a **Car** or **Track** in a **Server Preset** so Content Manager clients can fetch missing mods before joining.
_Avoid_: Content link, missing mod URL

**Welcome Message**:
Plain text displayed to drivers when connecting to a **Server Instance**, stored per **Server Preset**.
_Avoid_: MOTD, greeting

**Blacklist**:
The list of banned Steam64 GUIDs enforced by a **Server Instance**, stored per **Server Preset**.
_Avoid_: Ban list, blocklist

### Validation, Staging, Runtime & Export

**Preflight Check**:
A validation pass run on a **Server Preset** before launch or export that reports blocking errors and warnings (port conflicts, pitbox overflow, missing mods, missing checksum files, malformed fields).
_Avoid_: Linter, sanity check, health check

**Runtime Stage**:
A dedicated, isolated working directory generated for a **Server Preset** containing rendered INI files, `blacklist.txt`, `welcome_message.txt`, and only the minimal checksum files extracted from the **Game Root** so `acServer.exe` runs without mutating the game installation.
_Avoid_: Temp dir, sandbox, workdir

**Server Instance**:
A live `acServer.exe` OS process executing against a **Runtime Stage**, producing a **Console Stream** and live telemetry.
_Avoid_: Running server, process, daemon

**Console Stream**:
The live, filterable sequence of `stdout`/`stderr` log lines emitted by a **Server Instance**.
_Avoid_: Terminal output, server log

**UDP Plugin Relay**:
A transparent local UDP proxy operated by the application that sits between a **Server Instance** and an optional **External UDP Plugin**, allowing built-in live monitoring/admin commands and third-party plugins to run simultaneously.
_Avoid_: UDP forwarder, proxy server, bridge

**External UDP Plugin**:
A third-party tool (such as sTracker, RealPenalty, or Kissmyrank) configured via `UDP_PLUGIN_LOCAL_PORT` and `UDP_PLUGIN_ADDRESS` on a **Server Preset**.
_Avoid_: Third-party plugin, remote plugin

**Server Package**:
A self-contained exported archive or folder built from a **Server Preset** and its extracted checksum files, ready to deploy on a remote Windows or Linux host.
_Avoid_: Bundle, deployment zip, export folder
