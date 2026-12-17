# NX-spaces Journey

This file records decisions, progress, test notes, and next steps for NX-spaces. Update it after each work session or hardware test.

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
3. Add an in-client game browser using `activity.png` and multiple packs from `sdmc:/switch/NX-spaces/games/`.
4. Start the PC SDK: a desktop app that edits `.nxmap` maps and Lua scripts, previews them, and calls the Rust packer.
5. Expand the format: models/meshes, textures, audio, save data, and more Lua events.
6. Plan a GitHub-hosted catalog (index + releases) once packs and the SDK are stable. Keep the client single-player and offline-first.
