# NX-spaces TODO

Current state: **v0.5.2** built locally (`client/NX-spaces.nro`, copied to `dist/NX-spaces-v0.5.2.nro` with `dist/SHA256SUMS`).
The v0.4.0 base (first-person view, Construct map, add-ons, spawn menu, four hub tabs), the v0.5.0 follow-up (You tab downloaded activities/maps/add-ons, online maps/add-ons, grab/carry/drop objects, bigger less crowded Construct), and the v0.5.1 follow-up (add-on-to-add-on physics/collision, green Construct floor) are **implemented**. Changes are not committed or pushed yet.

## v0.5.2 work (implemented, not committed yet)

- [x] Player skin standard (`.nxskin`): box-model skins packed in ZIP files, a skin picker on the **You** tab, saved equipped skin, first-person player body, two built-in example skins (Explorer and Scout).
- [x] Build passes, `validate-map` passes, `validate-skin` passes, Eden startup check shows client starting (v0.5.2), catalog found 1 activity, Construct (78 boxes), 4 add-ons, 5 hub icon textures, and `hub: first frame presented`.
- [ ] User playtest of add-on stacking/collision and green floor (and skins in first person).

## Done and verified

- [x] Spawned solid add-ons use gravity plus axis-separated X/Y/Z AABB collision against map boxes, movable map boxes, and each other. Overlapping add-ons stack or get pushed apart via depenetration (`resolveDynamicOverlaps`, up to 4 passes) instead of clipping.
- [x] Movable map boxes (`move` flag) use the same body physics and collide with add-ons; ghost add-ons still float and do not collide.
- [x] Held objects keep their last free carry position if no free spot is found, so they cannot clip while carried.
- [x] Construct yard ground and warehouse floor changed to green (`0.20 0.56 0.28` and `0.25 0.62 0.34`); still 78 boxes.
- [x] Version bumped to 0.5.1 (Makefile, hub footer, startup log, online User-Agent); `README.md`, `docs/FORMAT.md`, `JOURNEY.MD`, `TODO.md` updated; `dist/NX-spaces-v0.5.1.nro` (2,212,451 bytes, sha256 `681b284bb91e91e934ad698a76f37827140cc6a4a02fb865ff1cf3b1790afbee`) and `dist/SHA256SUMS` updated.
- [x] Build passes, `validate-map` passes, Eden startup check shows v0.5.1 starts with Construct (78 boxes), 4 add-ons, and first hub frame.
- [ ] User playtest of add-on stacking/collision and green floor.

## Done and verified

- [x] NX-spaces client builds and runs on Switch hardware (v0.1.0).
- [x] Hub UI, search keyboard, and online catalog (v0.3.0, `a12bd10`).
- [x] Card border cut fixed: the rounded-rectangle triangle fan in `client/source/hub.cpp` now closes on the left edge.
- [x] White icon corners fixed: `roundIconCorners` masks every pack and add-on icon to rounded corners.
- [x] Online check fixed: `client/source/online.cpp` uses mbedtls over libnx sockets instead of libcurl, so it does not use Eden's SSL service.
- [x] v0.3.1 tested by the user in Eden: works fine, including the online check and releases.
- [x] Public releases published on `NX-spaces`: v0.1.0, v0.2.0, v0.2.1, v0.2.2, v0.3.0, v0.3.1. v0.3.1 is latest and has the NRO, `base_sandbox.nxgame`, `SHA256SUMS`, and the `nxspaces` tool for Windows, Linux, and macOS.
- [x] Content repo release `content-2026-12-17` published with `base_sandbox.nxgame`, `sky_steps.nxgame`, and `index.json`.

## v0.5.0 work (implemented, not committed yet)

1. **Online maps and add-ons**
   - [x] Generalized `RemoteGame` to kind-tagged `RemoteItem` (`Game`, `Map`, `Addon`).
   - [x] `index.json` accepts optional `maps` and `addons`/`add-ons` arrays plus `games`; at least one list required; up to 128 entries per list.
   - [x] Validate `packs/*.nxgame`, `maps/*.nxmap`, `addons/*.nxaddon` paths and IDs.
   - [x] Download saved to `sdmc:/switch/NX-spaces/games/<id>.nxgame` (32 MB), `maps/<id>.nxmap` (2 MB), `addons/<id>.nxaddon` (2 MB); logs kind and counts; User-Agent `NX-spaces/0.5.0`.
   - [x] Hub exposes online games/maps/add-ons; installed by matching local name/id hides the Online entry, and downloaded items appear in **You**.

2. **Hub tabs and You**
   - [x] Tabs remain **Activities**, **Maps**, **Add-ons**, **You**.
   - [x] Activities/Maps/Add-ons tabs show installed/downloaded content plus online content (Online tag, A = Download).
   - [x] **You** shows downloaded/SD content: SD activities, SD maps, and SD add-ons; empty-state hint when none.
   - [x] A launches SD activities and SD maps in You; add-on entries show details.
   - [x] `Hub::focusDownload` switches to the right tab and selects the newly installed item after download.
   - [x] Header status summarizes new online activities/maps/add-ons; tab counts include online items; footer hints/notes updated.
   - [x] Search filters the current tab only.

3. **Grab, carry, and drop (maps only)**
   - [x] `move` box flag parsed in client and accepted by `nxspaces validate-map`.
   - [x] In sandbox maps, A grabs the best movable map box (`move`) or spawned add-on in front of the camera within about 3.6 m; A again drops it.
   - [x] Held object follows the camera look point, avoids clipping into player/boxes/solid add-ons, and is excluded from player collision and gravity while held.
   - [x] Dropped objects fall with gravity and land on map boxes/spawned add-ons; movable map boxes reset if they fall out of the map.
   - [x] Respawn, clear-all, and add-on removal handle held state safely.
   - [x] HUD `holding` state and top-left hint; logs list the new controls.
   - [x] Activities unchanged: no add-ons, no movable objects, A = Lua interact.

