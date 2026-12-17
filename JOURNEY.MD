# NX-spaces Journey

This file records decisions, progress, test notes, and next steps for NX-spaces. Update it after each work session or hardware test.

## 2026-12-17 - v0.5.2+: R3 camera toggle, online fetch fix

### User request

- Add 1st/3rd person camera switching using R3 (right stick click).
- Fix GitHub content fetching so it doesn't hang in Eden.

### Implementation

- **1st/3rd person switching (`simulation.hpp/.cpp`, `main.cpp`, `renderer.cpp`):** `InputState.toggleCamera` + `Snapshot.thirdPerson` + `Simulation.thirdPerson_` state. Pressing R3 (`HidNpadButton_StickR`) flips `thirdPerson_`. In first person: camera at eye position (0.72 above player center), look direction from camYaw/camPitch, eye-occluding skin boxes skipped. In third person: camera behind and above player (3.0 units back, 1.2 units up), looking at player's upper body (y=0.9), all skin boxes rendered. Toast shows "First person"/"Third person" on toggle. Control hints updated. Input flag follows the same read-and-clear pattern as jump/interact/reset.
- **Online fetch fix (`online.cpp`):** Replaced blocking `mbedtls_net_connect()` with manual non-blocking connect + `select()` with 15-second timeout. Uses `getaddrinfo` + `socket` + `connect(O_NONBLOCK)` + `select()` + `getsockopt(SO_ERROR)`, then sets socket back to blocking for mbedtls. Handshake iteration cap (~30 seconds) and read timeout (15 seconds) already in place. Fetch will now timeout and report an error instead of hanging forever in emulators or on networks where external HTTPS is unavailable.

### Build and test status

- Windows Switch build passes (`scripts/build-windows.ps1`).
- Eden startup check: client starts, catalog scans all content, hub presents first frame, online fetch starts (times out in short Eden sessions as expected).

### Next steps

1. User playtest of 1st/3rd person toggle in Eden or on Switch.
2. User playtest of skins in first and third person.

## 2026-12-17 - v0.5.2: player skins (.nxskin)

### User request

- Add a player skin system: cosmetic box models chosen on the You tab, drawn in first person in all modes, saved to sdmc:/switch/NX-spaces/skin.txt.
- Explain the model standard (hardcoded vs file format) and create a standard for player skins.

### Implementation

- **Skin format (`docs/FORMAT.md`, `skin.hpp/.cpp`, `tools/nxspaces/src/main.rs`):** `.nxskin` ZIP mirrors `.nxaddon` — max 2 MB archive, required `model.nxmodel` (1..32 `box` lines, same format/limits as add-ons, shared `MAX_MODEL_BOXES = 32`), optional `skin.ini` (`title` 48, `author` 40, `version` 20, `description` 320), optional square `icon.png` (1..2048, decoded/resized to 256, rounded corners). Bounds: local origin at feet center, +Y up, facing -Z, +X right; suggested x/z within ±0.75 m, y between -0.01 and 2.2 m. Eye height 1.62 m (`kSkinEyeHeight`); any box containing the eye point (margin 0.02) skipped in first-person render.
- **Catalog & UI (`catalog.hpp/.cpp`, `hub.hpp/.cpp`):** scans `romfs:/skins/*.nxskin` + `sdmc:/switch/NX-spaces/skins/*.nxskin` (max 32); skin cards in You tab after SD content, "Equipped" badge, A equips, footer includes skin count and `skinFailed` skip count, You tab count includes skins.
- **Persistence & runtime (`main.cpp`, `simulation.hpp/.cpp`, `renderer.cpp`):** `loadEquippedSkinName`/`saveEquippedSkinName` read/write `skin.txt`; `Simulation` constructor takes `const SkinDef*`; `publish()` emits rotated first-person skin boxes at feet, skipping eye-occluding boxes; renderer `kMaxDraws` and `kMaxTextures` (128 → 192) bumped; hub icons uploaded for activities, add-ons, and skins.
- **Rust tool (`tools/nxspaces/src/main.rs`):** added `pack-skin`, `validate-skin`, `new-skin` commands; shared `parse_box_model` validator with skin bounds enforcement (±0.75 x/z, -0.01..2.2 y); 4 new skin tests; total 10 tests pass.
- **Built-in skins:** `skins/default` (Explorer, 15 boxes) and `skins/scout` (Scout, 16 boxes) with `model.nxmodel`, `skin.ini`, `icon.png` (256x256), packed to `client/romfs/skins/*.nxskin`.
- **Version and docs:** bumped to 0.5.2 (Makefile, hub footer, startup log, online User-Agent). Updated `docs/FORMAT.md` (.nxskin standard, hub library/You updates, player body note), `README.md`, `docs/CREATE_A_GAME.md`, `JOURNEY.MD`, `TODO.md`. Output copied to `dist/NX-spaces-v0.5.2.nro` (sha256 `aaacc5b7a7e99ebebc821f5b022fd0c5105826fc9df52b1e024c20b57c6213dc`) and `dist/SHA256SUMS` updated.

### Build and test status

