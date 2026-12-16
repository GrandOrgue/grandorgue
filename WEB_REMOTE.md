# GrandOrgue Web Remote

GrandOrgue can serve a small HTTP API and web pages for controlling the loaded
organ from a phone, tablet, or another computer on the same network.

## Enabling

The remote server is disabled by default. Enable it in **Settings → Options →
Remote**, set the port (default `8080`), and confirm the dialog. The setting is
saved in the `Remote` section of the GrandOrgue configuration
(`Remote.Enabled` and `Remote.Port`). Then open:

```
http://<host>:8080/
```

The server starts when the sound/MIDI system is opened and stops when it is
closed or when the option is disabled.

## Web pages

- `/` — home page: shows the loaded organ and links to the organ panels.
- `/ui` and `/ui/panels` — same panel list as the home page.
- `/ui/panels/<panel name>` — a page generated from the panel layout. It shows
  its buttons and updates their state from the API once per second. Other
  control types are not shown yet.

Panel names are the names shown in the GrandOrgue **Panel** menu, URL-encoded
(for example `/ui/panels/Combination%20Setter`).

## REST API

### Object paths

Every MIDI object has a `Path` shown in **Audio/MIDI → MIDI Objects** (for
example `Setter/Set` or `Sequencer/L1`). Buttons are exposed under:

```
/api/<Path>
```

The path is URL-encoded. Only buttons are exposed in this version: normal
buttons, push buttons, stops, switches, pistons, and other objects derived
from `GOButtonControl`. Other MIDI object types will be added later.

### `GET /api/<Path>`

Returns the current state of a button:

```json
{
  "path": "Setter/Set",
  "name": "Set",
  "type": "Button",
  "isPushbutton": false,
  "isEngaged": false,
  "isReadOnly": false
}
```

| Field | Meaning |
|---|---|
| `path` | MIDI object path, matching the MIDI Objects dialog |
| `name` | Control name |
| `type` | MIDI object type code (`Button`, `Piston`, `Stop`, `Switch`, ...) |
| `isPushbutton` | `true` for momentary push buttons |
| `isEngaged` | Current engaged state |
| `isReadOnly` | `true` if the control cannot be changed through the API |

### `PUT /api/<Path>`

Changes the state of a button. The request body must be a JSON object with a
boolean `isEngaged`:

```http
PUT /api/Setter/Set HTTP/1.1
Content-Type: application/json

{"isEngaged": true}
```

- For a normal button, stop, or switch, `isEngaged` sets the button state.
- For a push button, `{"isEngaged": true}` triggers the button. `false` is a
  no-op.
- A read-only button returns `403 READ_ONLY`.

On success the response is `200 OK` with the same JSON shape as `GET`,
reflecting the state after the action.

Read-only and active button changes are applied on the GrandOrgue main thread.
The request completes after the action has run.

### Errors

All errors return a JSON body:

```json
{
  "error": {
    "code": "BAD_REQUEST",
    "message": "Expected a JSON object with boolean isEngaged"
  }
}
```

| Status | Code | When |
|---|---|---|
| `400` | `BAD_REQUEST` | Malformed JSON or missing/non-boolean `isEngaged` |
| `403` | `READ_ONLY` | Button is read-only |
| `404` | `NOT_FOUND` | Unknown path, panel, or route |
| `405` | `METHOD_NOT_ALLOWED` | Unsupported method for the route |
| `500` | `INTERNAL` | Unexpected server error |
| `503` | `STOPPING` | Server is shutting down |

The request body limit is 1 KiB.

### Examples

```bash
# Read the Set button
curl http://localhost:8080/api/Setter/Set

# Toggle the Set button on
curl -X PUT -H 'Content-Type: application/json' \
  -d '{"isEngaged": true}' http://localhost:8080/api/Setter/Set

# Press a sequencer digit
curl -X PUT -H 'Content-Type: application/json' \
  -d '{"isEngaged": true}' http://localhost:8080/api/Sequencer/L1
```

## Authentication and security

This version has no authentication; anyone who can reach the port can use the
API and the web pages. It binds to all interfaces. Enable it only on networks
you trust. User accounts, tokens, and read-only access control are planned for
a future version.
