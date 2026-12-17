# NX-spaces

NX-spaces is a single-player content hub for Nintendo Switch homebrew. Users browse **content packs** on the Switch screen, launch installed games and sandbox maps, grab and move objects in maps, spawn add-ons in maps, search their library, and download new activities, maps, and add-ons from the community repository. It runs offline and syncs when the user asks.

The hub has four tabs: **Activities**, **Maps**, **Add-ons**, and **You**.

- **Activities** are `.nxgame` ZIP packs with a map, a square PNG icon, sandboxed Lua logic, and optional `pack.ini` metadata. Add-ons are off in activities.
- **Maps** are standalone `.nxmap` text maps launched in sandbox mode with the in-game spawn menu enabled.
- **Add-ons** are `.nxaddon` ZIP models made of colored boxes. They can be spawned only in maps.
- **Player skins** are `.nxskin` ZIP models made of colored boxes. They are chosen on the You tab and drawn in first person in all modes. Skins are cosmetic only.
- **You** shows your downloaded content on the SD card (SD activities, SD maps, and SD add-ons) plus all player skins. The Activities, Maps, and Add-ons tabs show installed content plus online content from the community repository.

- Client repository: <https://github.com/Bizzerowasnotavailable/NX-spaces>
- Releases (NRO and game tool): <https://github.com/Bizzerowasnotavailable/NX-spaces/releases>
- Community content repository: <https://github.com/Bizzerowasnotavailable/NX-spaces-content>
- Guide: [Create and submit a game](docs/CREATE_A_GAME.md)
- Pack, map, add-on, and Lua reference: [docs/FORMAT.md](docs/FORMAT.md)
- Development log and roadmap: [JOURNEY.MD](JOURNEY.MD)

## Try the playtest build

The current build is `dist/NX-spaces-v0.5.2.nro`. It adds the **player skin standard** (`.nxskin`): box-model skins packed in ZIP files, a skin picker on the **You** tab, saved equipped skin, a first-person player body, per-part skin textures, a ragdoll add-on, add-on throw/push physics, and two built-in example skins (Explorer and Scout). It also keeps the v0.5.1 features: a larger, less crowded **Construct** map with a green floor and movable objects, grab/carry/drop controls in maps, full add-on-to-add-on physics and collision, online maps and add-ons, and a **You** tab with downloaded activities and maps (plus add-ons).

v0.3.1 was tested by the user in Eden and works, including the online check. v0.4.0 was started in Eden: the catalog scans 1 activity, 1 map, and 4 add-ons, and the hub shows its first frame. v0.5.0 was started in Eden with the new 78-box Construct map. v0.5.1 adds add-on-to-add-on collision/stacking and a green Construct floor. v0.5.2 adds player skins and was started in Eden; full gameplay, physics, skins, and grab/carry/drop controls still need a playtest in Eden or on Switch hardware.

v0.5.3 adds ragdoll add-ons, add-on throw/push physics, per-part skin textures, a startup app-update check against the latest GitHub release, and a dev test skin with separate leg textures (fishnets on legs only).

The v0.1.0 level was tested on a real Switch and ran fine.

### Install on a Switch

1. Put `NX-spaces-v0.5.2.nro` on the SD card as `sdmc:/switch/NX-spaces.nro`. (The current build is `dist/NX-spaces-v0.5.2.nro`; rename it to `NX-spaces.nro` on the SD card.)
2. On the Switch, hold **R** while launching any installed game or app. Keep holding **R** until the homebrew menu opens. This is title override mode and gives the app enough memory for deko3d.
3. Launch **NX-spaces** from the homebrew menu.
4. The app opens on the Content Hub. Logs go to `sdmc:/switch/NX-spaces/log.txt` and stdout (visible with `nxlink`).

The client uses stock Switch clocks. It never changes CPU, GPU, or memory clocks.

### Content Hub controls

| Button | Action |
| --- | --- |
| D-pad or left stick | Move the card cursor |
| L / R | Previous / next page |
| ZL / ZR | Previous / next tab (Activities, Maps, Add-ons, You) |
| A | Launch an installed activity or map, download an Online activity, map, or add-on, or equip the selected skin on the You tab |
| Y | Open the search keyboard (press again or pick Done to close it) |
| X | Check the content repository for new activities, maps, and add-ons |
| B | Delete a search character (keyboard open) or clear the search |
| + | Exit to the homebrew menu |