- Windows Switch build passes (`scripts/build-windows.ps1`); ROMFS includes the updated `maps/construct.nxmap` and two skins.
- `validate-map client/romfs/maps/construct.nxmap` -> OK, 78 boxes, 0 triggers.
- `validate-skin skins/default` -> OK, 15 boxes; `validate-skin skins/scout` -> OK, 16 boxes.
- Rust tests pass 10/10 (4 new skin tests added).
- Eden startup check for v0.5.2: log shows `NX-spaces client starting (v0.5.2)`, catalog found 1 activity, 1 map (`Construct`, 78 boxes), 4 add-ons, 2 skins, 7 hub icon textures uploaded, and `hub: first frame presented`. First-person skin rendering not visually driven in Eden yet.

### Next steps

1. User playtest of v0.5.2 in Eden or on Switch: first-person skin body visibility (arms/legs/feet when looking down), skin picker on You tab, equip persistence across restarts, add-on stacking/collision, green Construct floor.

## 2026-12-17 - v0.5.1: add-on physics/collision, green Construct floor

### User request

- v0.5.0 build works fine. Add-ons should have physics and collide with each other so they do not clip into each other.
- Make the floor in Construct green.

### Implementation

- **Add-on physics (`simulation.hpp/.cpp`):** replaced the vertical-only spawned add-on and movable entity updates with axis-separated AABB physics. Solid add-ons integrate gravity along Y, then X/Z, resolving against solid map boxes, movable map boxes, and other solid spawned add-ons. A new `depenetrateBody` pass pushes any remaining overlap out along the axis of least penetration (horizontal preferred on ties, so wall spawns pop out sideways), run up to 4 iterations in `resolveDynamicOverlaps`. Movable map boxes use the same body physics and collide with add-ons. Overlapping spawns stack or separate instead of clipping; stacked add-ons fall when the one below is grabbed/removed. Held objects keep their last free carry position instead of clipping if no free spot is found. Ghost add-ons (`solid=false`) still float and do not collide.
- **Construct floor (`client/romfs/maps/construct.nxmap`):** the 72x72 tiled yard ground is now green (`0.20 0.56 0.28`) and the warehouse floor is a lighter green (`0.25 0.62 0.34`). Box count remains 78.
- **Version and docs:** bumped to 0.5.1 (Makefile, hub footer, startup log, online User-Agent). Updated `README.md`, `docs/FORMAT.md`, `JOURNEY.MD`, and `TODO.md`. Output copied to `dist/NX-spaces-v0.5.1.nro` (2,212,451 bytes, sha256 `681b284bb91e91e934ad698a76f37827140cc6a4a02fb865ff1cf3b1790afbee`) and `dist/SHA256SUMS` updated.

### Build and test status

- Windows Switch build passes (`scripts/build-windows.ps1`); ROMFS includes the updated `maps/construct.nxmap`.
- `validate-map client/romfs/maps/construct.nxmap` -> OK, 78 boxes, 0 triggers.
- Rust tests previously passed 7/7; no Rust code changed in this follow-up.
- Eden startup check for v0.5.1: log shows `NX-spaces client starting (v0.5.1)`, catalog found 1 activity, 1 map (`Construct`, 78 boxes), 4 add-ons, 5 hub icon textures uploaded, and `hub: first frame presented`. Add-on stacking and the green floor were not visually driven in Eden yet.

### Next steps

1. User playtest of v0.5.1: spawn several add-ons in the same spot to see stacking/separating, drop add-ons on each other, check the green Construct floor, and confirm no clipping when carrying near objects.

## 2026-12-17 - v0.5.0: You tab downloads, online maps/add-ons, grab and move objects, bigger Construct

### User request

- The **You** tab should show downloaded activities and maps (SD content), while the other tabs show installed/downloaded content plus online content.
- Construct map objects should be holdable and movable.
- The Construct map should be bigger and less crowded.

### Implementation

