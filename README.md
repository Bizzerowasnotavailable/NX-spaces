# NX-spaces

NX-spaces is a single-player content hub for Nintendo Switch homebrew. Users browse **content packs** on the Switch screen, launch installed games, search their library, and download new games from the community repository. It runs offline and syncs when the user asks.

A game pack is a `.nxgame` ZIP with a map, a square PNG icon, sandboxed Lua logic, and optional `pack.ini` metadata. The first content tab is **Games**. **Maps** and **Add-ons** tabs are reserved for later.

- Client repository: <https://github.com/Bizzerowasnotavailable/NX-spaces>
- Releases (NRO and game tool): <https://github.com/Bizzerowasnotavailable/NX-spaces/releases>
- Community content repository: <https://github.com/Bizzerowasnotavailable/NX-spaces-content>
- Guide: [Create and submit a game](docs/CREATE_A_GAME.md)
- Pack, map, and Lua reference: [docs/FORMAT.md](docs/FORMAT.md)
- Development log and roadmap: [JOURNEY.MD](JOURNEY.MD)

## Try the playtest build

The current build is `dist/NX-spaces-v0.3.1.nro`. The v0.3.0 hub build was tested in Eden: the new UI and search work there. Its online check failed in Eden because Eden's SSL service rejects the TLS handshake. v0.3.1 uses mbedtls directly, fixes the cut card border, and masks icon corners. It is not yet tested in Eden or on Switch hardware.

The v0.1.0 level was tested on a real Switch and ran fine.

### Install on a Switch

1. Put `NX-spaces-v0.3.1.nro` on the SD card as `sdmc:/switch/NX-spaces.nro`.
2. On the Switch, hold **R** while launching any installed game or app. Keep holding **R** until the homebrew menu opens. This is title override mode and gives the app enough memory for deko3d.
3. Launch **NX-spaces** from the homebrew menu.
4. The app opens on the Content Hub. Logs go to `sdmc:/switch/NX-spaces/log.txt` and stdout (visible with `nxlink`).

The client uses stock Switch clocks. It never changes CPU, GPU, or memory clocks.

### Content Hub controls

| Button | Action |
| --- | --- |
| D-pad or left stick | Move the card cursor |
| L / R | Previous / next page |
| ZL / ZR | Previous / next tab |
| A | Launch an installed game, or download an Online game |
| Y | Open the search keyboard (press again or pick Done to close it) |
| X | Check the content repository for new games |
| B | Delete a search character (keyboard open), clear the search, or back out of a "coming later" tab |
| + | Exit to the homebrew menu |

Search keyboard: D-pad moves between keys, **A** types, **B** deletes, **X** clears the query, **Y** closes the keyboard. The search stays active after the keyboard closes. Matching games include installed games and games listed online. Press **B** in the hub to clear it.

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

### Online catalog and search

- The client checks the content repository's [`index.json`](https://raw.githubusercontent.com/Bizzerowasnotavailable/NX-spaces-content/main/index.json) on startup and when the user presses **X**.
- Online games that are not installed show a colored placeholder tile with an **Online** tag.
- Press **A** on an Online game to download its `.nxgame` from the repository. The pack is saved to `sdmc:/switch/NX-spaces/games/<id>.nxgame`, and the hub scans it and shows its real icon. Progress and errors show in the header and in `log.txt`.
- The index and pack downloads use HTTPS. The client does not bundle a certificate store yet, so it does not verify certificates. Only use the official content repository.
- The network work runs on a worker thread. The hub stays responsive while it checks or downloads. Without a network connection, the hub still works with the installed games.
- Search matches text in the title, author, description, and ID of installed and online games. Search stays local; it does not send anything to a server.

### Base Sandbox pack

Collect all 12 gold cubes. The green beacon then lights up on top of the tower. Climb the tower and step into the goal zone on top to start a new coin run. Press **A** near the lamp on the spawn plaza to toggle it.

## Content packs and the community repo

- **Online:** open the hub and press **X**. New games are listed with an Online tag. Press **A** to download one.
- **By hand:** put any number of `.nxgame` files in `sdmc:/switch/NX-spaces/games/`. The hub lists the bundled Base Sandbox pack first, then SD card packs sorted by file name.
- The hub lists up to 64 installed packs. Each pack card shows its `activity.png` icon, title, author, version, description, and source (Built in, SD card, or Online).
- Packs with a bad ZIP, PNG, map, or Lua file are skipped. The hub shows a count of skipped packs, and `log.txt` has the reason.
- `pack.ini` is optional. Without it, the hub makes a title from the file name, for example `my_cool_game.nxgame` becomes "My Cool Game". See [docs/FORMAT.md](docs/FORMAT.md).

