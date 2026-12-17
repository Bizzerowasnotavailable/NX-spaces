# NX-spaces Journey

This file records decisions, progress, test notes, and next steps for NX-spaces. Update it after each work session or hardware test.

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