- **Online catalog (`online.hpp/.cpp`):** generalized `RemoteGame` to kind-tagged `RemoteItem` (`Game`, `Map`, `Addon`). `index.json` now accepts optional `maps` and `addons` (or `add-ons`) lists alongside `games`; at least one list is required, each list takes up to 128 entries. Paths are checked per kind (`packs/*.nxgame`, `maps/*.nxmap`, `addons/*.nxaddon`). Downloads go to `sdmc:/switch/NX-spaces/games/<id>.nxgame` (32 MB max), `maps/<id>.nxmap` (2 MB max), or `addons/<id>.nxaddon` (2 MB max). Log lines include content kind and per-kind index counts. User-Agent is `NX-spaces/0.5.0`.
- **Hub tabs and You (`hub.hpp/.cpp`):** Activities, Maps, and Add-ons tabs now show installed content plus uninstalled online content of that kind with an Online tag and A = Download. Downloading rescans the library and focuses the new installed item in its tab via kind-aware `Hub::focusDownload`. The **You** tab lists SD-card content: SD activities, SD maps, and SD add-ons (activities now included); launching works for SD activities and maps. Header status summarizes new online activities/maps/add-ons, tab counts include online items on the three content tabs, and footer hints/notes/empty states cover online maps and add-ons. Hub version is now `v0.5.0`.
- **Grab, carry, and drop (`simulation.hpp/.cpp`, `main.cpp`):** Added `movable`/`held` flags and velocity to runtime map entities and spawned add-ons. In sandbox maps, **A** picks up the best movable target (spawned add-ons and map boxes with the `move` flag) in front of the camera within about 3.6 m, and **A** again drops it. A held object follows the look point in front of the camera, avoids clipping into the player, map boxes, and other solid add-ons by stepping the carry distance, and is excluded from player collision and gravity while held. Dropped objects keep their position and fall with gravity (`updateMovableEntities`, `updateSpawnedAddons`). Respawn, clear-all, and falling out of the map release held state safely; held add-ons/entities are recycled when removed. In activities **A** remains the Lua interact button, so nothing changes there. Snapshot/HUD expose `holding`; a small top-left hint shows when holding in maps, and boot logs list the new controls.
- **Construct map rewrite (`client/romfs/maps/construct.nxmap`, `catalog.cpp`):** expanded the yard from 48x48 to 72x72 and reduced the map from 92 boxes to 78 while keeping the concrete yard, half-built warehouse, stairs (0.25 steps), elevated platform, bridge, lamps, and open spawn space. Eight movable props are flagged `move`: two barriers and six loose crates. Spawn is now `[0, 0.02, 26]`. Updated Construct description.
- **Version and docs:** bumped to 0.5.0 (Makefile, hub footer, startup log, online User-Agent). Updated `docs/FORMAT.md` (tabs, online `index.json` maps/add-ons, `move` flag, carry rules), `README.md`, `docs/CREATE_A_GAME.md`, `TODO.md`, and this file. Output copied to `dist/NX-spaces-v0.5.0.nro` (2,212,451 bytes, sha256 `5a6888a55e24a9167081ec8a1db820b176235622885e5893ef2c0561e74d2835`) and `dist/SHA256SUMS` updated.

### Build and test status

- Windows Switch build passes (`scripts/build-windows.ps1`); ROMFS includes the new 78-box `maps/construct.nxmap` and four add-ons.
- `validate-map client/romfs/maps/construct.nxmap` -> OK, 78 boxes, 0 triggers, spawn `[0, 0.02, 26]`. `validate-addon addons/traffic_cone` -> OK. Rust tests pass 7/7.
- Eden startup check for v0.5.0: log shows `NX-spaces client starting (v0.5.0)`, catalog scan found 1 activity, 1 map (`Construct`, 78 boxes), 4 add-ons, 5 hub icon textures uploaded, and `hub: first frame presented`; online index fetch started. Interactive play, grabbing/carrying, and online map/add-on downloads were not driven in Eden yet.

### Next steps

1. User playtest of v0.5.0 in Eden or on Switch: grab/carry/drop map objects and spawned add-ons with A, new bigger Construct layout, You tab with SD activities/maps/add-ons, online placeholders/downloads for maps/add-ons when the content repo lists them.
2. Later: rotate/delete one held or spawned object, save spawned add-ons, `map.ini`, more built-in maps and add-ons.

## 2026-12-17 - v0.4.0: first-person view, Construct map, add-ons, spawn menu, four hub tabs

### Request from TODO.md

- First-person view in all modes with eye camera, no player body, pitch control, and a crosshair.
- `.nxaddon` add-on model packages with built-in demo add-ons.
- Standalone `.nxmap` maps with a built-in Construct map launched in sandbox mode.
- In-game spawn menu for maps with gravity, landing, and player collision for spawned add-ons.
- Hub tabs: Activities, Maps, Add-ons, You. Add-ons must stay off in activities.
- No Lua API for add-ons. Online catalog maps/add-ons are out of scope.

### Implementation