4. **Construct map**
   - [x] Expanded yard from 48x48 to 72x72, reduced boxes from 92 to 78 for a bigger, less crowded feel.
   - [x] Kept warehouse, stairs (0.25 steps), elevated platform, bridge, lamps, and open spawn area; 8 movable props (2 barriers, 6 loose crates) flagged `move`.
   - [x] Spawn `[0, 0.02, 26]`; catalog description updated.

5. **Version, docs, and package**
   - [x] Version bumped to 0.5.0 (Makefile, hub footer, startup log, online User-Agent).
   - [x] `docs/FORMAT.md`, `README.md`, `docs/CREATE_A_GAME.md`, `JOURNEY.MD`, `TODO.md` updated.
   - [x] `dist/NX-spaces-v0.5.0.nro` (2,212,451 bytes, sha256 `5a6888a55e24a9167081ec8a1db820b176235622885e5893ef2c0561e74d2835`) and `dist/SHA256SUMS` updated.

## Prior v0.4.0 work (done)

- [x] First-person view in all modes: eye at player center + 0.72, no player body, pitch clamp about -1.45..+1.45, center crosshair, grounded auto step-up 0.26 m.
- [x] `.nxaddon` ZIP format (`model.nxmodel`, optional `addon.ini`, `icon.png`), up to 32 add-ons, four built-in demo add-ons, 3D render, AABB collision.
- [x] Standalone `.nxmap` loading, built-in Construct map, sandbox launch mode (no Lua, add-ons enabled).
- [x] Spawn menu in maps: Y open/close, up/down select, A spawn ~2.6 m ahead, B close, X clear, max 32 spawned add-ons, gravity landing, player collision, ghost add-ons float.
- [x] No add-ons in activities: mode rejects spawn/clear requests, no Lua API, Y toast "Add-ons are off in Activities".
- [x] Rust tool commands `pack-addon`, `validate-addon`, `validate-map` (7 tests pass).

## Rule: no add-ons in activities

The user said add-ons must not be usable inside activities because those are ready-made experiences and add-ons can lead to cheating.
- Enforced: map sandbox mode has `sandbox=true` (add-ons + spawn menu + moving objects); activity mode rejects all spawn/clear requests and shows "Add-ons are off in Activities" on Y.
- There is no Lua API for add-ons.

## Test notes for v0.5.1

- Windows Switch build passes; `validate-map client/romfs/maps/construct.nxmap` -> OK (78 boxes, spawn `[0, 0.02, 26]`).
- Eden startup check: log shows `NX-spaces client starting (v0.5.1)`, catalog found 1 activity, Construct (78 boxes), 4 add-ons, 5 hub icon textures, and `hub: first frame presented`.
- **Needs playtest:** spawning several add-ons in one spot to confirm stacking/separating without clipping, dropping add-ons on each other, carrying near obstacles without clipping, and the green Construct floor.

## Test notes for v0.5.0

- Local Switch build passes (`powershell.exe -NoProfile -ExecutionPolicy Bypass -File scripts/build-windows.ps1`); ROMFS includes the 78-box `maps/construct.nxmap` and the four `addons/*.nxaddon` files.
- Rust tests pass: `cargo +nightly-x86_64-pc-windows-gnu test --manifest-path tools/nxspaces/Cargo.toml` -> 7 passed.
- `validate-map client/romfs/maps/construct.nxmap` -> OK (78 boxes, 0 triggers, spawn `[0, 0.02, 26]`); `validate-addon addons/traffic_cone` -> OK.
- Eden startup check: log confirms `NX-spaces client starting (v0.5.0)`, catalog scan found 1 activity, 1 map (`Construct`, 78 boxes), 4 add-ons, 5 hub icon textures uploaded, `hub: first frame presented`; online index fetch started (not confirmed complete in the short check).
- **Still needs a user playtest:** grabbing/carrying/dropping map objects and spawned add-ons with A, new Construct layout, You tab with SD activities/maps/add-ons, online map/add-on entries after the content repo adds them, previous v0.4.0 controls/tabs.

## Next steps

1. User playtest of v0.5.1 in Eden and/or Switch hardware; fix anything found and update `JOURNEY.MD`.
2. Add sample online maps/add-ons to the content repo `index.json` if desired (client is ready for `maps` and `addons` lists).
3. Rerun the GitHub Actions workflow on `main` to get a green macOS Rust job (v0.3.1 run `50028057405` had macOS cancelled; not a code error).
4. Commit and push the v0.5.0 source, docs, maps/add-ons, and dist files. The PAT in git credentials has no `workflow` scope: do not `git push` changes to `.github/workflows/*`; use the GitHub integration if workflow edits are ever needed.
5. Publish a v0.5.0 GitHub release with `NX-spaces-v0.5.0.nro`, `base_sandbox.nxgame`, `SHA256SUMS`, and updated `nxspaces` tool binaries if desired.

## Later / optional

- [ ] Rotate or delete one held/spawned add-on or object.
- [ ] Save spawned add-ons or map selection between sessions.
- [ ] Optional `map.ini` metadata for SD maps and custom map icons.
- [ ] Proper 3D mesh/texture model format instead of box-part models.
- [ ] Lua hooks for maps and add-ons (place, remove, events) - but never in a way that lets activities spawn add-ons.
- [ ] More built-in maps and demo add-ons.
- [ ] PC SDK / visual editor.

## Constraints to keep

Offline-first single-player, no online multiplayer, stock clocks, deko3d, logs to `sdmc:/switch/NX-spaces/log.txt`, Rust tool with no external crates, user replies in brief simple English.
