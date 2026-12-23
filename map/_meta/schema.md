# System Map Schema

Closed set of card types inside `map/`:

1. `type: object` (`map/objects/<cluster>/<slug>.md`): C structs, vtables, caches, or durable file schemas (`hardware.json`, replay log). Required sections follow `_templates/object.md`.
2. `type: process` (`map/processes/<slug>.md`): Multi-step runtime or build movements (`hyq_run`, AOT PTM lowering, daily calibration ingestion). Required sections follow `_templates/process.md`.

Statuses: `stub` -> `verified` (requires `path:line` citations) -> `stale`.