- **First-person view (`simulation.cpp`, `renderer.cpp`):** camera at the player's eye position (0.72 above player center), yaw and pitch from input, pitch clamped to about -1.45..+1.45 rad (positive pitch looks down). Removed the player body/head/face boxes from rendering. Added a small center crosshair to the in-game HUD overlay. Added grounded auto step-up (`kStepHeight = 0.26`) so the Construct map's 0.25-unit stairs are walkable. Walk/sprint controls unchanged. `Simulation` snapshot is now heap-allocated once in `main` and reset via `new Snapshot()` on launch.
- **Add-on format and loader (`addon.hpp/.cpp`):** `.nxaddon` ZIP with required `model.nxmodel` (max 2 MB, lines `box x y z sizeX sizeY sizeZ r g b`, local center coords, 1..32 boxes, positive sizes, 0..1 colors), optional `addon.ini` (max 8 KB; `title`, `author`, `version`, `description`, `solid`), optional square `icon.png` (max 4 MB, decoded, resized to 256x256, rounded corners). Whole archive capped at 2 MB. Missing icon uses a placeholder tile. Scans `romfs:/addons/*.nxaddon` then `sdmc:/switch/NX-spaces/addons/*.nxaddon`; up to 32 add-ons. Four demo add-ons with source folders in `addons/`: Traffic Cone, Crate, Oil Barrel, Work Lamp, packed into `client/romfs/addons/`.
- **Standalone maps (`catalog.cpp`, `map.cpp`):** scans `romfs:/maps/*.nxmap` then `sdmc:/switch/NX-spaces/maps/*.nxmap`; up to 32 maps. New built-in `client/romfs/maps/construct.nxmap` (92 boxes, 0 triggers, spawn `[0, 0.02, 18]`) with concrete yard, half-built warehouse, stairs, elevated walkways, pillars, barriers, crates, lamp posts, and open spawn space. Built-in Construct metadata lives in `catalog.cpp`; SD maps use the pretty file name. Maps launch in sandbox mode: no Lua script, add-ons and spawn menu enabled.
- **Spawn menu and add-on simulation (`simulation.cpp`, `main.cpp`, `hub.cpp`):** Y opens/closes the menu in maps; D-pad/left stick up/down selects; A spawns the selected add-on 2.6 m in front of camera yaw; B closes; X clears all. Solid add-ons spawn 0.15 above feet, fall with gravity, land on map boxes, collide as one AABB per add-on, and the player collides with and can stand on them. Ghost add-ons (`solid=false`) float at player center height and do not collide. Max 32 spawned add-ons per map. Spawn/clear requests go through `SharedState` under the simulation mutex and are consumed by the simulation thread. Snapshot carries a separate add-on render list (`MAX_SPAWNED_ADDONS = 32`, `MAX_ADDON_RENDER_BOXES = 1024`), so `MAX_ENTITIES = 256` is unchanged. Pressing Y in an activity shows "Add-ons are off in Activities". Menu shows title/author and spawned count.
- **Hub tabs (`hub.cpp`, `catalog.cpp`):** tabs are now **Activities**, **Maps**, **Add-ons**, **You** with per-tab counts and search filtering only the current tab. You lists SD maps and SD add-ons only (no activities) with an empty-state hint. Footer notes: Activities "Add-ons OFF in Activities"; Maps "Add-ons ON in Maps - press Y in a map for the spawn menu"; Add-ons "Add-ons are for Maps only - OFF in Activities". Hub icons for activities and add-ons upload together; renderer raised to 128 texture slots, 8192 descriptor memory, 1 MB command memory, `kMaxDraws = MAX_ENTITIES + MAX_ADDON_RENDER_BOXES + 8`. UI frame drawing factored into `Renderer::drawUiFrame`; `render(snap, overlay)` draws 3D then HUD overlay.
- **Rust tool (`tools/nxspaces/src/main.rs`):** added `pack-addon <dir> <out.nxaddon>`, `validate-addon <dir|file>`, and `validate-map <file.nxmap>`. Validation covers 32-box and size limits, known ini keys, boolean `solid`, square PNG, and map parsing. Two new add-on tests added; 7 tests pass.
- **Version and docs:** bumped to 0.4.0 (Makefile, hub footer, startup log, online User-Agent). Updated `docs/FORMAT.md` (add-on format, standalone maps, tabs, tool commands), `README.md`, `docs/CREATE_A_GAME.md`, `TODO.md`, and this file. Output copied to `dist/NX-spaces-v0.4.0.nro` with updated `dist/SHA256SUMS`.

### Build and test status

- Windows Switch build passes (`scripts/build-windows.ps1`); ROMFS image includes `maps/construct.nxmap` and the four `addons/*.nxaddon` files.
- Rust tests pass (7/7), and `validate-addon` / `validate-map` pass on the bundled demo content.
- Eden startup check for v0.4.0: log shows `NX-spaces client starting (v0.4.0)`, catalog scan found 1 activity, 1 map (`Construct`, 92 boxes), and 4 add-ons, renderer uploaded 5 hub icon textures, and the hub presented its first frame. Interactive first-person gameplay and spawn menu were not driven in Eden yet.

### Next steps

1. User playtest of v0.4.0 in Eden or on Switch: first-person look, Construct stairs and walkways, Y spawn menu, spawning/clearing, gravity landing, standing on add-ons, tabs, search, You tab, footer notes, and Y in an activity.
2. Rerun the GitHub Actions workflow on `main` so the cancelled macOS Rust job goes green (see TODO.md CI note). Do not push `.github/workflows/*` with the current PAT.
3. Later: pick up/move/rotate/delete one add-on, save spawned add-ons, `map.ini`, online maps/add-ons in the content repo, more built-in maps and add-ons.

## 2026-12-17 - v0.3.1: card and icon fixes, mbedtls online, public releases

### User feedback on v0.3.0 in Eden

- The build works and the new hub shows. The user reported three issues:
  - The selected card border has a cut on the left side near the icon.
  - The Base Sandbox icon shows white corners.
  - The online check does not work in Eden.
- The user also asked for public releases of the NRO builds and the game tool.

### Root causes and fixes

- **Cut card border:** the rounded-rectangle triangle fan in `hub.cpp` looped `i < n - 1`, so it skipped the closing triangle between the last ring point and the first. The left vertical edge was missing on every rounded rectangle. The loop now wraps with `(i + 1) % n`.
- **White icon corners:** `games/base_sandbox/activity.png` is an RGB image with white corner pixels. The client now applies an anti-aliased rounded-corner alpha mask to every pack icon after resize (`roundIconCorners`, radius 40 at 256x256). This fixes all packs without editing each PNG.
- **Online check in Eden:** the log showed `online: index failed: index download: SSL connect error`. The Eden log showed DNS resolution and socket creation worked, then the Switch SSL service failed during the handshake (`~ISslConnection: do_not_close_socket was changed after setting socket`). libcurl's Switch build uses the Switch SSL service. The client now uses mbedtls directly in userland with libnx sockets (`HttpsClient` in `online.cpp`), with a 15 s read timeout, Content-Length checks, and no certificate verification (no CA store bundled). libcurl is no longer linked. The Makefile links `-lmbedtls -lmbedx509 -lmbedcrypto -lz -lm -lnx`.
- Version bumped to 0.3.1 in the Makefile, footer, and User-Agent. Output: `dist/NX-spaces-v0.3.1.nro`.