Search keyboard: D-pad moves between keys, **A** types, **B** deletes, **X** clears the query, **Y** closes the keyboard. The search stays active after the keyboard closes and filters the current tab only. Press **B** in the hub to clear it.

### Game controls

The game is always first person. The camera is at the player's eye position, a small crosshair is drawn in the center, and the equipped player skin is drawn as a first-person body (any skin box around the eye point is skipped so it cannot block the view). Look up and down with the right stick.

| Button | Action |
| --- | --- |
| Left stick | Move |
| Right stick | Look (pitch clamped to about -1.45..+1.45 rad) |
| B | Jump |
| ZR (hold) | Sprint |
| A | Interact in activities (the lamp in the base game), or grab/drop an object in maps |
| X | Respawn at the spawn point |
| Y | Open the spawn menu (sandbox maps only; shows "Add-ons are off in Activities" in activities) |
| Minus | Stop the game and return to the Content Hub |
| + | Exit to the homebrew menu |

### Holding and moving objects (maps only)

In a sandbox map, look at a movable object (crates, barriers, or spawned add-ons) within about 3.6 units and press **A** to grab it. It follows the crosshair in front of the camera while you walk and look around. Press **A** again to drop it. Dropped objects fall with gravity and land on the floor or other boxes. You cannot collide with the object while holding it. A small hint at the top left shows when you are holding something. In activities, **A** remains the Lua interact button, so movable objects and add-ons are off there.

### Spawn menu (maps only)

| Button | Action |
| --- | --- |
| Y | Open or close the spawn menu |
| D-pad / left stick up or down | Select an add-on |
| A | Spawn the selected add-on about 2.6 units in front of the player |
| X | Clear all spawned add-ons in the map |
| B | Close the spawn menu |

The menu shows each installed add-on's title and author, plus the current spawned count. Up to 32 add-ons can be spawned in one map. Solid add-ons fall with gravity, land on map boxes and other solid add-ons, and collide with each other and movable map boxes so they stack or sit side by side instead of clipping. Overlapping spawns are pushed apart. The player can stand on and collide with solid add-ons. Ghost add-ons (`solid = false` in `addon.ini`) float where they are spawned and do not collide. Spawned solid add-ons can also be grabbed, carried, and dropped with **A** when the spawn menu is closed. Add-ons are never available in activities and there is no Lua API to spawn them.

### Online catalog and search

- The client checks the content repository's [`index.json`](https://raw.githubusercontent.com/Bizzerowasnotavailable/NX-spaces-content/main/index.json) on startup and when the user presses **X**.
- Online activities, maps, and add-ons that are not installed show a colored placeholder tile with an **Online** tag in their tabs. Installed content plus online content is shown in one list per tab.
- Press **A** on an Online item to download it from the repository. Activities are saved to `sdmc:/switch/NX-spaces/games/<id>.nxgame`, maps to `sdmc:/switch/NX-spaces/maps/<id>.nxmap`, and add-ons to `sdmc:/switch/NX-spaces/addons/<id>.nxaddon`. The hub scans the file, switches to the installed item, and also lists it in **You**. Progress and errors show in the header and in `log.txt`.
- The index and file downloads use HTTPS. The client does not bundle a certificate store yet, so it does not verify certificates. Only use the official content repository.
- The network work runs on a worker thread. The hub stays responsive while it checks or downloads. Without a network connection, the hub still works with installed content.
- Search matches text in the title, author, description, and ID of installed and online items. Search stays local; it does not send anything to a server.

### Base Sandbox pack

Collect all 12 gold cubes. The green beacon then lights up on top of the tower. Climb the tower and step into the goal zone on top to start a new coin run. Press **A** near the lamp on the spawn plaza to toggle it.

## Maps and add-ons

