# NX-spaces TODO

Current state at this handoff: **v0.3.1**, commit `d36425e` on `main`.
The new maps/add-ons/first-person work below has **not been started in code yet**.
The working tree was clean before this TODO was added.

## Done and verified

- [x] NX-spaces client builds and runs on Switch hardware (v0.1.0).
- [x] Hub UI, search keyboard, and online catalog (v0.3.0, `a12bd10`).
- [x] Card border cut fixed: the rounded-rectangle triangle fan in `client/source/hub.cpp` now closes on the left edge.
- [x] White icon corners fixed: `roundIconCorners` in `client/source/game_pack.cpp` masks every pack icon to rounded corners.
- [x] Online check fixed: `client/source/online.cpp` uses mbedtls over libnx sockets instead of libcurl, so it does not use Eden's SSL service.
- [x] v0.3.1 tested by the user in Eden: works fine, including the online check and releases.
- [x] Public releases published on `NX-spaces`: v0.1.0, v0.2.0, v0.2.1, v0.2.2, v0.3.0, v0.3.1. v0.3.1 is latest and has the NRO, `base_sandbox.nxgame`, `SHA256SUMS`, and the `nxspaces` tool for Windows, Linux, and macOS.
- [x] Content repo release `content-2026-12-17` published with `base_sandbox.nxgame`, `sky_steps.nxgame`, and `index.json`.

## CI note (v0.3.1 run `50028057405`)

- Switch client job (`devkitPro`): **success** with mbedtls.
- Rust tools Windows and Linux: **success**.
- Rust tools macOS: **cancelled** (runner did not finish). The overall run is marked failed because of this cancellation, not a code error.
- Action for next agent: rerun the workflow on `main` to get a green macOS job.
- The PAT in git credentials has no `workflow` scope. If `.github/workflows/*` must change, edit it through the GitHub integration, not `git push`.

## Next request from the user (not implemented)

1. **First-person view**
   - [ ] Make the game first person in all modes (activities and maps).
   - [ ] Move the camera to the player's eye position; hide the player body/head/face boxes.
   - [ ] Allow looking up and down (pitch range around -1.45 to +1.45 radians; current `camPitch` starts at 0.32 and is clamped 0.06..0.95 in `simulation.cpp`).
   - [ ] Add a small crosshair overlay.

2. **Add-ons (models) support**
   - [ ] Define a `.nxaddon` ZIP package format. Proposed: `model.nxmodel` (required, text list of colored boxes) and `addon.ini` (optional `title`, `author`, `version`, `description`, `solid`). Icons are optional; use placeholder tiles if missing.
   - [ ] Proposed `model.nxmodel` line: `box <x> <y> <z> <sizeX> <sizeY> <sizeZ> <r> <g> <b>` (local coords, max 32 boxes per add-on, max 2 MB).
   - [ ] Add an add-on loader and scan:
     - built-in `romfs:/addons/*.nxaddon`
     - SD card `sdmc:/switch/NX-spaces/addons/*.nxaddon`
   - [ ] Add built-in demo add-ons (for example traffic cone, crate, barrel, work lamp) so there is something to spawn right away.
   - [ ] Render add-ons in the 3D world and give them collision.
   - [ ] Do **not** allow add-ons in activities (see rule below).

3. **Maps and a generic construct-style map**
   - [ ] Load standalone `.nxmap` files:
     - built-in `romfs:/maps/*.nxmap`
     - SD card `sdmc:/switch/NX-spaces/maps/*.nxmap`
   - [ ] Add a built-in sandbox map `client/romfs/maps/construct.nxmap`, similar to `gm_construct`: large concrete yard, half-built warehouse/building, stairs and elevated walkways, pillars, barriers, crates, open space for spawning add-ons.
   - [ ] Map metadata (title/author/description) for built-in map in code; SD maps use the pretty file name. Optional `map.ini` later.
   - [ ] Add map launch from the hub in a sandbox mode (no Lua script, add-ons allowed).

4. **Spawn menu inside maps**
   - [ ] Add an in-game spawn menu for maps only. Proposed controls: **Y** opens/closes the menu; D-pad/stick up/down selects an add-on; **A** spawns the selected add-on in front of the player; **B** closes; **X** clears all spawned add-ons in the map.
   - [ ] Show installed add-ons with title/author and current spawned count.
   - [ ] Give spawned add-ons simple gravity and landing on map boxes, and let the player stand on and collide with them.
   - [ ] Give a clear message if the player presses Y in an activity: add-ons are off in activities.
   - [ ] Optional later: pick up, move, rotate, or delete one spawned add-on.

5. **Hub tabs: Activities separate from YOU**
   - [ ] Change hub tabs to: **Activities**, **Maps**, **Add-ons**, **You**.
   - [ ] **Activities**: ready-made game packs (built-in, SD `.nxgame`, and online games). Launch with A. These are ready-made experiences, so add-ons are **off** and the spawn menu is disabled.
   - [ ] **Maps**: built-in Construct map plus SD `.nxmap` maps. Launch with A into sandbox mode with the spawn menu enabled.
   - [ ] **Add-ons**: installed `.nxaddon` models (built-in and SD). Show details; add-ons are for maps, not activities.
   - [ ] **You**: downloaded/user content on the SD card: SD maps and SD add-ons. **Do not put activities in the You tab** (user request). Show an empty-state hint when the SD has no maps/add-ons.
   - [ ] Search should filter the current tab.
   - [ ] Footer text must state when add-ons are off (Activities) or how to open the spawn menu (Maps).