### Releases

- Created public GitHub releases on `NX-spaces` for v0.1.0, v0.2.0, v0.2.1, v0.2.2, v0.3.0, and v0.3.1 with the NRO files and `base_sandbox.nxgame`. v0.3.1 also includes the `nxspaces` game tool binaries for Windows, Linux, and macOS.
- Created a content release on `NX-spaces-content` with `base_sandbox.nxgame`, `sky_steps.nxgame`, and `index.json`.

### Build status

- Local Switch NRO build passes with mbedtls. Not yet tested in Eden after the mbedtls switch.
- CI workflow unchanged; the devkitPro image includes `switch-mbedtls` with the other portlibs.

### Next steps

1. User test of v0.3.1 in Eden: card border, rounded icon corners, and the online check (Sky Steps should appear, then download and launch).
2. If online still fails, read the new `online:` error line in `log.txt` (it now includes the mbedtls error code and text).

## 2026-12-17 - v0.3.0: new UI, search, and online content repo

### User feedback and request

- User tested v0.2.2 in Eden and reported it works. The hub, font atlas, and icons now render in Eden.
- Next request: de-clutter the UI, make it prettier, stop using block fonts, add a game creation and submission guide, make a GitHub repository for user content with pull requests for games and maps, make the client check that repo for new games, and add search.

### UI

- Replaced Share Tech Mono (fixed cells) with Poppins Medium and SemiBold. `tools/gen_font_atlas.py` now builds a proportional 1024x448 atlas with four sizes: Small 16, Body 20, Label 25, Title 36. Every glyph has its own x/y offset, width, height, and advance.
- New hub drawing code: rounded rectangles built as triangle fans from the white patch, rounded pills, dark navy palette, coral accent, teal for online and status text. The header has the logo, Search pill, Check online pill, and a status line. Cards show a rounded icon tile or initial tile for online games, a source tag, title, author, version, and two-line description. The footer shows the selected game and one compact hint line.
- Search overlay: a scrim and a rounded panel with a search field and on-screen keyboard (A-Z, 0-9, Space, Delete, Done). D-pad moves, A types, B deletes, X clears, Y closes. Search filters installed and online games by title, author, description, and ID.
- Raised limits to 64 installed packs and 65 UI textures.

### Online catalog

- New `online` module on a worker thread with libcurl: fetches `index.json` from the content repository on startup and on X, parses it with a small JSON reader, shows online-only games with an Online tag, and downloads a selected pack with A to `sdmc:/switch/NX-spaces/games/<id>.nxgame` (`.part` file, then rename). The main thread rescans the catalog, re-uploads icons, and selects the new pack.
- The Makefile links `switch-curl`; link order is `-ldeko3d -lcurl -lminizip -lpng -lz -lm -lnx` so libnx resolves socket symbols used by libcurl. `socketInitializeDefault()` starts the network and `socketExit()` closes it on exit.
- HTTPS is encrypted but certificates are not verified, because the NRO has no CA store.
- Logs: `online:` lines for index refresh, JSON errors, download start/finish, and failures.

### Content repository

- Created public repo: <https://github.com/Bizzerowasnotavailable/NX-spaces-content>.
- Layout: `games/<id>/` with source files, `packs/<id>.nxgame` with the built pack, `index.json` for the client, `maps/` reserved for later, `scripts/update_index.py` (builds or checks `index.json`), `scripts/check_packs.py` (checks square PNG and byte-for-byte pack/source match), `CONTRIBUTING.md`, `.github/pull_request_template.md`, and `.github/workflows/validate.yml`.
- Validation workflow on every pull request and push: checks out the NX-spaces pack tool, runs `nxspaces validate games/<id>`, runs `scripts/check_packs.py`, and runs `scripts/update_index.py --check`.
- Seeded with Base Sandbox and a new small sample game, Sky Steps (`sky_steps`, 13 boxes, 1 trigger, about 7.5 KB), so the online list shows one game that is not installed. `index.json` and `packs/` were fetched from `raw.githubusercontent.com` and returned HTTP 200 with the expected sizes.
- Workflow files could not be pushed with git because the PAT lacks the workflow scope. They were added with the GitHub integration tool instead.

### Docs

- New [docs/CREATE_A_GAME.md](docs/CREATE_A_GAME.md): tools, group files, map, Lua, icon, validate/pack, test in Eden or Switch, and submit a pull request to the content repo.
- README updated for v0.3.0, new controls, online catalog and search, build dependency `switch-curl`, and Poppins license. FORMAT.md updated with the 64-pack limit, normal-case metadata display, and the `index.json` format.
- Version bumped to 0.3.0 in the Makefile and footer.

### Build status

