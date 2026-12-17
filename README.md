# NX-spaces

NX-spaces is a single-player sandbox for Nintendo Switch homebrew. It runs offline and plays **game packs**: ZIP files with a map, a PNG activity icon, and sandboxed Lua game logic.

This first build is the Switch client plus the base sandbox game. A PC SDK is planned, not built yet.

- Repository: <https://github.com/Bizzerowasnotavailable/NX-spaces>
- Development log and roadmap: [JOURNEY.MD](JOURNEY.MD)
- Pack, map, and Lua reference: [docs/FORMAT.md](docs/FORMAT.md)

## Try the playtest build

A built NRO is in `dist/NX-spaces-v0.1.0.nro` (or build it yourself; see below). Hardware testing on a real Switch is still pending.

### Install on a Switch

1. Put `NX-spaces-v0.1.0.nro` on the SD card as `sdmc:/switch/NX-spaces.nro`.
2. On the Switch, hold **R** while launching any installed game or app. Keep holding **R** until the homebrew menu opens. This is title override mode and gives the app enough memory for deko3d.
3. Launch **NX-spaces** from the homebrew menu.
4. Logs are written to `sdmc:/switch/NX-spaces/log.txt` and to stdout (visible with `nxlink`).

The client uses stock Switch clocks. It never changes CPU, GPU, or memory clocks.

### Controls (base sandbox)

| Button | Action |
| --- | --- |
| Left stick | Move |
| Right stick | Look |
| B | Jump |
| ZR (hold) | Sprint |
| A | Interact with the lamp |
| X | Respawn at the spawn point |
| + | Exit to the homebrew menu |

### Base sandbox goal

Collect all 12 gold cubes. The green beacon then lights up on top of the tower. Climb the tower and step into the goal zone on top to start a new coin run. Press **A** near the lamp on the spawn plaza to toggle it.

### Use another game pack

Put a `.nxgame` file on the SD card at one of these paths:

- `sdmc:/switch/NX-spaces/games/active.nxgame` (loaded first if present)
- `sdmc:/switch/NX-spaces/games/base_sandbox.nxgame`
- Otherwise the bundled `romfs:/games/base_sandbox.nxgame` is used

If an SD pack is missing or invalid, the client logs the error and tries the next path, so the bundled base game always works.

## Repository layout

```
client/               Switch homebrew client (C++17, deko3d, libnx)
  source/             Renderer, simulation, Lua sandbox, ZIP pack loader, logger
  romfs/games/        Bundled base_sandbox.nxgame
games/base_sandbox/   Source of the base game (activity.png, map.nxmap, main.lua)
tools/nxspaces/       Rust pack/validate/info/new CLI (cross-platform, no crates)
third_party/lua/      Lua 5.4.7 source (MIT)
docs/FORMAT.md        Pack, map and Lua format
scripts/              Helper build scripts
JOURNEY.MD            Progress, decisions, next steps
```

## Build the Switch client

Requirements: devkitPro with devkitA64, libnx, switch-tools, and the Switch portlibs (zlib, minizip). GNU make is required.

Linux and macOS:

```sh
export DEVKITPRO=/opt/devkitpro
./scripts/build.sh
```

Windows (PowerShell, devkitPro installed at `C:\devkitPro`):

```powershell
powershell -ExecutionPolicy Bypass -File scripts/build-windows.ps1
```

The output is `client/NX-spaces.nro`. The bundled game is already committed at `client/romfs/games/base_sandbox.nxgame`, so a normal client build does not need Rust.

To rebuild the bundled pack after editing files in `games/base_sandbox/`:

```sh
cargo run --release --manifest-path tools/nxspaces/Cargo.toml -- pack games/base_sandbox client/romfs/games/base_sandbox.nxgame
make -C client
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
nxspaces new my_game                         # create a template game folder
nxspaces validate games/base_sandbox         # check a folder
nxspaces validate pack.nxgame                # check a ZIP pack
nxspaces pack games/base_sandbox out.nxgame  # build a .nxgame ZIP
nxspaces info out.nxgame                     # list entries and checks
```

A `.nxgame` is a ZIP with exactly these files at the root:

- `activity.png` - square PNG activity icon, up to 2048x2048
- `map.nxmap` - text map made of boxes and trigger zones
- `main.lua` - sandboxed Lua script for events and game logic

See [docs/FORMAT.md](docs/FORMAT.md) for the full reference.

## Performance and threading

- **deko3d** renderer at 1280x720, double-buffered swapchain, one depth buffer, no MSAA.
- **Two threads**: the main thread reads input and renders; a simulation thread runs fixed 120 Hz physics, collision, triggers, and Lua callbacks.
- The simulation publishes a snapshot under a mutex. Rendering copies the snapshot and never runs Lua or physics.
- One shared unit cube mesh and one shader pair draw all boxes. Each draw gets its own 256-byte uniform slice, so no per-frame buffer uploads are needed.
- The client uses **stock Switch clocks**. It does not call `clkrst` or change performance modes.
- Rendering waits for the previous frame in flight and presents with vsync, which limits the loop to the display refresh rate.

## Current limits

- No real-hardware test has been recorded yet. The first playtest checklist is in [JOURNEY.MD](JOURNEY.MD).
- One game pack is active at a time. There is no in-game pack browser yet.
- No PC SDK or visual editor yet. Games are authored as text files and packed with the CLI.
- Maps are axis-aligned colored boxes and trigger zones. Models, textures, audio, and save data are not supported yet.
- No multiplayer or online features. Packs are local files, and the client does not use the network.
- Activity icons are validated and read at load time, but are not drawn on screen yet.

## License

MIT for the NX-spaces code. Lua 5.4.7 is included under its MIT license in `third_party/lua/`.