- **Construct map:** built-in sandbox map in `client/romfs/maps/construct.nxmap`. The yard was expanded to 72x72 units and reduced to 78 boxes to feel bigger and less crowded. It has a green tiled yard and warehouse floor, a half-built warehouse, stairs (0.25-unit steps), elevated walkways, pillars, barriers, movable crates and barriers (`move` flag), and open space for spawning add-ons. Launch it with **A** in the Maps tab. Maps run without a Lua script, with add-ons and the spawn menu enabled. **A** grabs and drops movable objects.
- **Built-in add-ons:** Traffic Cone, Crate, Oil Barrel, and Work Lamp, packed from the source folders in `addons/` into `client/romfs/addons/`.
- **SD card maps:** put `.nxmap` files in `sdmc:/switch/NX-spaces/maps/`. The hub shows up to 32 maps. The title is made from the file name, for example `my_yard.nxmap` becomes "My Yard".
- **SD card add-ons:** put `.nxaddon` files in `sdmc:/switch/NX-spaces/addons/`. The hub shows up to 32 add-ons. Missing `icon.png` files use a placeholder tile.
- **Player skins:** `.nxskin` ZIP files with `model.nxmodel` (1 to 32 colored boxes, feet origin, +Y up, facing -Z, within x/z -0.75..0.75 and y -0.01..2.2), optional `skin.ini`, and optional square `icon.png`. Built-in skins are Explorer and Scout (packed from `skins/` into `client/romfs/skins/`). Put SD skins in `sdmc:/switch/NX-spaces/skins/`; up to 32 skins total.
- **Skin textures:** each box in a skin can use its own texture image. Pack `texture_0.png`, `texture_1.png`, ... (one per textured box) or a single legacy `texture.png` for texture 0. The model line becomes `box <x> <y> <z> <sizeX> <sizeY> <sizeZ> <r> <g> <b> [textureIndex]`, where `0` means no texture and `N >= 1` picks texture `N-1`. The skin drawer samples the box's texture on every face; the current atlas still covers the whole face.
- **You tab:** lists your downloaded / SD card content (SD activities, SD maps, and SD add-ons) plus all player skins. Highlight a skin and press **A** to equip it; the equipped skin shows an **Equipped** badge and is saved in `sdmc:/switch/NX-spaces/skin.txt`. Skins apply to both activities and maps.
- **Footer:** the Activities footer states that add-ons are off in activities. The Maps footer explains how to open the spawn menu with **Y**.
- Bad activity, map, add-on, or skin files are skipped, logged in `log.txt`, and counted in the hub footer for that tab.

## Content packs and the community repo

- **Online:** open the hub and press **X**. New activities, maps, and add-ons are listed in their tabs with an Online tag. Press **A** to download one. Downloaded items appear in **You**.
- **By hand:** put any number of `.nxgame` files in `sdmc:/switch/NX-spaces/games/`. The hub lists the bundled Base Sandbox pack first, then SD card packs sorted by file name.
- The hub lists up to 64 installed activities, 32 maps, 32 add-ons, and 32 skins. Each card shows its icon, title, author, version, description, and source (Built in, SD card, Online).
- Packs with a bad ZIP, PNG, map, or Lua file are skipped. The hub shows a count of skipped packs, and `log.txt` has the reason.
- `pack.ini` is optional. Without it, the hub makes a title from the file name, for example `my_cool_game.nxgame` becomes "My Cool Game". See [docs/FORMAT.md](docs/FORMAT.md).