- Local Switch NRO build passes with the new UI, font atlas, and `-lcurl`/`-lnx` order. Output: `dist/NX-spaces-v0.3.0.nro`.
- Content repo checks pass locally: `nxspaces validate`, `scripts/check_packs.py`, `scripts/update_index.py --check`.
- **v0.3.0 is not yet tested in Eden or on Switch hardware.**

### Next steps

1. User test of v0.3.0 in Eden: hub layout, proportional text, search keyboard, X online check, online Sky Steps card, A download, launch, and Minus return.
2. If online fails in Eden, read `log.txt` for `online:` lines and the curl error text.
3. Later: Maps and Add-ons tabs, TLS certificate verification, PC editor, content repo automation.

## 2026-12-17 - v0.2.2: fix font atlas rejection (Eden startup exit)

### Root cause found in the Eden log

- Read `%APPDATA%/eden/sdmc/switch/NX-spaces/log.txt` with user permission. The v0.2.0 and v0.2.1 logs ended with:
  - `renderer: could not load UI font: PNG must be square`
  - `renderer: could not create hub UI resources`
  - `renderer failed to start`
- The shared PNG decoder required square images because `activity.png` icons must be square. The UI font atlas is 320x220, so the font load always failed and the app exited before the hub. This was not a GPU crash.
- The v0.2.1 texture/descriptor rewrite was not the cause, but it is kept because it follows the proven RetroArch deko3d UI path and adds a cache barrier.

### Fix

- `decodePng` now decodes any PNG size up to 2048x2048. The square check moved to `loadGamePack`, which applies it only to `activity.png`.
- Version bumped to 0.2.2. Output: `dist/NX-spaces-v0.2.2.nro`.
- Build passes locally. Later tested in Eden by the user: it works.

## 2026-12-17 - v0.2.1: UI render crash fix for Eden

### Report

- The user tested v0.2.0 in the Eden emulator and reported a crash. No log was attached yet.

### What changed

- **Texture upload path rewritten.** v0.2.0 decoded PNGs and sent them through a staging buffer with `dkCmdBufCopyBufferToImage` into block-linear GPU images, and wrote image/sampler descriptors with `dkCmdBufPushData`. v0.2.1 uses small pitch-linear RGBA8 images in CPU-visible memory (`DkImageFlags_PitchLinear`), writes pixels and descriptors directly from the CPU, flushes the CPU cache, and invalidates the image and descriptor caches with `dkCmdBufBarrier(..., DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_Descriptors)` before the first UI draw. This matches the proven RetroArch deko3d UI texture path.
- **Per-range vertex buffer binds.** Each UI draw now binds its exact vertex slice and draws with `firstVertex = 0` instead of using `firstVertex` offsets.
- **Startup diagnostics.** Added log lines after UI pipeline setup and after the first hub and game frames, so `log.txt` shows where a crash happens.
- Version bumped to 0.2.1 (Makefile, hub header text, README, dist).

### Build status

- Switch client builds cleanly on Windows devkitA64.
- Output: `dist/NX-spaces-v0.2.1.nro`.
- **Not yet tested in Eden or on Switch hardware.**

### If it still crashes

- Ask for the last lines of `sdmc:/switch/NX-spaces/log.txt` and the Eden log. The last startup line shows whether the crash is in pack scan, renderer init, font upload, icon upload, first hub frame, or game launch.

## 2026-12-17 - v0.2.0: Content Hub (user content platform)

### User feedback that changed the plan

- After testing v0.1.0 on a real Switch, the user said the demo level looks fine but it is "a level rather than a platform to select stuff from". NX-spaces is a hub/platform for user generated content, not a single game.
- **Correction:** the client must boot into a **Content Hub** where users browse installed packs and launch them, not straight into the base level.

### Decisions

- **Hub first:** the client opens on the Content Hub. Tabs: `GAMES`, `MAPS`, `ADD-ONS`. Only Games works in v0.2.0; Maps and Add-ons are marked "coming later" and explain that the hub is ready for more content types.
- **Pack discovery:** the hub lists the bundled Base Sandbox pack first, then every `*.nxgame` in `sdmc:/switch/NX-spaces/games/`, sorted by file name. Up to 31 packs. Bad packs are skipped, counted on screen, and logged.
- **Cards:** each card shows the pack's `activity.png` icon, title, author, version, description, and a BUILT-IN or SD CARD badge. Icons are decoded with libpng and resized to 256x256 RGBA textures.
- **Optional `pack.ini`:** `title`, `author`, `version`, `description` as simple `key = value` lines. Keeps packs easy to make without a tool. Without it, the title comes from the file name.
- **Navigation:** D-pad or left stick moves the cursor with hold-repeat, L/R change page, ZL/ZR change tab, A launches, B backs out of a "coming later" tab, + exits. Minus now returns to the hub from a game; Plus exits to the hbmenu.
- **UI:** one 2D shader pair (`ui_vsh.glsl`, `ui_fsh.glsl`), one dynamic vertex buffer, the font atlas (Share Tech Mono, SIL OFL 1.1), and one texture slot per pack icon. Draw order: panels, icons, text. Premultiplied alpha blending. No new dependencies besides libpng (already in Switch portlibs).
- **Font:** fixed-cell atlas 320x220, 16x6 cells of 20x36, advance 16, printable ASCII 32..126, plus a white patch for solid rectangles. Generated by `tools/gen_font_atlas.py` from `assets/fonts/ShareTechMono-Regular.ttf`.

