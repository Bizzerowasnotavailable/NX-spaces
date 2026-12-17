# NX-spaces

NX-spaces is a single-player content hub for Nintendo Switch homebrew. Users install **content packs** on the SD card, browse them on the Switch screen, and launch them. It runs offline. The hub is the main product; the base sandbox is one user-content pack that shows the format works.

A game pack is a `.nxgame` ZIP with a map, a PNG activity icon, sandboxed Lua logic, and optional `pack.ini` metadata. The first content tab is **Games**. **Maps** and **Add-ons** tabs are reserved for later.

- Repository: <https://github.com/Bizzerowasnotavailable/NX-spaces>
- Development log and roadmap: [JOURNEY.MD](JOURNEY.MD)
- Pack, map, and Lua reference: [docs/FORMAT.md](docs/FORMAT.md)

## Try the playtest build

The current hub build is `dist/NX-spaces-v0.2.2.nro`. The earlier `dist/NX-spaces-v0.1.0.nro` had no hub and booted straight into the base level. The v0.2.0 and v0.2.1 hub builds exited at startup in Eden because the PNG loader rejected the non-square UI font atlas. v0.2.2 fixes that check.

The v0.1.0 level was tested on a real Switch and ran fine. The v0.2.2 hub build is not yet tested on hardware; in Eden it has not yet been confirmed past startup.

### Install on a Switch

1. Put `NX-spaces-v0.2.2.nro` on the SD card as `sdmc:/switch/NX-spaces.nro`.
2. On the Switch, hold **R** while launching any installed game or app. Keep holding **R** until the homebrew menu opens. This is title override mode and gives the app enough memory for deko3d.
3. Launch **NX-spaces** from the homebrew menu.
4. The app opens on the Content Hub. Logs go to `sdmc:/switch/NX-spaces/log.txt` and stdout (visible with `nxlink`).

The client uses stock Switch clocks. It never changes CPU, GPU, or memory clocks.

### Content Hub controls

| Button | Action |
| --- | --- |
| D-pad or left stick | Move the card cursor |
| L / R | Previous / next page of games |
| ZL / ZR | Previous / next tab |
| A | Launch the selected game (or leave a "coming later" tab) |
| B | Back to Games tab from a "coming later" tab |
| + | Exit to the homebrew menu |

### Game controls

| Button | Action |
| --- | --- |
| Left stick | Move |
| Right stick | Look |
| B | Jump |
| ZR (hold) | Sprint |
| A | Interact (the lamp in the base game) |
| X | Respawn at the spawn point |
| Minus | Stop the game and return to the Content Hub |
| + | Exit to the homebrew menu |

### Base sandbox pack

Collect all 12 gold cubes. The green beacon then lights up on top of the tower. Climb the tower and step into the goal zone on top to start a new coin run. Press **A** near the lamp on the spawn plaza to toggle it.

### Install game packs

Put any number of `.nxgame` files in `sdmc:/switch/NX-spaces/games/`. The hub always lists the bundled Base Sandbox pack first, then SD card packs sorted by file name. Each pack card shows its `activity.png` icon, title, author, version, description, and source (built-in or SD card).

- Packs with a bad ZIP, PNG, map, or Lua file are skipped. The hub shows a count of skipped packs, and `log.txt` has the reason.
- Up to 31 packs are listed.
- `pack.ini` is optional. Without it, the hub makes a title from the file name, for example `my_cool_game.nxgame` becomes "My Cool Game". See [docs/FORMAT.md](docs/FORMAT.md).

## Repository layout

```
client/               Switch homebrew client (C++17, deko3d, libnx)
  source/             Hub UI, renderer, simulation, Lua sandbox, pack loader, PNG decode, logger
  romfs/games/        Bundled base_sandbox.nxgame
  romfs/fonts/        UI bitmap font atlas (Share Tech Mono, OFL 1.1)
games/base_sandbox/   Source of the base game (activity.png, map.nxmap, main.lua, pack.ini)
assets/fonts/         Original Share Tech Mono TTF and its OFL license
tools/nxspaces/       Rust pack/validate/info/new CLI (cross-platform, no crates)
tools/gen_font_atlas.py  Rebuilds the UI font atlas and metrics from the TTF
third_party/lua/      Lua 5.4.7 source (MIT)
docs/FORMAT.md        Pack, map, metadata and Lua format
scripts/              Helper build scripts
JOURNEY.MD            Progress, decisions, next steps
```

## Build the Switch client

Requirements: devkitPro with devkitA64, libnx, switch-tools, and the Switch portlibs (zlib, minizip, libpng). GNU make is required.

Linux and macOS:

```sh
export DEVKITPRO=/opt/devkitpro
./scripts/build.sh
```

Windows (PowerShell, devkitPro installed at `C:\devkitPro`):

```powershell
powershell -ExecutionPolicy Bypass -File scripts/build-windows.ps1
```

The output is `client/NX-spaces.nro`. The bundled game and font atlas are already committed, so a normal client build does not need Rust or Python.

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
nxspaces new my_game                         # create a template game folder (with pack.ini)
nxspaces validate games/base_sandbox         # check a folder
nxspaces validate pack.nxgame                # check a ZIP pack
nxspaces pack games/base_sandbox out.nxgame  # build a .nxgame ZIP
nxspaces info out.nxgame                     # list entries and checks
```

A `.nxgame` is a ZIP with these files at the root:

- `activity.png` - square PNG activity icon, up to 2048x2048
- `map.nxmap` - text map made of boxes and trigger zones
- `main.lua` - sandboxed Lua script for events and game logic
- `pack.ini` - optional `title`, `author`, `version`, and `description`

See [docs/FORMAT.md](docs/FORMAT.md) for the full reference.

## Performance and threading

- **deko3d** renderer at 1280x720, double-buffered swapchain, one depth buffer, no MSAA.
- **Two draw paths**: a 3D world shader for games, and a 2D UI shader pair for the hub. The hub uses one dynamic vertex buffer, the font atlas, and one texture per pack icon (decoded with libpng and resized to 256x256).
- **Two threads**: the main thread reads input and renders; a simulation thread runs fixed 120 Hz physics, collision, triggers, and Lua callbacks.
- The simulation publishes a snapshot under a mutex. Rendering copies the snapshot and never runs Lua or physics.
- One shared unit cube mesh and one shader pair draw all boxes. Each draw gets its own 256-byte uniform slice, so no per-frame buffer uploads are needed.
- The client uses **stock Switch clocks**. It does not call `clkrst` or change performance modes.
- Rendering waits for the previous frame in flight and presents with vsync, which limits the loop to the display refresh rate.

## Current limits

- The v0.2.2 hub build is not yet tested on real Switch hardware. v0.1.0 was tested and ran fine. v0.2.0 and v0.2.1 exited at startup in Eden; v0.2.2 fixes that.
- Only the **Games** tab works. **Maps** and **Add-ons** are shown as "coming later".
- Packs are local files. There is no in-app installer or downloader; copy `.nxgame` files to the SD card.
- No PC SDK or visual editor yet. Games are authored as text files and packed with the CLI.
- Maps are axis-aligned colored boxes and trigger zones. Models, textures, audio, and save data are not supported yet.
- No multiplayer or online features. The client does not use the network.

## License

MIT for the NX-spaces code. Lua 5.4.7 is included under its MIT license in `third_party/lua/`. The UI font is Share Tech Mono under the SIL Open Font License 1.1; see `assets/fonts/OFL.txt`.
