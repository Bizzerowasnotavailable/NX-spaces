# Create and submit an NX-spaces game

This guide shows you how to make a game pack, test it, and submit it to the community content repository so other players can download it in the hub.

## What you need

- A PC with [Git](https://git-scm.com/) and the [Rust toolchain](https://rustup.rs/).
- A GitHub account (to submit a game).
- A Nintendo Switch with homebrew, or the Eden emulator, to test your game. You can also test with the Eden emulator on your PC.

You do not need to build the Switch client to make a game.

## 1. Get the pack tool

Clone the NX-spaces repository and build the small Rust tool:

```sh
git clone https://github.com/Bizzerowasnotavailable/NX-spaces.git
cd NX-spaces
cargo build --release --manifest-path tools/nxspaces/Cargo.toml
```

The tool is at:

- Windows: `tools\nxspaces\target\release\nxspaces.exe`
- Linux and macOS: `tools/nxspaces/target/release/nxspaces`

The examples below use `nxspaces`. On Windows, use `nxspaces.exe` or add the folder to your `PATH`.

## 2. Make a game folder

Create a new game folder from the template:

```sh
nxspaces new my_game
```

This creates `my_game/` with four files:

| File | Required | What it is |
| --- | --- | --- |
| `activity.png` | yes | Square PNG icon, up to 2048x2048 and 4 MB |
| `map.nxmap` | yes | Text map with boxes, a spawn point, and triggers |
| `main.lua` | yes | Sandboxed Lua script for the game logic |
| `pack.ini` | no | Title, author, version, and description |

The template is ready to pack and run. Change it step by step.

### Set the metadata

Edit `pack.ini`:

```ini
# NX-spaces pack metadata (optional but recommended)
title = My Game
author = Your Name
version = 0.1.0
description = A short sentence about your game.
```

Limits: `title` 48 characters, `author` 40, `version` 20, `description` 320. Use printable ASCII characters only (letters, numbers, normal punctuation). Empty lines and lines that start with `#` are ignored. Unknown keys fail validation.

### Make the icon

Replace `activity.png` with your own square PNG. A 512x512 image is a good size. The hub shows the icon at about 96x96 pixels, so keep the main shape large and simple. The image must be square, between 1x1 and 2048x2048, and no more than 4 MB.

## 3. Build the map

`map.nxmap` is a text file. Each line is one command:

```text
# sky <r> <g> <b>
sky 0.38 0.66 0.93

# spawn <x> <y> <z> [yaw]  (y is the player's feet)
spawn 0 0.05 11 0

# box <name> <x> <y> <z> <sizeX> <sizeY> <sizeZ> <r> <g> <b> [flags...]
box ground 0 -0.5 0 48 1 48 0.24 0.44 0.34 tiles
box crate 2 0.6 -2 1.2 1.2 1.2 0.86 0.42 0.24 solid use
box star 0 1.5 -3 0.5 0.5 0.5 1.00 0.78 0.18 ghost spin bob glow

# trigger <name> <x> <y> <z> <sizeX> <sizeY> <sizeZ>
trigger goal 0 4.5 -13.5 4 2 2.4
```

Useful box flags:

- `solid` (default): the player can stand on it and cannot walk through it.
- `ghost`: no collision. Use it for collectibles and decorations.
- `use`: the player can target it with **A** (within 3 meters).
- `hidden`: starts invisible. Lua can show it later.
- `spin`, `bob`, `glow`, `tiles`: visual effects.

Limits: at most 256 boxes and triggers in total, and each name must be unique and at most 31 characters long. Positions are centers. Sizes are full sizes, not half sizes. The player can jump about 1.8 units high, so keep steps between platforms at 1.6 units or less.

Read the full reference in [FORMAT.md](FORMAT.md), and look at [games/base_sandbox/map.nxmap](../games/base_sandbox/map.nxmap) for a complete map.

## 4. Write the game logic

`main.lua` runs in a safe Lua sandbox. You can use these callbacks:

```lua
function on_start() end                  -- once, at the start
function on_update(dt) end               -- every simulation step (dt = 1/120 s)
function on_interact(name) end           -- A pressed near a "use" box
function on_enter_zone(name) end         -- player entered a trigger
function on_leave_zone(name) end         -- player left a trigger
```

The `game`, `player`, and `world` tables control the game:

```lua
local score = 0

function on_start()
    game.log("my game started")
end

function on_update(dt)
    if world.is_visible("star") and world.distance("star") < 1.35 then
        world.set_visible("star", false)
        world.set_color("goal", 0.35, 1.0, 0.55)
        score = score + 1
        game.log("score: " .. score)
    end
end

function on_interact(name)
    if name == "crate" then
        world.set_color("crate", 0.2, 0.5, 1.0)
    end
end
```

Scripts cannot open files, use the network, or start programs. See [FORMAT.md](FORMAT.md#mainlua-sandbox) for every function, and [games/base_sandbox/main.lua](../games/base_sandbox/main.lua) for a complete example.

## 5. Validate and pack

Run these commands from the NX-spaces folder:

```sh
nxspaces validate my_game
nxspaces pack my_game my_game.nxgame
nxspaces info my_game.nxgame
```

`validate` checks the icon, the map, the Lua text, and `pack.ini`. `pack` builds the `.nxgame` ZIP file. Fix every error before you continue.

## 6. Test your game

### In Eden on Windows

1. Start Eden once so it creates its SD card folder.
2. Copy your pack to `%APPDATA%\eden\sdmc\switch\NX-spaces\games\my_game.nxgame`.
3. Open `NX-spaces.nro` in Eden (the latest build is in `dist/` in the NX-spaces repository).
4. The hub shows your game with its icon and metadata. Select it and press **A**.
5. Play, then press **Minus** to return to the hub.

### On a Switch

1. Copy `my_game.nxgame` to `sdmc:/switch/NX-spaces/games/` on the SD card.
2. Launch NX-spaces with title override (hold **R** while opening the homebrew menu).
3. Find the game in the hub, press **A**, and test it. Press **Minus** to return.

Logs are at `sdmc:/switch/NX-spaces/log.txt` (in Eden: `%APPDATA%\eden\sdmc\switch\NX-spaces\log.txt`). If the hub skips your pack, the log shows the reason.

Check these points:

- The card shows the correct icon, title, author, and description.
- The player starts at the spawn point and can move and jump.
- Collectibles, triggers, and Lua callbacks work.
- The game does not trap the player. Press **X** to respawn at the spawn point.
- **Minus** returns to the hub, and the game launches again.

## 7. Submit your game

Games are published in the community repository: <https://github.com/Bizzerowasnotavailable/NX-spaces-content>. Every game is added with a pull request, and a check runs on each pull request.

### Prepare the files

1. Fork the content repository on GitHub, then clone your fork:

   ```sh
   git clone https://github.com/<your-name>/NX-spaces-content.git
   cd NX-spaces-content
   git checkout -b add-my-game
   ```

2. Choose a game ID. Use lowercase letters, digits, `_` or `-`. The folder name and pack file name use this ID. For example, `my_game`.

3. Copy your four source files to `games/my_game/`:

   ```text
   games/my_game/activity.png
   games/my_game/map.nxmap
   games/my_game/main.lua
   games/my_game/pack.ini
   ```

   Put only these files in the folder. Do not add extra files or folders.

4. Pack the game from inside the content repository:

   ```sh
   nxspaces validate games/my_game
   nxspaces pack games/my_game packs/my_game.nxgame
   ```

   The pack in `packs/` must match the source files in `games/` byte for byte. If you change a source file, pack it again.

5. Update the catalog and check everything:

   ```sh
   python3 scripts/update_index.py
   python3 scripts/check_packs.py
   python3 scripts/update_index.py --check
   ```

   On Windows, use `python` if `python3` is not found.

6. Add your game to the games table in `README.md` if you want (optional).

7. Commit and push to your fork:

   ```sh
   git add games/my_game packs/my_game.nxgame index.json README.md
   git commit -m "Add my_game"
   git push origin add-my-game
   ```

8. Open a pull request on <https://github.com/Bizzerowasnotavailable/NX-spaces-content> from your branch to `main`. Fill in the pull request template.

### What happens next

- GitHub Actions checks your pull request:
  - `nxspaces validate games/<id>` checks the game files.
  - `scripts/check_packs.py` checks that the pack matches the source and the icon is a square PNG.
  - `scripts/update_index.py --check` checks that `index.json` is current.
- A maintainer reviews the game. The review checks that the content is yours (or used with permission), that it is not hateful or illegal, and that it works.
- When the pull request is merged, the game is in `index.json` and `packs/`. Players can then press **X** in the hub to see it and press **A** to download it.

Rules:

- One game per pull request. Do not edit another author's game in the same pull request.
- Packs must be single-player and must work offline.
- Keep packs small. Downloads are limited to 32 MB. Most games are under 1 MB.
- To update your game later, make a new pull request with the new version and rebuild the pack.

### Maps and add-ons

Standalone maps and add-ons work on the Switch client now, offline from the SD card:

- **Maps:** put `.nxmap` files in `sdmc:/switch/NX-spaces/maps/`. Check a map with `nxspaces validate-map <file.nxmap>`. Maps launch in sandbox mode with the spawn menu enabled, and boxes flagged `move` can be grabbed and carried with **A**. The built-in Construct map is the sample to learn from (`client/romfs/maps/construct.nxmap`). See the map section in [FORMAT.md](FORMAT.md).
- **Add-ons:** make an add-on folder with `model.nxmodel` (1 to 32 colored boxes), optional `addon.ini`, and optional square `icon.png`. Check it with `nxspaces validate-addon <folder>`, pack it with `nxspaces pack-addon <folder> <out.nxaddon>`, and put the `.nxaddon` file in `sdmc:/switch/NX-spaces/addons/`. The source folders in `addons/` are examples.
- Add-ons are off in activities. They can only be spawned in maps, where solid add-ons fall with gravity and collide with each other and map boxes.

The client can also list and download maps and add-ons from the community repository `index.json` (`maps` and `addons` lists). Online submission of maps and add-ons is not open yet; the `maps/` folder in the content repository is reserved for later. For now, put a custom map inside a game pack if you want to share an activity online.