### What was built

- **Client**
  - New `png_decode` module: libpng simplified API decode and bilinear RGBA resize to 256x256.
  - `GamePack` now decodes and resizes `activity.png` into `iconRgba`, reads optional `pack.ini`, and fills title/author/version/description.
  - New `catalog` module: scans ROMFS base pack plus SD card `games/*.nxgame`, parses maps, counts boxes/triggers, logs failures.
  - New `hub` module: hub state, input navigation, and 2D draw list (header, tabs, 6 cards per page, footer details, coming-soon panels).
  - Renderer: added UI shader pair, 1 MB dynamic UI vertex buffer, descriptor memory, linear clamp sampler, font atlas texture slot 0, icon slots 1..N, texture upload by staging buffer and `dkCmdBufCopyBufferToImage`, and `renderHub()`.
  - `main.cpp` is now a Hub/Playing state machine: launch pack -> run simulation and world renderer -> Minus stops the simulation and returns to the hub. Selection is kept when returning.
  - Version bumped to 0.2.0 in the Makefile; links `-lpng`.
- **Base game**
  - Added `games/base_sandbox/pack.ini` (title, author, version, description). Repacked with the Rust tool into `client/romfs/games/base_sandbox.nxgame` and `dist/base_sandbox.nxgame`.
- **Rust tools**
  - Optional `pack.ini` support in `load_dir`, `validate_files`, `new` template, `validate`, and `info` output.
  - Validation checks keys, value limits, printable ASCII, and unknown keys.
  - Tests now 5/5 (added pack.ini accept/reject tests).
- **Font assets**
  - Downloaded Share Tech Mono TTF and OFL license to `assets/fonts/`.
  - Generated `client/romfs/fonts/ui_font.png` and `client/source/ui_font.hpp`; generator kept in `tools/gen_font_atlas.py`.

### Build status

- Rust: `cargo test` passes 5/5; `cargo build --release` succeeds; base pack validates with 4 entries and metadata.
- Switch client: builds cleanly on Windows devkitA64 with the new `-lpng` link and hub code.
- New output: `client/NX-spaces.nro` -> `dist/NX-spaces-v0.2.0.nro` (about 1.57 MB). Old `dist/NX-spaces-v0.1.0.nro` is kept for reference.
- GitHub Actions run 50013781786 passed all four jobs: Rust tools tests/builds on Ubuntu, Windows, and macOS, plus the Switch NRO build in the devkitPro container.
- **v0.1.0 was tested on a real Switch by the user and looked fine.**
- **v0.2.0 (hub build) is not yet tested on real Switch hardware.**

### Known risks to check on the v0.2.0 Switch test

- Does the hub open with the Base Sandbox card, icon, tabs, and footer text? Font atlas texture and premultiplied blending are new code paths.
- Does a launch (A) enter the base level, and does Minus return to the hub without a crash or frozen screen? The renderer switches between the UI pipeline and world pipeline in one queue.
- Does the font atlas show upright, correctly aligned glyphs? (Texture UV origin is top-left in deko3d, same as the atlas layout.)
- Does an SD card pack in `sdmc:/switch/NX-spaces/games/` show up with its icon and metadata? Try a second pack next to it.
- Check `log.txt` for catalog lines (`catalog: added ...`) and any skipped-pack reasons.
- Memory: icons are 256x256 RGBA each; 31 packs need about 8 MB for textures plus 8 MB staging during upload. Title override mode is still required.

### Next steps

1. User hardware test of v0.2.0: hub layout, launch with A, return with Minus, SD card pack listing, skipped-pack message.
2. Fix any hub issues from the hardware test and update this file.
3. Make more sample packs to show off the hub (for example a second small game with different icon, map, and Lua).
4. Start the PC SDK: a desktop app that edits `.nxmap` maps and Lua scripts, previews them, and calls the Rust packer.
5. Fill the Maps and Add-ons tabs when those content types have a format.
6. Expand the format: models/meshes, textures, audio, save data, and more Lua events.
7. Plan a GitHub-hosted catalog (index + releases) once packs and the SDK are stable. Keep the client single-player and offline-first.

## 2026-12-17 - Project start and v0.1.0 playtest build

### Decisions

- **Name:** NX-spaces.
- **Home:** personal GitHub account `Bizzerowasnotavailable`, repository `NX-spaces`. No organization is used.
- **Goal:** a single-player sandbox on Switch, similar in spirit to Garry's Mod / Roblox, with user-made maps, games, and add-ons. No online multiplayer. Content is local, so it works offline.
- **Switch client:** homebrew `.nro` built with devkitA64, libnx, and deko3d.
- **Performance:** deko3d rendering, one simulation thread plus the main render thread, 720p, no MSAA, vsync, and **stock Switch clocks**. Clocks are never modified.
- **Game format:** `.nxgame` is a ZIP with only three root files: `activity.png`, `map.nxmap`, `main.lua`. This keeps v1 easy to validate and pack.
- **Map format:** a small line-based text format made of axis-aligned boxes and trigger zones. It is simple to parse, diff, and generate from future editor tools.
- **Scripting:** real Lua 5.4.7 in a sandbox. Only base, table, string, math, utf8, and coroutine libraries are open. There is no file, OS, package, debug, `load`, or `require` access. Each callback has an instruction limit and the Lua state has a 24 MB memory limit.
- **Packing tools:** a Rust CLI with no external crates. It builds stored-method ZIP packs, validates PNG/map/Lua files, prints pack info, and creates new game templates. It runs on Windows, Linux, and macOS.
- **Safety:** the client does not run uploaded native code. Games are data plus sandboxed Lua.

