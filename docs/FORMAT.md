# NX-spaces game pack format (v1)

A game pack is a ZIP file with the extension `.nxgame`. It contains these files at the ZIP root (no subfolders):

| File | Required | Limit | Purpose |
| --- | --- | --- | --- |
| `activity.png` | yes | 4 MB | Square PNG activity icon, up to 2048x2048 |
| `map.nxmap` | yes | 2 MB | UTF-8 text map (boxes and triggers) |
| `main.lua` | yes | 2 MB | UTF-8 Lua script for events and game logic |
| `pack.ini` | no | 8 KB | Optional title, author, version, and description |

The Rust packer writes uncompressed (stored) ZIP entries. The Switch client can also read deflate-compressed entries.

Use the tools:

```sh
nxspaces validate <folder|pack.nxgame>
nxspaces pack <folder> <out.nxgame>
nxspaces new <folder>
nxspaces info <pack.nxgame>
```

## Content Hub library

On startup the hub scans the installed content:

1. `romfs:/games/base_sandbox.nxgame` (bundled, always listed first)
2. Every `*.nxgame` file in `sdmc:/switch/NX-spaces/games/`, sorted by file name

The hub shows up to 64 installed packs. Each pack is checked on load. If the ZIP, PNG icon, map, or metadata is invalid, the pack is skipped, the hub shows a skipped-pack count, and the reason goes to `sdmc:/switch/NX-spaces/log.txt` and stdout.

Online games from the community repository appear in the same list when they are not installed. Online entries whose ID matches an installed pack file name are hidden, so a game moves from Online to installed after download.

## `pack.ini` (optional)

Simple `key = value` text. Empty lines and lines starting with `#` are ignored. Keys are case-insensitive. Values must use printable ASCII characters (32 to 126). Unknown keys are an error in `nxspaces validate`.

| Key | Max characters | Purpose |
| --- | --- | --- |
| `title` | 48 | Card title. Default: file name with words split on `_`, `-`, and `.` |
| `author` | 40 | Creator name shown on the card |
| `version` | 20 | Pack version, for example `0.1.0` |
| `description` | 320 | Short text for the card and hub footer |

Empty values are treated as not set. Text is shown as written on the hub; keep it short so it fits the cards.

```ini
# NX-spaces pack metadata (optional)
title = Base Sandbox
author = NX-spaces team
version = 0.1.0
description = Explore the plaza, collect 12 gold cubes, and reach the tower beacon.
```

## `map.nxmap` format

One command per line. Empty lines and lines starting with `#` are ignored. Inline comments are not supported. Tokens are separated by spaces. All numbers are finite decimals.

### `sky <r> <g> <b>`

Sets the clear color, each value from 0 to 1. Optional; default is `0.36 0.62 0.90`.

### `spawn <x> <y> <z> [yaw]`

Required. `x y z` is the player's **feet** position. `yaw` is in radians; `0` faces toward `-Z`. The camera starts behind the player.

### `box <name> <x> <y> <z> <sizeX> <sizeY> <sizeZ> <r> <g> <b> [flags...]`

Adds a visible box. `x y z` is the **center**, and sizes are **full extents** (not half sizes). Sizes must be greater than zero. Colors are 0 to 1. Names must be unique, at most 31 characters.

Flags:

| Flag | Meaning |
| --- | --- |
| `solid` | Solid for collision. This is the default. |
| `ghost` | No collision. Useful for collectibles and decorations. |
| `spin` | Renderer spins the box around its Y axis. Visual only. |
| `bob` | Renderer bobs the box up and down. Visual only. |
| `hidden` | Starts invisible. Lua can call `world.set_visible(name, true)`. |
| `tiles` | Draws a checker/grid pattern. Used for the floor. |
| `glow` | Adds a self-lit brightness boost. |
| `use` | Can be targeted by the A interact button (nearest visible `use` box within 3 m). |

All boxes can be moved, recolored, hidden, and made solid/non-solid from Lua. Collision uses the current position, visibility, and solid state.

### `trigger <name> <x> <y> <z> <sizeX> <sizeY> <sizeZ>`

Adds an invisible, non-solid zone. It uses center position and full extents like a box. When the player's collision box enters or leaves the zone, Lua gets `on_enter_zone(name)` or `on_leave_zone(name)`.

Limits: at most 256 boxes + triggers, unique names of at most 31 characters.

### Example

```text
sky 0.38 0.66 0.93
spawn 0 0.05 11 0

box ground 0 -0.5 0 48 1 48 0.24 0.44 0.34 tiles
box tower_top 0 3.15 -13.5 5 0.9 3 0.62 0.60 0.56 solid
box coin_01 -8 1.2 8 0.48 0.48 0.48 1.00 0.78 0.18 ghost spin bob glow
box lamp_switch 3 3.2 8 1.0 0.6 1.0 1.00 0.82 0.30 solid use glow

trigger goal 0 4.5 -13.5 4 2 2.4
```

## Player and physics constants

