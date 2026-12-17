# NX-spaces content formats (v1)

NX-spaces has four content types:

- **Activities** (`.nxgame`): ready-made game packs with a map, a Lua script, and an icon.
- **Maps** (`.nxmap`): standalone sandbox maps with no Lua script. Add-ons and the spawn menu are enabled in maps.
- **Add-ons** (`.nxaddon`): small box models that can be spawned in maps only. Add-ons are always off in activities.
- **Player skins** (`.nxskin`): small box models worn by the player in first person in all modes. Skins are cosmetic only.

## Game pack format (`.nxgame`)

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
nxspaces pack-addon <addon-dir> <out.nxaddon>
nxspaces validate-addon <addon-dir|file.nxaddon>
nxspaces pack-skin <skin-dir> <out.nxskin>
nxspaces validate-skin <skin-dir|file.nxskin>
nxspaces new-skin <skin-dir>
nxspaces validate-map <file.nxmap>
```

## Content Hub library

On startup the hub scans the installed content. The hub has four tabs: **Activities**, **Maps**, **Add-ons**, and **You**.

1. Activities:
   - `romfs:/games/base_sandbox.nxgame` (bundled, always listed first)
   - Every `*.nxgame` file in `sdmc:/switch/NX-spaces/games/`, sorted by file name
2. Maps:
   - `romfs:/maps/*.nxmap` (bundled `construct.nxmap`, a 72x72 yard with 78 boxes)
   - Every `*.nxmap` file in `sdmc:/switch/NX-spaces/maps/`, sorted by file name
3. Add-ons:
   - `romfs:/addons/*.nxaddon` (bundled Traffic Cone, Crate, Oil Barrel, Work Lamp)
   - Every `*.nxaddon` file in `sdmc:/switch/NX-spaces/addons/`, sorted by file name
4. Player skins:
   - `romfs:/skins/*.nxskin` (bundled Explorer and Scout)
   - Every `*.nxskin` file in `sdmc:/switch/NX-spaces/skins/`, sorted by file name
5. **You**: downloaded / SD card content (SD activities, SD maps, and SD add-ons) plus all player skins (built-in and SD). Highlight a skin card and press **A** to equip it. The equipped skin is marked with an **Equipped** badge and saved to `sdmc:/switch/NX-spaces/skin.txt`.

Limits: up to 64 activities, 32 maps, 32 add-ons, and 32 skins.

The **Activities** tab shows ready-made activities (installed plus online). Add-ons are off in activities and the spawn menu is disabled. Pressing **Y** in an activity shows "Add-ons are off in Activities". The **Maps** tab shows installed plus online maps and launches maps in sandbox mode (no Lua script, add-ons and spawn menu enabled). The **Add-ons** tab shows installed plus online add-ons; installed add-ons are used in maps only. Player skins are chosen on the **You** tab and apply to activities and maps alike. The footer states the add-on rule for the current tab.

Search filters the current tab only. Each entry is checked on load. If a ZIP, PNG icon, map, add-on, skin, or metadata is invalid, the entry is skipped, the hub shows a skipped count on that tab, and the reason goes to `sdmc:/switch/NX-spaces/log.txt` and stdout.

Online games, maps, and add-ons from the community repository appear in their tabs when they are not installed. Online entries whose ID matches an installed file name are hidden, so an item moves from Online to installed after download and also appears in the **You** tab.

### Map metadata

Standalone `.nxmap` files have no metadata file yet. Built-in map metadata is set in `client/source/catalog.cpp` (the Construct map is titled "Construct" by "NX-spaces team"). SD card maps use the pretty file name as the title, for example `my_yard.nxmap` becomes "My Yard", and show "Sandbox map from the SD card." as the description.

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

The same text map format is used inside `.nxgame` packs (`map.nxmap`) and for standalone maps (`*.nxmap` in `romfs:/maps/` or `sdmc:/switch/NX-spaces/maps/`).

A standalone map launches in **sandbox mode**: it has no Lua script, add-ons and the spawn menu are enabled, and only the physics and box flags work. Standalone map files are limited to 2 MB and validated with `nxspaces validate-map <file.nxmap>`.

One command per line. Empty lines and lines starting with `#` are ignored. Inline comments are not supported. Tokens are separated by spaces. All numbers are finite decimals.

### `sky <r> <g> <b>`

Sets the clear color, each value from 0 to 1. Optional; default is `0.36 0.62 0.90`.

### `spawn <x> <y> <z> [yaw]`

Required. `x y z` is the player's **feet** position. `yaw` is in radians; `0` faces toward `-Z`. The game is always first person: the camera starts at the player's eye position (0.72 units above the player's center, 1.62 units above the feet) and looks where the player faces. The equipped player skin (`.nxskin`) is drawn in first person; any skin box that contains the eye point is skipped so the camera is never blocked. Looking up and down is clamped to about -1.45 to +1.45 radians.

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
| `move` | In sandbox maps, the player can grab this box with A, carry it in front of the camera, and drop it with A. Dropped movable boxes fall with gravity and land on other boxes. |

All boxes can be moved, recolored, hidden, and made solid/non-solid from Lua. Collision uses the current position, visibility, and solid state. In sandbox maps, A grabs or drops the nearest movable box (or spawned add-on) the player is looking at, within about 3.6 m; in activities A is the Lua interact button.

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

## Add-on format (`.nxaddon`)

An add-on is a ZIP file with the extension `.nxaddon`. It contains these files at the ZIP root (no subfolders):

| File | Required | Limit | Purpose |
| --- | --- | --- | --- |
| `model.nxmodel` | yes | 2 MB | UTF-8 text list of colored boxes |
| `addon.ini` | no | 8 KB | Optional title, author, version, description, and solid flag |
| `icon.png` | no | 4 MB | Optional square PNG icon, up to 2048x2048. Missing icons use a placeholder tile |

The whole archive is limited to 2 MB. The Rust packer writes uncompressed (stored) ZIP entries; the Switch client can also read deflate-compressed entries. Build and check add-ons with:

```sh
nxspaces validate-addon addons/traffic_cone
nxspaces pack-addon addons/traffic_cone out.nxaddon
```

### `model.nxmodel` format

One box per line:

```text
box <x> <y> <z> <sizeX> <sizeY> <sizeZ> <r> <g> <b>
```

- `x y z` is the **center** in local add-on coordinates, and sizes are **full extents**. Sizes must be greater than zero.
- Colors are 0 to 1.
- Lines starting with `#` and empty lines are ignored.
- At least 1 box and at most 32 boxes per add-on (`MAX_ADDON_BOXES = 32`).
- Local `y` is up. The bottom of the model's bounds sits on the ground when spawned.

Example:

```text
# Traffic cone
box 0 0.50 0 0.36 1.00 0.36 1.00 0.45 0.12
box 0 0.09 0 0.52 0.18 0.52 0.14 0.14 0.15
box 0 0.62 0 0.30 0.12 0.30 0.95 0.95 0.95
```

### `addon.ini` (optional)

Simple `key = value` text, same rules as `pack.ini` (empty lines and `#` comments ignored, keys case-insensitive). Unknown keys are an error in `nxspaces validate-addon`.

| Key | Max characters | Purpose |
| --- | --- | --- |
| `title` | 48 | Add-on name shown in the hub and spawn menu. Default: file name with words split on `_`, `-`, and `.` |
| `author` | 40 | Creator name shown in the hub and spawn menu |
| `version` | 20 | Add-on version |
| `description` | 320 | Short text for the hub card and footer |
| `solid` | - | `true` (default) for collision and gravity, or `false` for a floating ghost add-on |

### Spawning in maps

- In a sandbox map, press **Y** to open the spawn menu. D-pad or left stick up/down selects an add-on, **A** spawns it 2.6 units in front of the player, **B** closes the menu, and **X** clears all spawned add-ons.
- Spawned solid add-ons fall with gravity and land on map boxes, movable map boxes, and other solid add-ons. They collide with each other, so stacked or adjacent add-ons do not clip; overlapping spawns and overlaps are pushed apart by depenetration. The player collides with and can stand on them.
- Ghost add-ons (`solid = false`) float at the player's center height where they are spawned and do not collide with the player or each other.
- Collision for a spawned add-on is a single axis-aligned bounding box around all of its boxes.
- Up to 32 spawned add-ons per map (`MAX_SPAWNED_ADDONS = 32`), with up to 32 boxes each.
- Spawn and clear requests go through the shared state mutex and are processed on the simulation thread. The render thread never edits the entity list.
- Add-ons cannot be spawned in activities, and there is no Lua API for add-ons.

### Built-in demo add-ons

The bundled add-ons are packed from source folders in `addons/`:

| Folder | Pack file | Title | Boxes |
| --- | --- | --- | --- |
| `addons/traffic_cone` | `client/romfs/addons/traffic_cone.nxaddon` | Traffic Cone | 6 |
| `addons/crate` | `client/romfs/addons/crate.nxaddon` | Crate | 7 |
| `addons/barrel` | `client/romfs/addons/barrel.nxaddon` | Oil Barrel | 5 |
| `addons/work_lamp` | `client/romfs/addons/work_lamp.nxaddon` | Work Lamp | 5 |

## Player skin format (`.nxskin`)

A player skin is a ZIP file with the extension `.nxskin`. It contains these files at the ZIP root (no subfolders):

| File | Required | Limit | Purpose |
| --- | --- | --- | --- |
| `model.nxmodel` | yes | 2 MB | UTF-8 text list of colored boxes |
| `skin.ini` | no | 8 KB | Optional title, author, version, and description |
| `icon.png` | no | 4 MB | Optional square PNG icon, up to 2048x2048. Missing icons use a placeholder tile |

The whole archive is limited to 2 MB. The Rust packer writes uncompressed (stored) ZIP entries; the Switch client can also read deflate-compressed entries. Build and check skins with:

```sh
nxspaces validate-skin skins/default
nxspaces pack-skin skins/default out.nxskin
nxspaces new-skin my_skin
```

### Skin `model.nxmodel` format

The box list is the same text format used by add-ons:

```text
box <x> <y> <z> <sizeX> <sizeY> <sizeZ> <r> <g> <b>
```

- `x y z` is the **center** in local skin coordinates, and sizes are **full extents**. Sizes must be greater than zero. Colors are 0 to 1.
- Lines starting with `#` and empty lines are ignored.
- At least 1 box and at most 32 boxes per skin (`MAX_SKIN_BOXES = 32`).
- **Origin and facing:** the origin `(0, 0, 0)` is the feet center on the ground between the feet. `+Y` is up, `+X` is the player's right, and the character faces `-Z` (the same direction as the camera at yaw `0`).
- **Bounds:** every box must stay inside the player's skin bounds: `x` and `z` from `-0.75` to `0.75`, and `y` from `-0.01` to `2.2` (meters). The player collision box is `0.76` wide and deep and `1.8` tall.
- **First-person eye:** the camera sits at local `(0, 1.62, 0)`. Skin boxes that contain the eye point (within a 0.02 margin) are skipped so they cannot block the view. Usually the head box is skipped, while the torso, arms, legs, and feet stay visible when looking down.
- Skins are visual only. They do not change player collision, movement, or camera height.

Example:

```text
# Simple player skin (feet at the origin, +Y up, facing -Z)
box 0 0.42 0 0.32 0.84 0.20 0.16 0.18 0.24
box 0 1.15 0 0.46 0.62 0.26 0.92 0.48 0.16
box 0 1.68 0 0.32 0.28 0.30 0.88 0.68 0.52
```

### `skin.ini` (optional)

Simple `key = value` text, same rules as `pack.ini` (empty lines and `#` comments ignored, keys case-insensitive). Unknown keys are an error in `nxspaces validate-skin`.

| Key | Max characters | Purpose |
| --- | --- | --- |
| `title` | 48 | Skin name shown in the hub. Default: file name with words split on `_`, `-`, and `.` |
| `author` | 40 | Creator name shown in the hub |
| `version` | 20 | Skin version |
| `description` | 320 | Short text for the hub card and footer |

### Choosing a skin

- Skins appear as cards on the hub **You** tab after SD activities, maps, and add-ons. Built-in skins show a "Built in skin" tag; SD skins show "SD skin".
- The equipped skin has an **Equipped** badge. Highlight another skin and press **A** to equip it. The choice is saved to `sdmc:/switch/NX-spaces/skin.txt` and loaded on the next start; if the saved skin is missing, the client falls back to `default`, then to the first skin.
- Put `.nxskin` files in `sdmc:/switch/NX-spaces/skins/` to add skins. The client scans up to 32 skins in total across built-in and SD skins. Broken skin files are skipped and logged.
- The equipped skin applies to activities and maps.

### Built-in demo skins

The bundled skins are packed from source folders in `skins/`:

| Folder | Pack file | Title | Boxes |
| --- | --- | --- | --- |
| `skins/default` | `client/romfs/skins/default.nxskin` | Explorer | 15 |
| `skins/scout` | `client/romfs/skins/scout.nxskin` | Scout | 16 |

## Player and physics constants

- Player box: half extents `0.38 x 0.90 x 0.38` (1.8 units tall). The first-person camera is at eye height, 0.72 units above the player center (1.62 units above the feet; `kSkinEyeHeight`).
- Walk speed 5.6, sprint speed 8.2, gravity 19.6, jump speed 8.4 (about 1.8 units of jump height).
- Simulation runs at a fixed 120 steps per second on its own thread.
- Falling below `y = -20` respawns the player at the spawn point.
- A box top up to about 1.8 units above the player's feet can be reached with one jump. While grounded and moving, steps up to 0.26 units high are climbed automatically (the Construct map stairs use 0.25-unit steps).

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
  ],
  "maps": [
    {
      "id": "sky_yard",
      "title": "Sky Yard",
      "author": "NX-spaces community",
      "version": "0.1.0",
      "description": "A simple sandbox map with movable crates.",
      "file": "maps/sky_yard.nxmap",
      "size": 2048
    }
  ],
  "addons": [
    {
      "id": "road_sign",
      "title": "Road Sign",
      "author": "NX-spaces community",
      "version": "0.1.0",
      "description": "A simple sign model.",
      "file": "addons/road_sign.nxaddon",
      "size": 4096
    }
  ]
}
```

- `games`, `maps`, `add-ons`: content lists. `games` is the activity list, `maps` is the map list, and `addons` (or `add-ons`) is the add-on list. The lists are optional, but the index must contain at least one of them. Each list accepts up to 128 entries.
- `id`: content ID. Used as the saved file name, `<id>.nxgame`, `<id>.nxmap`, or `<id>.nxaddon`. Use lowercase letters, digits, `_` or `-`, at most 48 characters.
- `title`, `author`, `version`, `description`: text shown on the hub card and footer. The client shows printable ASCII only.
- `file`: relative path in the content repository. It must use only letters, digits, `_`, `-`, `.`, and `/`, with no `..`:
  - games: start with `packs/` and end with `.nxgame`
  - maps: start with `maps/` and end with `.nxmap`
  - add-ons: start with `addons/` and end with `.nxaddon`
- `size`, `sha256`, `icon`: extra fields for tools and future use. The current client ignores them.
- Unknown fields are ignored, so the index can grow later.

Files are downloaded from `https://raw.githubusercontent.com/Bizzerowasnotavailable/NX-spaces-content/main/<file>` and saved to:
- games: `sdmc:/switch/NX-spaces/games/<id>.nxgame` (max 32 MB)
- maps: `sdmc:/switch/NX-spaces/maps/<id>.nxmap` (max 2 MB)
- add-ons: `sdmc:/switch/NX-spaces/addons/<id>.nxaddon` (max 2 MB)

On startup and when the user presses **X**, the client downloads the index on a worker thread. The current client does not verify HTTPS certificates. Browsing the catalog requires a network connection; installed content always works offline. Downloaded content appears in its tab and in **You**.