### What was built

- **Client (`client/`)**
  - deko3d renderer: 1280x720 RGBA8 swapchain (2 buffers), Z24S8 depth, shared cube mesh, per-draw 256-byte uniform slices, directional + hemisphere lighting, tiled ground pattern, glowing boxes.
  - Third-person camera and blocky player (body, head, facing marker).
  - Fixed 120 Hz simulation thread: acceleration, jumping, gravity, axis-separated AABB collision, trigger enter/leave events, respawn on X.
  - Input thread (main loop): left stick move, right stick look, B jump, ZR sprint, A interact, X respawn, + exit.
  - Game pack loader using minizip: reads `activity.png`, `map.nxmap`, `main.lua`; checks PNG signature, IHDR, square size, max 2048, and IEND chunk.
  - Pack fallback order: SD `active.nxgame` -> SD `base_sandbox.nxgame` -> bundled ROMFS pack.
  - Logger: stdout plus `sdmc:/switch/NX-spaces/log.txt`, with timestamps and a 1 MB truncate limit. Logs FPS and sim state every 2 seconds.
  - Lua bindings: `game.log`, `print`, `player.*`, `world.*`, and callbacks `on_start`, `on_update`, `on_interact`, `on_enter_zone`, `on_leave_zone`.
- **Base game (`games/base_sandbox/`)**
  - 48x48 walled plaza with tiled ground, climbable tower, side platforms, crates, four corner obelisks, and an interactable lamp.
  - 12 gold collectible cubes placed around the map, including two that need a jump on the tower step.
  - Goal trigger on the tower top. With all coins collected, Lua shows a glowing green beacon and a new run can be started at the goal.
  - `activity.png` (512x512) generated for the base game.
- **Rust tools (`tools/nxspaces/`)**
  - `pack`, `validate`, `info`, `new`.
  - Unit tests for CRC32, ZIP roundtrip, validation, and duplicate names. All pass.
  - Base pack built at `client/romfs/games/base_sandbox.nxgame` (42 boxes, 1 trigger, 12 coins plus geometry).
- **Build automation**
  - `client/Makefile` builds shaders with `uam`, compiles Lua and client code, and links `NX-spaces.nro`.
  - `scripts/build-windows.ps1` builds on Windows with devkitPro at `C:\devkitPro`.
  - `scripts/build.sh` for Linux/macOS devkitPro installs.
  - GitHub Actions workflow builds the Rust tools on Windows, Linux, and macOS, and builds the NRO on Linux with the devkitPro container.

### Build status

- Rust: `cargo test` passes 3/3; `cargo build --release` succeeds; `nxspaces pack` and `info` succeed on the base game.
- Switch client: builds cleanly with devkitA64 GCC 16.1.0, libnx 4.12.0, deko3d, minizip, zlib, and Lua 5.4.7.
- Output: `client/NX-spaces.nro` and `dist/NX-spaces-v0.1.0.nro`, about 1.35 MB. Contains ROMFS game pack and compiled deko3d shaders. SHA-256 hashes are in `dist/SHA256SUMS`.
- GitHub Actions run 50010195799 passed all four jobs: Rust tools tests/builds on Ubuntu, Windows, and macOS, plus the Switch NRO build in the devkitPro container.
- **Not yet tested on real Switch hardware.** Emulator testing was not done either.

### Known risks to check on the first Switch test

- Whether the NRO starts in title override mode and deko3d initializes on the user's firmware. Applet (Album) mode may not have enough memory for deko3d; use title override by holding R while launching a game/app.
- Whether `unzOpen("romfs:/games/base_sandbox.nxgame")` works with minizip on hardware. If it does not, the log will show the pack load error and the client will exit; this is the first thing to check in `log.txt`.
- Whether the deko3d shader/uniform layout and depth state render the scene correctly (no upside-down view, no missing faces).
- Controls and camera feel: camera pitch direction, jump height versus 0.9-unit tower steps, and coin collection distances.
- Sim thread speed and logged FPS. Target is a steady 60 FPS at stock clocks.

### Next steps

1. User hardware test: launch, check `log.txt`, walk/jump, collect coins, toggle lamp, climb tower, enter goal.
2. Fix any issues found in the hardware test and update this file.
3. Add an in-client game browser using `activity.png` and multiple packs from `sdmc:/switch/NX-spaces/games/`. **(Done in v0.2.0 Content Hub.)**
4. Start the PC SDK: a desktop app that edits `.nxmap` maps and Lua scripts, previews them, and calls the Rust packer.
5. Expand the format: models/meshes, textures, audio, save data, and more Lua events.
6. Plan a GitHub-hosted catalog (index + releases) once packs and the SDK are stable. Keep the client single-player and offline-first.
