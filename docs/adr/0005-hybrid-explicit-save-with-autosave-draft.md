# Combine explicit Committed Snapshots with debounced Draft State auto-save

Editing a **Server Preset** uses a hybrid persistence model: user changes are automatically persisted to a debounced **Draft State** so crashes or accidental exits never lose work, while explicit Save (`Ctrl+S`) promotes the draft into a **Committed Snapshot** that acts as the rollback point and diff baseline.

## Considered Options

- **Explicit save only**: rejected because losing a complex 30-slot **Entry List** or CSP setup after a crash is a major usability hazard.
- **Pure auto-save only**: rejected because server admins frequently experiment with rules, weather, or entry lists and expect an obvious way to review diffs against their last known-good configuration and revert cleanly.

## Consequences

- The UI always shows a clear modified indicator when the **Draft State** diverges from the **Committed Snapshot**, with one-click **Save** (commit snapshot) and **Revert** (discard draft) actions.
- Launching a **Server Instance** stages the active **Draft State** (or warns/prompts if preferred, clearly indicating uncommitted edits) while preserving the **Committed Snapshot** for rollback.