## Rule: no add-ons in activities

The user said add-ons must not be usable inside activities because those are ready-made experiences and add-ons can lead to cheating.
- Enforce this in code: map sandbox mode enables add-ons and the spawn menu; activity mode rejects all add-on spawn requests.
- Do not add a Lua API that lets an activity spawn add-ons.

## Suggested files and changes for the next agent

Existing code that matters:
- `client/source/main.cpp`: hub/playing loop, launches `Simulation`, reads input.
- `client/source/hub.hpp` and `client/source/hub.cpp`: tabs, cards, search, footer, Canvas UI helpers. Tabs are currently `Games`, `Maps Soon`, `Add-ons Soon`; only tab 0 works.
- `client/source/catalog.hpp` and `client/source/catalog.cpp`: scans activities only.
- `client/source/game_pack.cpp`: ZIP loader using minizip (reuse pattern for `.nxaddon`).
- `client/source/map.hpp` and `client/source/map.cpp`: `.nxmap` parser (boxes, triggers, sky, spawn).
- `client/source/simulation.hpp` and `client/source/simulation.cpp`: physics, Lua, map entities, snapshot. Third-person camera state is here.
- `client/source/renderer.hpp` and `client/source/renderer.cpp`: draws boxes and 2D hub. `render()` currently draws a third-person camera and the player body; needs first-person camera, no player body, and a UI overlay pass for crosshair/spawn menu. `MAX_ENTITIES` is 256; consider a larger render limit or separate list for spawned add-on boxes.
- `client/source/logger.hpp` / `logger.cpp`: SD paths; add `NXSPACES_MAPS_DIR` and `NXSPACES_ADDONS_DIR`, and create the folders in `logInit`.
- `client/Makefile`: bump version (currently `0.3.1`), links `-lmbedtls -lmbedx509 -lmbedcrypto -lz`, no libcurl.
- `client/romfs/`: bundled `games/`, `fonts/`, `shaders/`; add `maps/` and `addons/`.
- `tools/nxspaces/src/main.rs`: Rust pack tool currently handles `.nxgame` only; add pack/validate commands for `.nxmap` and `.nxaddon` later if useful.
- `docs/FORMAT.md`: update with add-on and map formats after implementation.

Proposed new files:
- `client/source/addon.hpp`, `client/source/addon.cpp`: `AddonDef` and `loadAddon`.
- `client/romfs/maps/construct.nxmap`: built-in construct map.
- `client/romfs/addons/*.nxaddon` plus source folders (for example `addons/`): built-in add-ons.
- Spawn menu state/input/UI: add to `hub.hpp`/`hub.cpp` (reuse `Canvas`) or make a small `spawn_menu` module.

Implementation notes:
- Threading: `Simulation` runs on its own thread. Do not mutate its entity list directly from the render thread. Put spawn/clear requests in `SharedState` under its mutex; the simulation consumes them.
- Add-on rendering can reuse box drawing: flatten spawned add-on boxes into the snapshot with world positions, or pass add-on transforms to the renderer.
- Add-on collision can start as a single AABB per spawned add-on (bounds of all its boxes), with gravity and landing on map boxes. Player collision should include landed add-ons.
- Map entity count limit is 256; keep construct map well under it.
- Online catalog currently only downloads `.nxgame` activities. Online maps/add-ons are **not** in scope yet; add to the index/download code and content repo later.

## Build and test

Build the Switch client locally:
```sh
powershell.exe -NoProfile -ExecutionPolicy Bypass -File scripts/build-windows.ps1
```
Output: `client/NX-spaces.nro`; copy to `dist/NX-spaces-vX.Y.Z.nro` and update `dist/SHA256SUMS`.

Test in Eden:
- log: `C:\Users\Charlie\AppData\Roaming\eden\sdmc\switch\NX-spaces\log.txt`
- SD content folder in Eden: `C:\Users\Charlie\AppData\Roaming\eden\sdmc\switch\NX-spaces\`

Constraints to keep: offline-first single-player, no online multiplayer, stock clocks, deko3d, logs to `sdmc:/switch/NX-spaces/log.txt`, Rust tool with no external crates, user replies in brief simple English.

## Later / optional

- [ ] Online catalog support and content repo entries for maps and add-ons.
- [ ] Proper 3D mesh/texture model format instead of box-part models.
- [ ] Add-on icons and map icons.
- [ ] Lua hooks for maps and add-ons (place, remove, events).
- [ ] Save spawned add-ons or map selection between sessions.
- [ ] More built-in maps and demo add-ons.
- [ ] Rerun CI and publish a new release after this feature set is done.