The community repository keeps the source of every published game in `games/<id>/`, the built pack in `packs/<id>.nxgame`, and the catalog in `index.json`. Anyone can submit a game with a pull request. A GitHub Actions check validates every submission. Read the full guide in [docs/CREATE_A_GAME.md](docs/CREATE_A_GAME.md) and the rules in [NX-spaces-content/CONTRIBUTING.md](https://github.com/Bizzerowasnotavailable/NX-spaces-content/blob/main/CONTRIBUTING.md).

## Repository layout

```
client/               Switch homebrew client (C++17, deko3d, libnx)
  source/             Hub UI, renderer, online catalog, simulation, Lua sandbox, pack loader, PNG decode, logger
  romfs/games/        Bundled base_sandbox.nxgame
  romfs/fonts/        UI bitmap font atlas (Poppins, OFL 1.1)
games/base_sandbox/   Source of the base game (activity.png, map.nxmap, main.lua, pack.ini)
assets/fonts/         Poppins TTF files (Medium, SemiBold) and the OFL license
tools/nxspaces/       Rust pack/validate/info/new CLI (cross-platform, no crates)
tools/gen_font_atlas.py  Rebuilds the UI font atlas and metrics from the Poppins TTFs
third_party/lua/      Lua 5.4.7 source (MIT)
docs/CREATE_A_GAME.md Guide for making and submitting a game
docs/FORMAT.md        Pack, map, metadata, Lua, and index.json format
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

The output is `client/NX-spaces.nro`. The bundled game and font atlas are already committed, so a normal client build does not need Rust or Python.

To rebuild the bundled pack after editing files in `games/base_sandbox/`:

```sh
cargo run --release --manifest-path tools/nxspaces/Cargo.toml -- pack games/base_sandbox client/romfs/games/base_sandbox.nxgame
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
```

See [docs/FORMAT.md](docs/FORMAT.md) for the full format reference.

## UI design

- **Font:** Poppins (SIL Open Font License 1.1) in Medium and SemiBold. The atlas has four proportional sizes: Small 16, Body 20, Label 25, and Title 36. Each glyph has its own position and advance, so the hub uses smooth proportional text instead of fixed-width blocks.
- **Layout:** dark navy background, rounded cards and pills drawn as triangle fans from one white texture patch, warm coral accent, muted teal for online and status text. Cards show an icon tile, source tag, title, author, version, and two-line description. The footer shows details for the selected game. Pack icon corners are rounded in the client with an alpha mask, so square PNGs do not show white corners.
- **Layers:** background shapes, pack icons, then text and overlays. Search opens an on-screen keyboard overlay in the front layer. No new shader work was needed for the rounded shapes.

## Performance and threading

- **deko3d** renderer at 1280x720, double-buffered swapchain, one depth buffer, no MSAA.
- **Two draw paths:** a 3D world shader for games, and a 2D UI shader pair for the hub. The hub uses one dynamic vertex buffer, the font atlas, and one texture per installed pack icon (decoded with libpng and resized to 256x256).
- **Simulation thread:** fixed 120 Hz physics, collision, triggers, and Lua callbacks. It publishes a snapshot under a mutex. Rendering copies the snapshot and never runs Lua or physics.
- **Online worker thread:** index download, JSON parsing, and pack downloads run on a separate thread with its own mutex-protected status. TLS runs in userland with mbedtls, so it does not use the Switch SSL service. The main thread polls it once per frame.
- One shared unit cube mesh and one shader pair draw all boxes. Each draw gets its own 256-byte uniform slice, so no per-frame buffer uploads are needed.
- The client uses **stock Switch clocks**. It does not call `clkrst` or change performance modes.
- Rendering waits for the previous frame in flight and presents with vsync, which limits the loop to the display refresh rate.

## Current limits

- The v0.3.1 build is not yet tested in Eden or on real Switch hardware. v0.3.0 was tested in Eden: the hub and search work, but the online check failed there. v0.2.2 was tested in Eden and works there; v0.1.0 ran fine on Switch hardware.
- Only the **Games** tab works. **Maps** and **Add-ons** are shown as "coming later". The content repo reserves `maps/` for later.
- Online downloads use HTTPS without certificate verification, because no CA store is bundled. There is no separate signature check.
- Search uses an on-screen keyboard with A-Z, 0-9, and space. There is no system keyboard integration.
- No PC SDK or visual editor yet. Games are authored as text files and packed with the CLI.
- Maps are axis-aligned colored boxes and trigger zones. Models, textures, audio, and save data are not supported yet.
- No multiplayer. Single-player only.

## License

MIT for the NX-spaces code. Lua 5.4.7 is included under its MIT license in `third_party/lua/`. The UI font is Poppins under the SIL Open Font License 1.1; see `assets/fonts/OFL.txt`.
