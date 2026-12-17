# Use a transparent UDP Plugin Relay for live monitoring

`acServer.exe` exposes only a single `UDP_PLUGIN_LOCAL_PORT` / `UDP_PLUGIN_ADDRESS` endpoint, which normally prevents a server manager's live monitor from coexisting with an **External UDP Plugin** (such as sTracker, RealPenalty, or Kissmyrank). When launching a **Server Instance**, `ac-srv-manager` binds local relay sockets, rewrites the staged `server_cfg.ini` plugin ports to point at the **UDP Plugin Relay**, inspects packets for live telemetry and admin commands, and transparently forwards traffic to and from the configured **External UDP Plugin**.

## Considered Options

- **Exclusive mode (disable UDP monitoring when an external plugin is set)**: rejected because users running league tools would lose live driver lists, chat, and kick/ban controls inside the manager.
- **HTTP `INFO` polling only**: rejected because the HTTP endpoint does not provide real-time lap/chat/collision events or admin actions (kick, ban, broadcast chat, next/restart session).

## Consequences

- The **Server Preset** retains the user's original `UDP_PLUGIN_LOCAL_PORT` and `UDP_PLUGIN_ADDRESS` values untouched; only the rendered `server_cfg.ini` inside the **Runtime Stage** uses the ephemeral relay ports.
- If the relay encounters an unparseable or future packet ID, it still forwards the raw datagram unmodified so third-party plugins never break.