- Player box: half extents `0.38 x 0.90 x 0.38` (1.8 units tall).
- Walk speed 5.6, sprint speed 8.2, gravity 19.6, jump speed 8.4 (about 1.8 units of jump height).
- Simulation runs at a fixed 120 steps per second on its own thread.
- Falling below `y = -20` respawns the player at the spawn point.
- A box top up to about 1.8 units above the player's feet can be reached with one jump. Low steps do not auto-climb; use jumps or stacked platforms.

## `main.lua` sandbox

The script runs on the simulation thread. Top-level code runs once at load. A syntax or runtime error is logged; the game continues without the failed callback.

Open libraries: `base`, `table`, `string`, `math`, `utf8`, `coroutine`.

Blocked: `io`, `os`, `package`, `debug`, `dofile`, `loadfile`, `load`, `require`. Scripts cannot read files, start processes, or load native code.

Limits:

- Lua memory: 24 MB per state.
- Instruction limit: 200,000 VM instructions per callback call. Exceeding it raises a Lua error and stops that callback.

### Callbacks

```lua
function on_start() end                  -- once, before the first simulation step
function on_update(dt) end               -- every simulation step (dt = 1/120 s)
function on_interact(name) end           -- A pressed near a "use" box
function on_enter_zone(name) end         -- player entered a trigger
function on_leave_zone(name) end         -- player left a trigger
```

All callbacks are optional.

### `game`

- `game.log(...)` - write a line to the NX-spaces log. Arguments are converted to strings and joined with spaces.
- `print(...)` - same as `game.log`.

### `player`

- `player.get_position()` -> `x, y, z` (feet position).
- `player.set_position(x, y, z)` - move feet to this point; keep current velocity.
- `player.teleport(x, y, z)` - move feet to this point and stop movement.
- `player.get_velocity()` -> `vx, vy, vz`.
- `player.set_velocity(vx, vy, vz)`.
- `player.on_ground()` -> boolean.

### `world`

- `world.exists(name)` -> boolean.
- `world.get_position(name)` -> `x, y, z` (box center).
- `world.set_position(name, x, y, z)` -> boolean.
- `world.set_color(name, r, g, b)` -> boolean. Values are clamped to 0..1.
- `world.set_visible(name, visible)` -> boolean. Hidden solid boxes do not collide.
- `world.is_visible(name)` -> boolean.
- `world.set_solid(name, solid)` -> boolean.
- `world.set_spin(name, spin)` -> boolean.
- `world.distance(name)` -> 3D distance from the player's box center to the box center.
- `world.get_time()` -> simulation time in seconds.

`world.get_position` and `world.distance` raise a Lua error for an unknown name. The `world.set_*` calls and `world.is_visible` return `false` for an unknown name, and `world.exists` returns `false`.

### Example

```lua
local score = 0

function on_start()
    game.log("hello from my game")
end

function on_update(dt)
    if world.is_visible("coin_01") and world.distance("coin_01") < 1.35 then
        world.set_visible("coin_01", false)
        score = score + 1
        game.log("score: " .. score)
    end
end

function on_interact(name)
    if name == "lamp_switch" then
        world.set_color("lamp_switch", 0.2, 0.4, 1.0)
    end
end
```

See `games/base_sandbox/main.lua` for a complete example with collectibles, a lamp toggle, a goal trigger, and a beacon.

## Online catalog (`index.json`)

The client reads the catalog from:

```text
https://raw.githubusercontent.com/Bizzerowasnotavailable/NX-spaces-content/main/index.json
```

The content repository is <https://github.com/Bizzerowasnotavailable/NX-spaces-content>. Its `index.json` has this shape:

```json
{
  "version": 1,
  "games": [
    {
      "id": "sky_steps",
      "title": "Sky Steps",
      "author": "NX-spaces community",
      "version": "0.1.0",
      "description": "Climb the floating steps and collect five stars to light the sky beacon.",
      "file": "packs/sky_steps.nxgame",
      "size": 7534,
      "sha256": "...",
      "icon": "games/sky_steps/activity.png"
    }
  ]
}
```

- `id`: pack ID. Used as the saved file name, `<id>.nxgame`. Use lowercase letters, digits, `_` or `-`, at most 48 characters.
- `title`, `author`, `version`, `description`: text shown on the hub card and footer. The client shows printable ASCII only.
- `file`: relative path in the content repository. It must start with `packs/`, end with `.nxgame`, and use only letters, digits, `_`, `-`, `.`, and `/`.
- `size`, `sha256`, `icon`: extra fields for tools and future use. The current client ignores them.
- Unknown fields are ignored, so the index can grow later.

Pack files are downloaded from `https://raw.githubusercontent.com/Bizzerowasnotavailable/NX-spaces-content/main/<file>` and saved to `sdmc:/switch/NX-spaces/games/<id>.nxgame`. Downloads are limited to 32 MB and 128 online entries. On startup and when the user presses **X**, the client downloads the index on a worker thread. The current client does not verify HTTPS certificates. Browsing the catalog requires a network connection; installed games always work offline.