The community repository keeps the source of every published game in `games/<id>/`, the built pack in `packs/<id>.nxgame`, and the catalog in `index.json`. Anyone can submit a game with a pull request. A GitHub Actions check validates every submission. Read the full guide in [docs/CREATE_A_GAME.md](docs/CREATE_A_GAME.md) and the rules in [NX-spaces-content/CONTRIBUTING.md](https://github.com/Bizzerowasnotavailable/NX-spaces-content/blob/main/CONTRIBUTING.md).

## Repository layout

```
client/               Switch homebrew client (C++17, deko3d, libnx)
  source/             Hub UI, renderer, online catalog, simulation, Lua sandbox, pack/map/add-on loaders, PNG decode, logger
  romfs/games/        Bundled base_sandbox.nxgame
  romfs/maps/         Bundled construct.nxmap sandbox map
  romfs/addons/       Bundled demo .nxaddon packs
  romfs/skins/        Bundled demo .nxskin player skins
  romfs/fonts/        UI bitmap font atlas (Poppins, OFL 1.1)
games/base_sandbox/   Source of the base game (activity.png, map.nxmap, main.lua, pack.ini)
addons/               Source folders for the bundled add-ons (model.nxmodel, addon.ini, icon.png)
skins/                Source folders for the bundled player skins (model.nxmodel, skin.ini, icon.png)
assets/fonts/         Poppins TTF files (Medium, SemiBold) and the OFL license
tools/nxspaces/       Rust pack/validate/info/new CLI (cross-platform, no crates)
tools/gen_font_atlas.py  Rebuilds the UI font atlas and metrics from the Poppins TTFs
third_party/lua/      Lua 5.4.7 source (MIT)
docs/CREATE_A_GAME.md Guide for making and submitting a game
docs/FORMAT.md        Pack, map, add-on, skin, metadata, Lua, and index.json format
scripts/              Helper build scripts
dist/                 Built NRO files and base_sandbox.nxgame
JOURNEY.MD            Progress, decisions, next steps
```

## Build the Switch client

Requirements: devkitPro with devkitA64, libnx, switch-tools, and the Switch portlibs: zlib, minizip, libpng, and mbedtls (`switch-mbedtls`). GNU make is required.

Install the mbedtls portlib with the devkitPro package manager if it is missing (on Linux and macOS the command is `dkp-pacman`):

```sh
pacman -S --noconfirm --needed switch-mbedtls
```

Linux and macOS:

```sh
export DEVKITPRO=/opt/devkitpro
./scripts/build.sh
```

Windows (PowerShell, devkitPro installed at `C:\devkitPro`):

```powershell
powershell -ExecutionPolicy Bypass -File scripts/build-windows.ps1
```

The output is `client/NX-spaces.nro`. The bundled game, Construct map, add-ons, skins, and font atlas are already committed, so a normal client build does not need Rust or Python.

To rebuild the bundled pack after editing files in `games/base_sandbox/`:

```sh
cargo run --release --manifest-path tools/nxspaces/Cargo.toml -- pack games/base_sandbox client/romfs/games/base_sandbox.nxgame
make -C client
```

To rebuild a bundled add-on after editing files in `addons/<name>/`:

```sh
cargo run --release --manifest-path tools/nxspaces/Cargo.toml -- pack-addon addons/traffic_cone client/romfs/addons/traffic_cone.nxaddon
make -C client
```

To rebuild a bundled player skin after editing files in `skins/<name>/`:

```sh
cargo run --release --manifest-path tools/nxspaces/Cargo.toml -- pack-skin skins/default client/romfs/skins/default.nxskin
make -C client
```

To rebuild the font atlas after changing the TTFs in `assets/fonts/`:

```sh
python tools/gen_font_atlas.py assets/fonts client/romfs/fonts/ui_font.png client/source/ui_font.hpp
```

The client Makefile includes `-pipe` so native Windows devkit GCC does not need a writable `C:\Windows` temp folder.

## Game pack tools (Rust)

The tool has no external crate dependencies and runs on Windows, Linux, and macOS:

```sh
cd tools/nxspaces
cargo build --release
./target/release/nxspaces help      # nxspaces.exe on Windows
```

Commands:

```sh
nxspaces new my_game                         # create a template game folder (with pack.ini)
nxspaces validate games/base_sandbox         # check a folder
nxspaces validate pack.nxgame                # check a ZIP pack
nxspaces pack games/base_sandbox out.nxgame  # build a .nxgame ZIP
nxspaces info out.nxgame                     # list entries and checks
nxspaces validate-addon addons/traffic_cone  # check an add-on folder or .nxaddon file
nxspaces pack-addon addons/traffic_cone out.nxaddon  # build a .nxaddon ZIP
nxspaces new-skin my_skin                    # create a template skin folder
nxspaces validate-skin skins/default         # check a skin folder or .nxskin file
nxspaces pack-skin skins/default out.nxskin  # build a .nxskin ZIP
nxspaces validate-map client/romfs/maps/construct.nxmap  # check a standalone map
```

See [docs/FORMAT.md](docs/FORMAT.md) for the full format reference.

## UI design

- **Font:** Poppins (SIL Open Font License 1.1) in Medium and SemiBold. The atlas has four proportional sizes: Small 16, Body 20, Label 25, and Title 36. Each glyph has its own position and advance, so the hub uses smooth proportional text instead of fixed-width blocks.
- **Layout:** dark navy background, rounded cards and pills drawn as triangle fans from one white texture patch, warm coral accent, muted teal for online and status text. Four tabs (Activities, Maps, Add-ons, You) with counts. Cards show an icon tile, source tag, title, author, version, and two-line description. Add-on and skin cards without `icon.png` use a placeholder tile with the initial. The equipped skin card shows an **Equipped** badge. The footer shows details for the selected entry and the add-on rule for the tab. Icon corners are rounded in the client with an alpha mask, so square PNGs do not show white corners.
- **Layers:** background shapes, content icons, then text and overlays. Search opens an on-screen keyboard overlay in the front layer. In-game HUD overlays (crosshair, spawn menu, toast) draw through the same 2D UI pass after the 3D world. No new shader work was needed for the rounded shapes.

## Performance and threading

- **deko3d** renderer at 1280x720, double-buffered swapchain, one depth buffer, no MSAA. 192 texture slots (font atlas + up to 64 activity icons + up to 32 add-on icons + up to 32 skin icons), 8192 descriptor memory, 1 MB command memory.
- **Two draw paths:** a 3D world shader for activities and maps, and a 2D UI shader pair for the hub and in-game HUD overlay. The hub uses one dynamic vertex buffer, the font atlas, and one texture per installed activity, add-on, or skin icon (decoded with libpng and resized to 256x256).
- **First-person camera:** the renderer draws from the player's eye position with yaw and pitch from the snapshot, and draws the equipped skin's boxes (skipping any box containing the eye point) as a first-person body. A small crosshair is part of the HUD overlay.
- **Simulation thread:** fixed 120 Hz physics, collision, triggers, object grabbing/carrying, Lua callbacks, and add-on spawning. It publishes a heap-allocated snapshot under a mutex. Rendering copies the snapshot and never runs Lua or physics.
- **Add-on requests:** spawn/clear requests from the main thread go through `SharedState` under the simulation mutex. Only the simulation thread mutates the entity and add-on lists. Spawned add-ons get a separate render list so map entity limits are unchanged (`MAX_ENTITIES = 256`, up to 32 spawned add-ons with up to 32 boxes each).
- **Online worker thread:** index download, JSON parsing, and pack downloads run on a separate thread with its own mutex-protected status. TLS runs in userland with mbedtls, so it does not use the Switch SSL service. The main thread polls it once per frame.
- One shared unit cube mesh and one shader pair draw all boxes, including add-on boxes. Each draw gets its own 256-byte uniform slice, so no per-frame buffer uploads are needed.
- The client uses **stock Switch clocks**. It does not call `clkrst` or change performance modes.
- Rendering waits for the previous frame in flight and presents with vsync, which limits the loop to the display refresh rate.

## Current limits

- v0.5.0 was started in Eden: the catalog scans 1 activity, the 78-box Construct map, and 4 add-ons, and the hub presents its first frame. v0.5.1 was started in Eden with add-on-to-add-on physics and the green Construct floor. v0.5.2 was started in Eden with the two built-in player skins and skin icon upload. v0.5.3 adds ragdoll add-ons and per-part skin textures. First-person play, the spawn menu, add-on physics, grab/carry/drop, and the skin picker/body are not yet playtested in Eden or on real Switch hardware. v0.3.1 was tested by the user in Eden and works, including the online check; the user confirmed v0.5.0 builds and runs. v0.1.0 ran fine on Switch hardware.
- Add-ons are available in maps only and are always off in activities. There is no Lua API for add-ons.
- Each spawned add-on uses one axis-aligned bounding box for collision, and up to 32 add-ons can be spawned per map. Solid add-ons and `move` map boxes use axis-separated AABB physics with gravity, landing, and depenetration, so they collide with each other and stack instead of clipping. Spawned add-ons and `move` map boxes can be grabbed, carried, and dropped in maps. Add-ons are not saved between sessions; there is no delete-one control yet.
- Standalone maps have no `map.ini` metadata file yet. SD maps use the pretty file name as the title.
- Online downloads support activities (`.nxgame`), maps (`.nxmap`), and add-ons (`.nxaddon`). The content repository currently lists only activities; the client is ready for maps and add-ons when they are added to `index.json`. Player skins are local only for now: built-in or `.nxskin` files in `sdmc:/switch/NX-spaces/skins/`.
- Online downloads use HTTPS without certificate verification, because no CA store is bundled. There is no separate signature check.
- Search uses an on-screen keyboard with A-Z, 0-9, and space. There is no system keyboard integration.
- No PC SDK or visual editor yet. Games, maps, add-ons, and skins are authored as text files and packed with the CLI.
- Maps, add-on models, and skin models are axis-aligned colored boxes; triggers exist in maps. Textures, audio, and save data are not supported yet.
- No multiplayer. Single-player only.

## License

MIT for the NX-spaces code. Lua 5.4.7 is included under its MIT license in `third_party/lua/`. The UI font is Poppins under the SIL Open Font License 1.1; see `assets/fonts/OFL.txt`.
