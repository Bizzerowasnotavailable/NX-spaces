use std::collections::{BTreeMap, BTreeSet};
use std::env;
use std::fs;
use std::path::Path;
use std::process::ExitCode;

const REQUIRED: [&str; 3] = ["activity.png", "map.nxmap", "main.lua"];
const OPTIONAL: [&str; 1] = ["pack.ini"];
const ADDON_REQUIRED: [&str; 1] = ["model.nxmodel"];
const ADDON_OPTIONAL: [&str; 2] = ["addon.ini", "icon.png"];
const SKIN_REQUIRED: [&str; 1] = ["model.nxmodel"];
const SKIN_OPTIONAL: [&str; 3] = ["skin.ini", "icon.png", "texture.png"];
const SKIN_TEXTURES: [&str; 16] = ["texture_0.png", "texture_1.png", "texture_2.png", "texture_3.png", "texture_4.png", "texture_5.png", "texture_6.png", "texture_7.png", "texture_8.png", "texture_9.png", "texture_10.png", "texture_11.png", "texture_12.png", "texture_13.png", "texture_14.png", "texture_15.png"];
const MAX_ENTITIES: usize = 256;
const MAX_NAME: usize = 31;
const MAX_PNG: usize = 4 * 1024 * 1024;
const MAX_MAP: usize = 2 * 1024 * 1024;
const MAX_LUA: usize = 2 * 1024 * 1024;
const MAX_INI: usize = 8 * 1024;
const MAX_ADDON_MODEL: usize = 2 * 1024 * 1024;
const MAX_ADDON_ARCHIVE: usize = 2 * 1024 * 1024;
const MAX_ADDON_BOXES: usize = 32;
const MAX_SKIN_MODEL: usize = 2 * 1024 * 1024;
const MAX_SKIN_ARCHIVE: usize = 2 * 1024 * 1024;
const MAX_SKIN_BOXES: usize = 32;
const SKIN_MAX_HORIZONTAL: f32 = 0.75;
const SKIN_MIN_Y: f32 = -0.01;
const SKIN_MAX_Y: f32 = 2.2;

fn main() -> ExitCode {
    let args: Vec<String> = env::args().skip(1).collect();
    if args.is_empty() {
        print_help();
        return ExitCode::SUCCESS;
    }
    let result = match args[0].as_str() {
        "pack" => cmd_pack(&args[1..]),
        "validate" => cmd_validate(&args[1..]),
        "info" => cmd_info(&args[1..]),
        "new" => cmd_new(&args[1..]),
        "pack-addon" => cmd_pack_addon(&args[1..]),
        "validate-addon" => cmd_validate_addon(&args[1..]),
        "pack-skin" => cmd_pack_skin(&args[1..]),
        "validate-skin" => cmd_validate_skin(&args[1..]),
        "new-skin" => cmd_new_skin(&args[1..]),
        "validate-map" => cmd_validate_map(&args[1..]),
        "help" | "-h" | "--help" => {
            print_help();
            Ok(())
        }
        other => Err(format!("unknown command: {other} (try: nxspaces help)")),
    };
    match result {
        Ok(()) => ExitCode::SUCCESS,
        Err(e) => {
            eprintln!("error: {e}");
            ExitCode::FAILURE
        }
    }
}

fn print_help() {
    println!(
        "nxspaces - NX-spaces game pack tools

USAGE:
  nxspaces pack <game-dir> <out.nxgame>     Build a .nxgame ZIP from a folder
  nxspaces validate <game-dir|pack.nxgame>  Check a game folder or pack
  nxspaces info <pack.nxgame>               Show pack contents and checks
  nxspaces new <dir>                        Create a new game template
  nxspaces pack-addon <dir> <out.nxaddon>   Build a .nxaddon ZIP from a folder
  nxspaces validate-addon <dir|file>        Check an add-on folder or file
  nxspaces pack-skin <dir> <out.nxskin>     Build a .nxskin ZIP from a folder
  nxspaces validate-skin <dir|file>         Check a player skin folder or file
  nxspaces new-skin <dir>                   Create a new player skin template
  nxspaces validate-map <file.nxmap>        Check a standalone map file
  nxspaces help                             Show this help

A game pack is a ZIP file with these files at the root:
  activity.png   square PNG icon, max 2048x2048
  map.nxmap      NX-spaces map text (see docs/FORMAT.md)
  main.lua       sandboxed Lua game logic
  pack.ini       optional title, author, version, description

An add-on pack is a ZIP file (max 2 MB) with:
  model.nxmodel  required, box list, max 32 boxes
  addon.ini      optional title, author, version, description, solid
  icon.png       optional square PNG icon, max 2048x2048

A player skin pack is a ZIP file (max 2 MB) with:
  model.nxmodel  required, box list, max 32 boxes, feet at origin, +Y up, facing -Z
  skin.ini       optional title, author, version, description
  icon.png       optional square PNG icon, max 2048x2048"
    );
}

fn cmd_pack(args: &[String]) -> Result<(), String> {
    if args.len() != 2 {
        return Err("usage: nxspaces pack <game-dir> <out.nxgame>".into());
    }
    let dir = Path::new(&args[0]);
    let out = Path::new(&args[1]);
    let files = load_dir(dir)?;
    let summary = validate_files(&files)?;
    let zip = build_zip(&files)?;

    if let Some(parent) = out.parent() {
        if !parent.as_os_str().is_empty() {
            fs::create_dir_all(parent).map_err(|e| format!("cannot create {}: {e}", parent.display()))?;
        }
    }
    let tmp = out.with_file_name(format!(
        "{}.tmp",
        out.file_name().and_then(|s| s.to_str()).unwrap_or("out.nxgame")
    ));
    fs::write(&tmp, &zip).map_err(|e| format!("cannot write {}: {e}", tmp.display()))?;
    if out.exists() {
        fs::remove_file(out).map_err(|e| format!("cannot replace {}: {e}", out.display()))?;
    }
    fs::rename(&tmp, out).map_err(|e| format!("cannot finish {}: {e}", out.display()))?;

    println!("packed {} ({} bytes, {} ZIP entries)", out.display(), zip.len(), files.len());
    println!(
        "icon {}x{}, {} boxes, {} triggers, spawn {:?}",
        summary.png_w, summary.png_h, summary.boxes, summary.triggers, summary.spawn
    );
    Ok(())
}

fn cmd_validate(args: &[String]) -> Result<(), String> {
    if args.len() != 1 {
        return Err("usage: nxspaces validate <game-dir|pack.nxgame>".into());
    }
    let path = Path::new(&args[0]);
    let files = if path.is_dir() {
        load_dir(path)?
    } else {
        let data = fs::read(path).map_err(|e| format!("cannot read {}: {e}", path.display()))?;
        read_zip(&data)?
    };
    let summary = validate_files(&files)?;
    println!("OK: {}", path.display());
    if let Some(title) = &summary.meta.title {
        println!("title: {title}");
    }
    println!(
        "icon {}x{}, {} boxes, {} triggers, spawn {:?}",
        summary.png_w, summary.png_h, summary.boxes, summary.triggers, summary.spawn
    );
    Ok(())
}

fn cmd_info(args: &[String]) -> Result<(), String> {
    if args.len() != 1 {
        return Err("usage: nxspaces info <pack.nxskin|pack.nxgame|pack.nxaddon>".into());
    }
    let path = Path::new(&args[0]);
    let data = fs::read(path).map_err(|e| format!("cannot read {}: {e}", path.display()))?;
    let files = read_zip(&data)?;
    println!("pack: {} ({} bytes)", path.display(), data.len());
    for (name, bytes) in &files {
        println!("  {name}: {} bytes", bytes.len());
    }
    let _summary = match validate_skin_files(&files) {
        Ok(s) => {
            println!("title: {}", s.meta.title.unwrap_or_default());
            println!("author: {}", s.meta.author.unwrap_or_default());
            println!("version: {}", s.meta.version.unwrap_or_default());
            println!("description: {}", s.meta.description.unwrap_or_default());
            println!("valid: {} boxes, icon {:?}", s.boxes, s.icon);
            return Ok(());
        }
        Err(_) => {}
    };
    let _summary = match validate_addon_files(&files) {
        Ok(s) => {
            println!("title: {}", s.meta.title.unwrap_or_default());
            println!("author: {}", s.meta.author.unwrap_or_default());
            println!("version: {}", s.meta.version.unwrap_or_default());
            println!("description: {}", s.meta.description.unwrap_or_default());
            println!("valid: {} boxes, {} solid, icon {:?}", s.boxes, s.solid, s.icon);
            return Ok(());
        }
        Err(_) => {}
    };
    let summary = validate_files(&files)?;
    if let Some(title) = &summary.meta.title {
        println!("title: {title}");
    }
    if let Some(author) = &summary.meta.author {
        println!("author: {author}");
    }
    if let Some(version) = &summary.meta.version {
        println!("version: {version}");
    }
    if let Some(description) = &summary.meta.description {
        println!("description: {description}");
    }
    println!(
        "valid: icon {}x{}, {} boxes, {} triggers, spawn {:?}",
        summary.png_w, summary.png_h, summary.boxes, summary.triggers, summary.spawn
    );
    Ok(())
}

fn cmd_new(args: &[String]) -> Result<(), String> {
    if args.len() != 1 {
        return Err("usage: nxspaces new <dir>".into());
    }
    let dir = Path::new(&args[0]);
    for name in REQUIRED.iter().chain(OPTIONAL.iter()) {
        if dir.join(name).exists() {
            return Err(format!("refusing to overwrite {}/{}", dir.display(), name));
        }
    }
    fs::create_dir_all(dir).map_err(|e| format!("cannot create {}: {e}", dir.display()))?;
    fs::write(dir.join("activity.png"), template_png()).map_err(|e| e.to_string())?;
    fs::write(dir.join("map.nxmap"), TEMPLATE_MAP).map_err(|e| e.to_string())?;
    fs::write(dir.join("main.lua"), TEMPLATE_LUA).map_err(|e| e.to_string())?;
    fs::write(dir.join("pack.ini"), TEMPLATE_INI).map_err(|e| e.to_string())?;
    let files = load_dir(dir)?;
    validate_files(&files)?;
    println!("new game template created in {}", dir.display());
    println!("next: nxspaces pack {} {}.nxgame", dir.display(), dir.display());
    Ok(())
}

fn cmd_pack_addon(args: &[String]) -> Result<(), String> {
    if args.len() != 2 {
        return Err("usage: nxspaces pack-addon <addon-dir> <out.nxaddon>".into());
    }
    let dir = Path::new(&args[0]);
    let out = Path::new(&args[1]);
    let files = load_addon_dir(dir)?;
    let summary = validate_addon_files(&files)?;
    let zip = build_zip(&files)?;
    if zip.len() > MAX_ADDON_ARCHIVE {
        return Err(format!(
            "add-on archive is too large ({} bytes; max 2 MB)",
            zip.len()
        ));
    }

    if let Some(parent) = out.parent() {
        if !parent.as_os_str().is_empty() {
            fs::create_dir_all(parent).map_err(|e| format!("cannot create {}: {e}", parent.display()))?;
        }
    }
    let tmp = out.with_file_name(format!(
        "{}.tmp",
        out.file_name().and_then(|s| s.to_str()).unwrap_or("out.nxaddon")
    ));
    fs::write(&tmp, &zip).map_err(|e| format!("cannot write {}: {e}", tmp.display()))?;
    if out.exists() {
        fs::remove_file(out).map_err(|e| format!("cannot replace {}: {e}", out.display()))?;
    }
    fs::rename(&tmp, out).map_err(|e| format!("cannot finish {}: {e}", out.display()))?;

    println!("packed {} ({} bytes, {} ZIP entries)", out.display(), zip.len(), files.len());
    println!(
        "icon {}, {} boxes, {}",
        summary
            .icon
            .map(|(w, h)| format!("{w}x{h}"))
            .unwrap_or_else(|| "placeholder".to_string()),
        summary.boxes,
        if summary.solid { "solid" } else { "ghost" }
    );
    Ok(())
}

fn cmd_validate_addon(args: &[String]) -> Result<(), String> {
    if args.len() != 1 {
        return Err("usage: nxspaces validate-addon <addon-dir|file.nxaddon>".into());
    }
    let path = Path::new(&args[0]);
    let files = if path.is_dir() {
        load_addon_dir(path)?
    } else {
        let data = fs::read(path).map_err(|e| format!("cannot read {}: {e}", path.display()))?;
        if data.len() > MAX_ADDON_ARCHIVE {
            return Err(format!("{} is too large (max 2 MB)", path.display()));
        }
        read_zip(&data)?
    };
    let summary = validate_addon_files(&files)?;
    println!("OK: {}", path.display());
    if let Some(title) = &summary.meta.title {
        println!("title: {title}");
    }
    if let Some(author) = &summary.meta.author {
        println!("author: {author}");
    }
    if let Some(version) = &summary.meta.version {
        println!("version: {version}");
    }
    if let Some(description) = &summary.meta.description {
        println!("description: {description}");
    }
    println!(
        "{} boxes, {}, icon {}",
        summary.boxes,
        if summary.solid { "solid" } else { "ghost" },
        summary
            .icon
            .map(|(w, h)| format!("{w}x{h}"))
            .unwrap_or_else(|| "placeholder".to_string())
    );
    Ok(())
}

fn cmd_pack_skin(args: &[String]) -> Result<(), String> {
    if args.len() != 2 {
        return Err("usage: nxspaces pack-skin <skin-dir> <out.nxskin>".into());
    }
    let dir = Path::new(&args[0]);
    let out = Path::new(&args[1]);
    let files = load_skin_dir(dir)?;
    let summary = validate_skin_files(&files)?;
    let zip = build_zip(&files)?;
    if zip.len() > MAX_SKIN_ARCHIVE {
        return Err(format!(
            "skin archive is too large ({} bytes; max 2 MB)",
            zip.len()
        ));
    }

    if let Some(parent) = out.parent() {
        if !parent.as_os_str().is_empty() {
            fs::create_dir_all(parent).map_err(|e| format!("cannot create {}: {e}", parent.display()))?;
        }
    }
    let tmp = out.with_file_name(format!(
        "{}.tmp",
        out.file_name().and_then(|s| s.to_str()).unwrap_or("out.nxskin")
    ));
    fs::write(&tmp, &zip).map_err(|e| format!("cannot write {}: {e}", tmp.display()))?;
    if out.exists() {
        fs::remove_file(out).map_err(|e| format!("cannot replace {}: {e}", out.display()))?;
    }
    fs::rename(&tmp, out).map_err(|e| format!("cannot finish {}: {e}", out.display()))?;

    println!("packed {} ({} bytes, {} ZIP entries)", out.display(), zip.len(), files.len());
    println!(
        "icon {}, {} boxes",
        summary
            .icon
            .map(|(w, h)| format!("{w}x{h}"))
            .unwrap_or_else(|| "placeholder".to_string()),
        summary.boxes
    );
    Ok(())
}

fn cmd_validate_skin(args: &[String]) -> Result<(), String> {
    if args.len() != 1 {
        return Err("usage: nxspaces validate-skin <skin-dir|file.nxskin>".into());
    }
    let path = Path::new(&args[0]);
    let files = if path.is_dir() {
        load_skin_dir(path)?
    } else {
        let data = fs::read(path).map_err(|e| format!("cannot read {}: {e}", path.display()))?;
        if data.len() > MAX_SKIN_ARCHIVE {
            return Err(format!("{} is too large (max 2 MB)", path.display()));
        }
        read_zip(&data)?
    };
    let summary = validate_skin_files(&files)?;
    println!("OK: {}", path.display());
    if let Some(title) = &summary.meta.title {
        println!("title: {title}");
    }
    if let Some(author) = &summary.meta.author {
        println!("author: {author}");
    }
    if let Some(version) = &summary.meta.version {
        println!("version: {version}");
    }
    if let Some(description) = &summary.meta.description {
        println!("description: {description}");
    }
    println!(
        "{} boxes, icon {}",
        summary.boxes,
        summary
            .icon
            .map(|(w, h)| format!("{w}x{h}"))
            .unwrap_or_else(|| "placeholder".to_string())
    );
    Ok(())
}

fn cmd_new_skin(args: &[String]) -> Result<(), String> {
    if args.len() != 1 {
        return Err("usage: nxspaces new-skin <dir>".into());
    }
    let dir = Path::new(&args[0]);
    for name in SKIN_REQUIRED.iter().chain(SKIN_OPTIONAL.iter()) {
        if dir.join(name).exists() {
            return Err(format!("refusing to overwrite {}/{}", dir.display(), name));
        }
    }
    fs::create_dir_all(dir).map_err(|e| format!("cannot create {}: {e}", dir.display()))?;
    fs::write(dir.join("model.nxmodel"), TEMPLATE_SKIN_MODEL).map_err(|e| e.to_string())?;
    fs::write(dir.join("skin.ini"), TEMPLATE_SKIN_INI).map_err(|e| e.to_string())?;
    fs::write(dir.join("icon.png"), template_png()).map_err(|e| e.to_string())?;
    let files = load_skin_dir(dir)?;
    validate_skin_files(&files)?;
    println!("new skin template created in {}", dir.display());
    println!("next: nxspaces pack-skin {} {}.nxskin", dir.display(), dir.display());
    Ok(())
}

fn cmd_validate_map(args: &[String]) -> Result<(), String> {
    if args.len() != 1 {
        return Err("usage: nxspaces validate-map <file.nxmap>".into());
    }
    let path = Path::new(&args[0]);
    let data = fs::read(path).map_err(|e| format!("cannot read {}: {e}", path.display()))?;
    if data.len() > MAX_MAP {
        return Err(format!("{} is too large (max 2 MB)", path.display()));
    }
    let (boxes, triggers, spawn) = validate_map(&data)?;
    println!("OK: {}", path.display());
    println!("{boxes} boxes, {triggers} triggers, spawn {spawn:?}");
    Ok(())
}

// ---------------------------------------------------------------------------
// Loading and validation
// ---------------------------------------------------------------------------

fn load_addon_dir(dir: &Path) -> Result<BTreeMap<String, Vec<u8>>, String> {
    if !dir.is_dir() {
        return Err(format!("not a folder: {}", dir.display()));
    }
    let mut files = BTreeMap::new();
    for name in ADDON_REQUIRED {
        let path = dir.join(name);
        let data = fs::read(&path).map_err(|e| format!("cannot read {}: {e}", path.display()))?;
        files.insert(name.to_string(), data);
    }
    for name in ADDON_OPTIONAL {
        let path = dir.join(name);
        if path.exists() {
            let data = fs::read(&path).map_err(|e| format!("cannot read {}: {e}", path.display()))?;
            files.insert(name.to_string(), data);
        }
    }
    Ok(files)
}

fn load_skin_dir(dir: &Path) -> Result<BTreeMap<String, Vec<u8>>, String> {
    if !dir.is_dir() {
        return Err(format!("not a folder: {}", dir.display()));
    }
    let mut files = BTreeMap::new();
    for name in SKIN_REQUIRED {
        let path = dir.join(name);
        let data = fs::read(&path).map_err(|e| format!("cannot read {}: {e}", path.display()))?;
        files.insert(name.to_string(), data);
    }
    for name in SKIN_OPTIONAL {
        let path = dir.join(name);
        if path.exists() {
            let data = fs::read(&path).map_err(|e| format!("cannot read {}: {e}", path.display()))?;
            files.insert(name.to_string(), data);
        }
    }
    for name in &SKIN_TEXTURES {
        let path = dir.join(name);
        if path.exists() {
            let data = fs::read(&path).map_err(|e| format!("cannot read {}: {e}", path.display()))?;
            files.insert(name.to_string(), data);
        }
    }
    Ok(files)
}

#[derive(Debug, Default)]
struct PackMeta {
    title: Option<String>,
    author: Option<String>,
    version: Option<String>,
    description: Option<String>,
}

#[derive(Debug)]
struct Summary {
    png_w: u32,
    png_h: u32,
    boxes: usize,
    triggers: usize,
    spawn: Option<[f32; 3]>,
    meta: PackMeta,
}

fn load_dir(dir: &Path) -> Result<BTreeMap<String, Vec<u8>>, String> {
    if !dir.is_dir() {
        return Err(format!("not a folder: {}", dir.display()));
    }
    let mut files = BTreeMap::new();
    for name in REQUIRED {
        let path = dir.join(name);
        let data = fs::read(&path).map_err(|e| format!("cannot read {}: {e}", path.display()))?;
        files.insert(name.to_string(), data);
    }
    for name in OPTIONAL {
        let path = dir.join(name);
        if path.exists() {
            let data = fs::read(&path).map_err(|e| format!("cannot read {}: {e}", path.display()))?;
            files.insert(name.to_string(), data);
        }
    }
    Ok(files)
}

fn validate_files(files: &BTreeMap<String, Vec<u8>>) -> Result<Summary, String> {
    for name in REQUIRED {
        if !files.contains_key(name) {
            return Err(format!("missing required file: {name}"));
        }
    }
    for name in files.keys() {
        if !REQUIRED.contains(&name.as_str()) && !OPTIONAL.contains(&name.as_str()) {
            return Err(format!("unexpected file in pack: {name}"));
        }
    }

    let png = &files["activity.png"];
    let map = &files["map.nxmap"];
    let lua = &files["main.lua"];
    if png.len() > MAX_PNG {
        return Err("activity.png is too large (max 4 MB)".into());
    }
    if map.len() > MAX_MAP {
        return Err("map.nxmap is too large (max 2 MB)".into());
    }
    if lua.len() > MAX_LUA {
        return Err("main.lua is too large (max 2 MB)".into());
    }

    let (png_w, png_h) = validate_png(png)?;
    let (boxes, triggers, spawn) = validate_map(map)?;
    validate_lua(lua)?;
    let meta = match files.get("pack.ini") {
        Some(ini) => validate_ini(ini)?,
        None => PackMeta::default(),
    };
    Ok(Summary {
        png_w,
        png_h,
        boxes,
        triggers,
        spawn,
        meta,
    })
}

fn validate_ini(data: &[u8]) -> Result<PackMeta, String> {
    if data.len() > MAX_INI {
        return Err("pack.ini is too large (max 8 KB)".into());
    }
    if data.contains(&0) {
        return Err("pack.ini contains NUL bytes".into());
    }
    let text = std::str::from_utf8(data).map_err(|_| "pack.ini is not valid UTF-8 text".to_string())?;
    let mut meta = PackMeta::default();
    for (idx, raw) in text.lines().enumerate() {
        let line_no = idx + 1;
        let line = raw.trim();
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        let (key_raw, value_raw) = line
            .split_once('=')
            .ok_or_else(|| format!("pack.ini line {line_no}: expected key = value"))?;
        let key = key_raw.trim().to_ascii_lowercase();
        let value = value_raw.trim();
        if key.is_empty() {
            return Err(format!("pack.ini line {line_no}: empty key"));
        }
        if !value.bytes().all(|b| (32..=126).contains(&b)) {
            return Err(format!("pack.ini line {line_no}: value must use printable ASCII characters"));
        }
        let limit = match key.as_str() {
            "title" => 48,
            "author" => 40,
            "version" => 20,
            "description" => 320,
            other => {
                return Err(format!(
                    "pack.ini line {line_no}: unknown key '{other}' (use title, author, version, description)"
                ))
            }
        };
        if value.chars().count() > limit {
            return Err(format!("pack.ini line {line_no}: {key} is too long (max {limit} characters)"));
        }
        let stored = if value.is_empty() { None } else { Some(value.to_string()) };
        match key.as_str() {
            "title" => meta.title = stored,
            "author" => meta.author = stored,
            "version" => meta.version = stored,
            "description" => meta.description = stored,
            _ => unreachable!(),
        }
    }
    Ok(meta)
}

fn be_u32(b: &[u8], off: usize) -> u32 {
    u32::from_be_bytes([b[off], b[off + 1], b[off + 2], b[off + 3]])
}

fn validate_png(data: &[u8]) -> Result<(u32, u32), String> {
    validate_png_named(data, "activity.png")
}

fn validate_png_named(data: &[u8], label: &str) -> Result<(u32, u32), String> {
    const SIG: [u8; 8] = [0x89, b'P', b'N', b'G', 0x0D, 0x0A, 0x1A, 0x0A];
    if data.len() < 33 {
        return Err(format!("{label} is too small to be a PNG"));
    }
    if data[..8] != SIG {
        return Err(format!("{label} does not start with a PNG signature"));
    }

    let mut pos = 8usize;
    let mut width = 0u32;
    let mut height = 0u32;
    let mut seen_ihdr = false;
    let mut seen_iend = false;
    while pos + 12 <= data.len() {
        let len = be_u32(data, pos) as usize;
        let kind = &data[pos + 4..pos + 8];
        let data_start = pos + 8;
        let data_end = data_start
            .checked_add(len)
            .ok_or_else(|| format!("{label} chunk length overflow"))?;
        let chunk_end = data_end
            .checked_add(4)
            .ok_or_else(|| format!("{label} chunk length overflow"))?;
        if chunk_end > data.len() {
            return Err(format!("{label} has a truncated chunk"));
        }
        let expected_crc = be_u32(data, data_end);
        let actual_crc = crc32(&data[pos + 4..data_end]);
        if expected_crc != actual_crc {
            return Err(format!("{label} has a bad CRC in chunk at byte {pos}"));
        }
        if kind == b"IHDR" {
            if seen_ihdr || len != 13 {
                return Err(format!("{label} has an invalid IHDR chunk"));
            }
            seen_ihdr = true;
            width = be_u32(data, data_start);
            height = be_u32(data, data_start + 4);
        } else if kind == b"IEND" {
            seen_iend = true;
            break;
        }
        pos = chunk_end;
    }
    if !seen_ihdr {
        return Err(format!("{label} has no IHDR chunk"));
    }
    if !seen_iend {
        return Err(format!("{label} is incomplete (no IEND chunk)"));
    }
    if width == 0 || height == 0 || width > 2048 || height > 2048 {
        return Err(format!("{label} dimensions must be between 1x1 and 2048x2048"));
    }
    if width != height {
        return Err(format!("{label} must be square"));
    }
    Ok((width, height))
}

#[derive(Debug, Default)]
struct AddonMeta {
    title: Option<String>,
    author: Option<String>,
    version: Option<String>,
    description: Option<String>,
    solid: Option<bool>,
}

#[derive(Debug)]
struct AddonSummary {
    boxes: usize,
    solid: bool,
    icon: Option<(u32, u32)>,
    meta: AddonMeta,
}

// Parses a .nxmodel box list and returns (box count, [min_x, min_y, min_z, max_x, max_y, max_z]).
fn parse_box_model(data: &[u8], max_size: usize, max_boxes: usize) -> Result<(usize, [f32; 6]), String> {
    if data.is_empty() {
        return Err("model.nxmodel is empty".into());
    }
    if data.len() > max_size {
        return Err("model.nxmodel is too large (max 2 MB)".into());
    }
    if data.contains(&0) {
        return Err("model.nxmodel contains NUL bytes".into());
    }
    let text = std::str::from_utf8(data).map_err(|_| "model.nxmodel is not valid UTF-8 text".to_string())?;
    let mut boxes = 0usize;
    let mut mn = [f32::INFINITY; 3];
    let mut mx = [f32::NEG_INFINITY; 3];
    for (idx, raw) in text.lines().enumerate() {
        let line_no = idx + 1;
        let line = raw.trim_end_matches('\r').trim();
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        let tok: Vec<&str> = line.split_whitespace().collect();
        if tok[0] != "box" {
            return Err(format!("model line {line_no}: unknown command: {}", tok[0]));
        }
        if tok.len() != 10 && tok.len() != 11 {
            return Err(format!("model line {line_no}: box needs x y z sx sy sz r g b [textureIndex]"));
        }
        if boxes >= max_boxes {
            return Err(format!(
                "model line {line_no}: too many boxes (max {max_boxes})"
            ));
        }
        let mut vals = [0.0f32; 10];
        let mut i = 1usize;
        while i <= 9 {
            let raw_v = tok[i];
            let v: f32 = raw_v
                .parse()
                .map_err(|_| format!("model line {line_no}: value {i} is not a number: {raw_v}"))?;
            if !v.is_finite() {
                return Err(format!("model line {line_no}: value {i} must be finite"));
            }
            vals[i - 1] = v;
            i += 1;
        }
        // Optional 10th value: textureIndex (0 = no texture, N>=1 = texture N-1).
        if tok.len() == 11 {
            let raw_v = tok[10];
            let v: i32 = raw_v
                .parse()
                .map_err(|_| format!("model line {line_no}: value 10 is not an integer: {raw_v}"))?;
            if v < 0 {
                return Err(format!("model line {line_no}: textureIndex must be >= 0"));
            }
            vals[9] = v as f32;
        }
        // Sizes are values 4..6 (x, y, z sizes) and must be positive.
        for j in 3..6 {
            if vals[j] <= 0.0 {
                return Err(format!("model line {line_no}: box sizes must be positive"));
            }
        }
        // Colors are values 7..9 and must be in 0..1.
        for j in 6..9 {
            if !(0.0..=1.0).contains(&vals[j]) {
                return Err(format!("model line {line_no}: colors must be 0..1"));
            }
        }
        for axis in 0..3 {
            let half = vals[axis + 3] * 0.5;
            let lo = vals[axis] - half;
            let hi = vals[axis] + half;
            if lo < mn[axis] {
                mn[axis] = lo;
            }
            if hi > mx[axis] {
                mx[axis] = hi;
            }
        }
        boxes += 1;
    }
    if boxes == 0 {
        return Err("model.nxmodel has no boxes".into());
    }
    Ok((boxes, [mn[0], mn[1], mn[2], mx[0], mx[1], mx[2]]))
}

fn validate_addon_model(data: &[u8]) -> Result<usize, String> {
    let (boxes, _) = parse_box_model(data, MAX_ADDON_MODEL, MAX_ADDON_BOXES)?;
    Ok(boxes)
}

fn validate_skin_model(data: &[u8]) -> Result<usize, String> {
    let (boxes, b) = parse_box_model(data, MAX_SKIN_MODEL, MAX_SKIN_BOXES)?;
    if b[0] < -SKIN_MAX_HORIZONTAL
        || b[3] > SKIN_MAX_HORIZONTAL
        || b[2] < -SKIN_MAX_HORIZONTAL
        || b[5] > SKIN_MAX_HORIZONTAL
        || b[1] < SKIN_MIN_Y
        || b[4] > SKIN_MAX_Y
    {
        return Err(
            "model.nxmodel: skin bounds must stay within x/z -0.75..0.75 and y -0.01..2.2".into(),
        );
    }
    Ok(boxes)
}

fn validate_addon_ini(data: &[u8]) -> Result<AddonMeta, String> {
    if data.len() > MAX_INI {
        return Err("addon.ini is too large (max 8 KB)".into());
    }
    if data.contains(&0) {
        return Err("addon.ini contains NUL bytes".into());
    }
    let text = std::str::from_utf8(data).map_err(|_| "addon.ini is not valid UTF-8 text".to_string())?;
    let mut meta = AddonMeta::default();
    for (idx, raw) in text.lines().enumerate() {
        let line_no = idx + 1;
        let line = raw.trim();
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        let (key_raw, value_raw) = line
            .split_once('=')
            .ok_or_else(|| format!("addon.ini line {line_no}: expected key = value"))?;
        let key = key_raw.trim().to_ascii_lowercase();
        let value = value_raw.trim();
        if key.is_empty() {
            return Err(format!("addon.ini line {line_no}: empty key"));
        }
        if !value.bytes().all(|b| (32..=126).contains(&b)) {
            return Err(format!("addon.ini line {line_no}: value must use printable ASCII characters"));
        }
        if key == "solid" {
            let v = value.to_ascii_lowercase();
            meta.solid = match v.as_str() {
                "true" | "1" | "yes" | "on" => Some(true),
                "false" | "0" | "no" | "off" => Some(false),
                _ => return Err(format!("addon.ini line {line_no}: solid must be true or false")),
            };
            continue;
        }
        let limit = match key.as_str() {
            "title" => 48,
            "author" => 40,
            "version" => 20,
            "description" => 320,
            other => {
                return Err(format!(
                    "addon.ini line {line_no}: unknown key '{other}' (use title, author, version, description, solid)"
                ))
            }
        };
        if value.chars().count() > limit {
            return Err(format!("addon.ini line {line_no}: {key} is too long (max {limit} characters)"));
        }
        let stored = if value.is_empty() { None } else { Some(value.to_string()) };
        match key.as_str() {
            "title" => meta.title = stored,
            "author" => meta.author = stored,
            "version" => meta.version = stored,
            "description" => meta.description = stored,
            _ => unreachable!(),
        }
    }
    Ok(meta)
}

fn validate_addon_files(files: &BTreeMap<String, Vec<u8>>) -> Result<AddonSummary, String> {
    for name in ADDON_REQUIRED {
        if !files.contains_key(name) {
            return Err(format!("missing required file: {name}"));
        }
    }
    for name in files.keys() {
        if !ADDON_REQUIRED.contains(&name.as_str()) && !ADDON_OPTIONAL.contains(&name.as_str()) {
            return Err(format!("unexpected file in add-on: {name}"));
        }
    }

    let model = &files["model.nxmodel"];
    let boxes = validate_addon_model(model)?;
    let meta = match files.get("addon.ini") {
        Some(ini) => validate_addon_ini(ini)?,
        None => AddonMeta::default(),
    };
    let icon = match files.get("icon.png") {
        Some(png) => {
            if png.len() > MAX_PNG {
                return Err("icon.png is too large (max 4 MB)".into());
            }
            Some(validate_png_named(png, "icon.png")?)
        }
        None => None,
    };
    let solid = meta.solid.unwrap_or(true);
    Ok(AddonSummary {
        boxes,
        solid,
        icon,
        meta,
    })
}

fn validate_skin_ini(data: &[u8]) -> Result<PackMeta, String> {
    if data.len() > MAX_INI {
        return Err("skin.ini is too large (max 8 KB)".into());
    }
    if data.contains(&0) {
        return Err("skin.ini contains NUL bytes".into());
    }
    let text = std::str::from_utf8(data).map_err(|_| "skin.ini is not valid UTF-8 text".to_string())?;
    let mut meta = PackMeta::default();
    for (idx, raw) in text.lines().enumerate() {
        let line_no = idx + 1;
        let line = raw.trim();
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        let (key_raw, value_raw) = line
            .split_once('=')
            .ok_or_else(|| format!("skin.ini line {line_no}: expected key = value"))?;
        let key = key_raw.trim().to_ascii_lowercase();
        let value = value_raw.trim();
        if key.is_empty() {
            return Err(format!("skin.ini line {line_no}: empty key"));
        }
        if !value.bytes().all(|b| (32..=126).contains(&b)) {
            return Err(format!("skin.ini line {line_no}: value must use printable ASCII characters"));
        }
        let limit = match key.as_str() {
            "title" => 48,
            "author" => 40,
            "version" => 20,
            "description" => 320,
            other => {
                return Err(format!(
                    "skin.ini line {line_no}: unknown key '{other}' (use title, author, version, description)"
                ))
            }
        };
        if value.chars().count() > limit {
            return Err(format!("skin.ini line {line_no}: {key} is too long (max {limit} characters)"));
        }
        let stored = if value.is_empty() { None } else { Some(value.to_string()) };
        match key.as_str() {
            "title" => meta.title = stored,
            "author" => meta.author = stored,
            "version" => meta.version = stored,
            "description" => meta.description = stored,
            _ => unreachable!(),
        }
    }
    Ok(meta)
}

#[derive(Debug)]
struct SkinSummary {
    boxes: usize,
    icon: Option<(u32, u32)>,
    meta: PackMeta,
}

fn validate_skin_files(files: &BTreeMap<String, Vec<u8>>) -> Result<SkinSummary, String> {
    for name in SKIN_REQUIRED {
        if !files.contains_key(name) {
            return Err(format!("missing required file: {name}"));
        }
    }
    for name in files.keys() {
        if !SKIN_REQUIRED.contains(&name.as_str()) && !SKIN_OPTIONAL.contains(&name.as_str()) && !SKIN_TEXTURES.contains(&name.as_str()) {
            return Err(format!("unexpected file in skin: {name}"));
        }
    }

    let model = &files["model.nxmodel"];
    let boxes = validate_skin_model(model)?;
    let meta = match files.get("skin.ini") {
        Some(ini) => validate_skin_ini(ini)?,
        None => PackMeta::default(),
    };
    let icon = match files.get("icon.png") {
        Some(png) => {
            if png.len() > MAX_PNG {
                return Err("icon.png is too large (max 4 MB)".into());
            }
            Some(validate_png_named(png, "icon.png")?)
        }
                    None => None,
    };
    if let Some(png) = files.get("texture.png") {
        if png.len() > MAX_PNG {
            return Err("texture.png is too large (max 4 MB)".into());
        }
        validate_png_named(png, "texture.png")?;
    }
    for name in &SKIN_TEXTURES {
        if let Some(png) = files.get(*name) {
            if png.len() > MAX_PNG {
                return Err(format!("{name} is too large (max 4 MB)").into());
            }
            validate_png_named(png, name)?;
        }
    }
    Ok(SkinSummary { boxes, icon, meta })
}

fn validate_lua(data: &[u8]) -> Result<(), String> {
    if data.is_empty() {
        return Err("main.lua is empty".into());
    }
    if data.contains(&0) {
        return Err("main.lua contains NUL bytes".into());
    }
    std::str::from_utf8(data).map_err(|_| "main.lua is not valid UTF-8 text".to_string())?;
    Ok(())
}

fn parse_f32(tok: &str, line: usize, what: &str) -> Result<f32, String> {
    let v: f32 = tok
        .parse()
        .map_err(|_| format!("map line {line}: {what} is not a number: {tok}"))?;
    if !v.is_finite() {
        return Err(format!("map line {line}: {what} must be finite"));
    }
    Ok(v)
}

fn validate_map(data: &[u8]) -> Result<(usize, usize, Option<[f32; 3]>), String> {
    let text = std::str::from_utf8(data).map_err(|_| "map.nxmap is not valid UTF-8 text".to_string())?;
    let mut names: BTreeSet<String> = BTreeSet::new();
    let mut boxes = 0usize;
    let mut triggers = 0usize;
    let mut spawn: Option<[f32; 3]> = None;

    for (idx, raw) in text.lines().enumerate() {
        let line_no = idx + 1;
        let line = raw.trim_end_matches('\r').trim();
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        let tok: Vec<&str> = line.split_whitespace().collect();
        match tok[0] {
            "sky" => {
                if tok.len() != 4 {
                    return Err(format!("map line {line_no}: sky needs r g b"));
                }
                for (i, t) in tok[1..].iter().enumerate() {
                    let v = parse_f32(t, line_no, "sky color")?;
                    if !(0.0..=1.0).contains(&v) {
                        return Err(format!("map line {line_no}: sky color {i} must be 0..1"));
                    }
                }
            }
            "spawn" => {
                if tok.len() != 4 && tok.len() != 5 {
                    return Err(format!("map line {line_no}: spawn needs x y z [yaw]"));
                }
                let x = parse_f32(tok[1], line_no, "spawn x")?;
                let y = parse_f32(tok[2], line_no, "spawn y")?;
                let z = parse_f32(tok[3], line_no, "spawn z")?;
                if tok.len() == 5 {
                    parse_f32(tok[4], line_no, "spawn yaw")?;
                }
                spawn = Some([x, y, z]);
            }
            "box" => {
                if tok.len() < 11 {
                    return Err(format!(
                        "map line {line_no}: box needs name x y z sx sy sz r g b [flags]"
                    ));
                }
                if boxes + triggers >= MAX_ENTITIES {
                    return Err(format!("map line {line_no}: too many entities (max {MAX_ENTITIES})"));
                }
                let name = tok[1];
                if name.len() > MAX_NAME {
                    return Err(format!("map line {line_no}: entity name is too long (max {MAX_NAME})"));
                }
                if !names.insert(name.to_string()) {
                    return Err(format!("map line {line_no}: duplicate entity name: {name}"));
                }
                for i in 2..=10 {
                    parse_f32(tok[i], line_no, "box value")?;
                }
                for i in 5..=7 {
                    let v = parse_f32(tok[i], line_no, "box size")?;
                    if v <= 0.0 {
                        return Err(format!("map line {line_no}: box sizes must be positive"));
                    }
                }
                for (i, flag) in tok[11..].iter().enumerate() {
                    match *flag {
                        "solid" | "ghost" | "spin" | "bob" | "hidden" | "tiles" | "glow" | "use" | "move" => {}
                        _ => {
                            return Err(format!(
                                "map line {line_no}: unknown box flag at position {}: {flag}",
                                i + 1
                            ))
                        }
                    }
                }
                boxes += 1;
            }
            "trigger" => {
                if tok.len() != 8 {
                    return Err(format!("map line {line_no}: trigger needs name x y z sx sy sz"));
                }
                if boxes + triggers >= MAX_ENTITIES {
                    return Err(format!("map line {line_no}: too many entities (max {MAX_ENTITIES})"));
                }
                let name = tok[1];
                if name.len() > MAX_NAME {
                    return Err(format!("map line {line_no}: entity name is too long (max {MAX_NAME})"));
                }
                if !names.insert(name.to_string()) {
                    return Err(format!("map line {line_no}: duplicate entity name: {name}"));
                }
                for i in 2..=4 {
                    parse_f32(tok[i], line_no, "trigger position")?;
                }
                for i in 5..=7 {
                    let v = parse_f32(tok[i], line_no, "trigger size")?;
                    if v <= 0.0 {
                        return Err(format!("map line {line_no}: trigger sizes must be positive"));
                    }
                }
                triggers += 1;
            }
            other => return Err(format!("map line {line_no}: unknown command: {other}")),
        }
    }

    if spawn.is_none() {
        return Err("map has no spawn line".into());
    }
    if boxes + triggers == 0 {
        return Err("map has no entities".into());
    }
    Ok((boxes, triggers, spawn))
}

// ---------------------------------------------------------------------------
// ZIP (stored method only, enough for NX-spaces packs and no dependencies)
// ---------------------------------------------------------------------------

fn crc32(data: &[u8]) -> u32 {
    let mut crc = 0xFFFF_FFFFu32;
    for &b in data {
        crc ^= b as u32;
        for _ in 0..8 {
            if (crc & 1) != 0 {
                crc = (crc >> 1) ^ 0xEDB8_8320;
            } else {
                crc >>= 1;
            }
        }
    }
    !crc
}

fn push_u16(out: &mut Vec<u8>, v: u16) {
    out.extend_from_slice(&v.to_le_bytes());
}

fn push_u32(out: &mut Vec<u8>, v: u32) {
    out.extend_from_slice(&v.to_le_bytes());
}

fn build_zip(files: &BTreeMap<String, Vec<u8>>) -> Result<Vec<u8>, String> {
    if files.len() > u16::MAX as usize {
        return Err("too many files for a ZIP pack".into());
    }
    // Fixed DOS timestamp: 2024-01-01 00:00:00, for reproducible packs.
    let dos_time: u16 = 0;
    let dos_date: u16 = ((2024 - 1980) << 9) | (1 << 5) | 1;

    let mut out: Vec<u8> = Vec::new();
    let mut central: Vec<u8> = Vec::new();

    for (name, data) in files {
        if data.len() > u32::MAX as usize || out.len() > u32::MAX as usize {
            return Err("file is too large for a ZIP pack (max 4 GB)".into());
        }
        let name_bytes = name.as_bytes();
        if name_bytes.len() > u16::MAX as usize {
            return Err("file name is too long".into());
        }
        let crc = crc32(data);
        let size = data.len() as u32;
        let local_offset = out.len() as u32;

        // Local file header.
        push_u32(&mut out, 0x0403_4B50);
        push_u16(&mut out, 20); // version needed
        push_u16(&mut out, 0); // flags
        push_u16(&mut out, 0); // method: stored
        push_u16(&mut out, dos_time);
        push_u16(&mut out, dos_date);
        push_u32(&mut out, crc);
        push_u32(&mut out, size);
        push_u32(&mut out, size);
        push_u16(&mut out, name_bytes.len() as u16);
        push_u16(&mut out, 0); // extra length
        out.extend_from_slice(name_bytes);
        out.extend_from_slice(data);

        // Central directory header.
        push_u32(&mut central, 0x0201_4B50);
        push_u16(&mut central, 20); // version made by
        push_u16(&mut central, 20); // version needed
        push_u16(&mut central, 0); // flags
        push_u16(&mut central, 0); // method: stored
        push_u16(&mut central, dos_time);
        push_u16(&mut central, dos_date);
        push_u32(&mut central, crc);
        push_u32(&mut central, size);
        push_u32(&mut central, size);
        push_u16(&mut central, name_bytes.len() as u16);
        push_u16(&mut central, 0); // extra length
        push_u16(&mut central, 0); // comment length
        push_u16(&mut central, 0); // disk number
        push_u16(&mut central, 0); // internal attributes
        push_u32(&mut central, 0); // external attributes
        push_u32(&mut central, local_offset);
        central.extend_from_slice(name_bytes);
    }

    if out.len() > u32::MAX as usize {
        return Err("pack is too large for a ZIP archive".into());
    }
    let central_offset = out.len() as u32;
    let central_size = central.len() as u32;
    out.extend_from_slice(&central);

    // End of central directory.
    push_u32(&mut out, 0x0605_4B50);
    push_u16(&mut out, 0); // disk number
    push_u16(&mut out, 0); // central directory start disk
    push_u16(&mut out, files.len() as u16);
    push_u16(&mut out, files.len() as u16);
    push_u32(&mut out, central_size);
    push_u32(&mut out, central_offset);
    push_u16(&mut out, 0); // comment length
    Ok(out)
}

fn read_u16(data: &[u8], off: usize) -> Result<u16, String> {
    let end = off.checked_add(2).ok_or_else(|| "ZIP offset overflow".to_string())?;
    let bytes = data.get(off..end).ok_or_else(|| "truncated ZIP data".to_string())?;
    Ok(u16::from_le_bytes([bytes[0], bytes[1]]))
}

fn read_u32(data: &[u8], off: usize) -> Result<u32, String> {
    let end = off.checked_add(4).ok_or_else(|| "ZIP offset overflow".to_string())?;
    let bytes = data.get(off..end).ok_or_else(|| "truncated ZIP data".to_string())?;
    Ok(u32::from_le_bytes([bytes[0], bytes[1], bytes[2], bytes[3]]))
}

fn read_slice<'a>(data: &'a [u8], off: usize, len: usize) -> Result<&'a [u8], String> {
    let end = off.checked_add(len).ok_or_else(|| "ZIP offset overflow".to_string())?;
    data.get(off..end).ok_or_else(|| "truncated ZIP data".to_string())
}

fn read_zip(data: &[u8]) -> Result<BTreeMap<String, Vec<u8>>, String> {
    if data.len() < 22 {
        return Err("not a ZIP file (too small)".into());
    }
    let eocd_min = data.len().saturating_sub(22 + 65535);
    let mut eocd: Option<usize> = None;
    let mut i = data.len() - 22;
    loop {
        if data[i..i + 4] == [0x50, 0x4B, 0x05, 0x06] {
            let comment_len = read_u16(data, i + 20)? as usize;
            if i + 22 + comment_len == data.len() {
                eocd = Some(i);
                break;
            }
        }
        if i == eocd_min {
            break;
        }
        i -= 1;
    }
    let eocd = eocd.ok_or_else(|| "not a ZIP file (no end record)".to_string())?;
    let count = read_u16(data, eocd + 10)? as usize;
    let cd_size = read_u32(data, eocd + 12)? as usize;
    let cd_off = read_u32(data, eocd + 16)? as usize;

    let mut files = BTreeMap::new();
    let mut pos = cd_off;
    for _ in 0..count {
        if read_u32(data, pos)? != 0x0201_4B50 {
            return Err("bad ZIP central directory".into());
        }
        let method = read_u16(data, pos + 10)?;
        let crc = read_u32(data, pos + 16)?;
        let comp_size = read_u32(data, pos + 20)? as usize;
        let uncomp_size = read_u32(data, pos + 24)? as usize;
        let name_len = read_u16(data, pos + 28)? as usize;
        let extra_len = read_u16(data, pos + 30)? as usize;
        let comment_len = read_u16(data, pos + 32)? as usize;
        let local_off = read_u32(data, pos + 42)? as usize;
        let name_bytes = read_slice(data, pos + 46, name_len)?;
        let name = String::from_utf8(name_bytes.to_vec()).map_err(|_| "ZIP file name is not UTF-8".to_string())?;
        if method != 0 {
            return Err(format!("ZIP entry '{name}' is compressed; this tool reads stored packs only"));
        }
        if comp_size != uncomp_size {
            return Err(format!("ZIP entry '{name}' has inconsistent sizes"));
        }

        if read_u32(data, local_off)? != 0x0403_4B50 {
            return Err(format!("bad local header for '{name}'"));
        }
        let l_name_len = read_u16(data, local_off + 26)? as usize;
        let l_extra_len = read_u16(data, local_off + 28)? as usize;
        let data_start = local_off + 30 + l_name_len + l_extra_len;
        let payload = read_slice(data, data_start, comp_size)?;
        let actual_crc = crc32(payload);
        if actual_crc != crc || payload.len() != uncomp_size {
            return Err(format!("ZIP entry '{name}' failed its CRC/size check"));
        }
        files.insert(name, payload.to_vec());
        pos += 46 + name_len + extra_len + comment_len;
    }

    if pos > data.len() || cd_off + cd_size > data.len() {
        return Err("ZIP central directory is out of bounds".into());
    }
    Ok(files)
}

// ---------------------------------------------------------------------------
// Template game and a tiny PNG generator for `nxspaces new`
// ---------------------------------------------------------------------------

fn template_png() -> Vec<u8> {
    const W: u32 = 64;
    const H: u32 = 64;
    let mut raw: Vec<u8> = Vec::with_capacity(((W * 3 + 1) * H) as usize);
    for y in 0..H {
        raw.push(0); // filter type: None
        for x in 0..W {
            let (r, g, b) = if (20..44).contains(&x) && (20..44).contains(&y) {
                (240u8, 150u8, 60u8)
            } else {
                (
                    24 + (x * 2) as u8,
                    68 + (y * 2) as u8,
                    120 + ((x + y) / 2) as u8,
                )
            };
            raw.extend_from_slice(&[r, g, b]);
        }
    }

    // zlib stream with one stored (uncompressed) block.
    let len = raw.len() as u16;
    let mut zlib: Vec<u8> = vec![0x78, 0x01, 0x01];
    zlib.extend_from_slice(&len.to_le_bytes());
    zlib.extend_from_slice(&(!len).to_le_bytes());
    zlib.extend_from_slice(&raw);
    let mut a: u32 = 1;
    let mut b: u32 = 0;
    for &byte in &raw {
        a = (a + byte as u32) % 65521;
        b = (b + a) % 65521;
    }
    zlib.extend_from_slice(&((b << 16) | a).to_be_bytes());

    let mut png: Vec<u8> = vec![0x89, b'P', b'N', b'G', 0x0D, 0x0A, 0x1A, 0x0A];
    let mut ihdr: Vec<u8> = Vec::new();
    ihdr.extend_from_slice(&W.to_be_bytes());
    ihdr.extend_from_slice(&H.to_be_bytes());
    ihdr.extend_from_slice(&[8, 2, 0, 0, 0]); // 8-bit RGB
    push_png_chunk(&mut png, b"IHDR", &ihdr);
    push_png_chunk(&mut png, b"IDAT", &zlib);
    push_png_chunk(&mut png, b"IEND", &[]);
    png
}

fn push_png_chunk(out: &mut Vec<u8>, kind: &[u8; 4], data: &[u8]) {
    out.extend_from_slice(&(data.len() as u32).to_be_bytes());
    out.extend_from_slice(kind);
    out.extend_from_slice(data);
    let mut crc_data = Vec::with_capacity(4 + data.len());
    crc_data.extend_from_slice(kind);
    crc_data.extend_from_slice(data);
    out.extend_from_slice(&crc32(&crc_data).to_be_bytes());
}

const TEMPLATE_INI: &str = "# NX-spaces pack metadata (optional)\n\
title = My Game\n\
author = Your Name\n\
version = 0.1.0\n\
description = A small sandbox game built with NX-spaces.\n";

const TEMPLATE_MAP: &str = "# My NX-spaces map (format v1)\n\
# box <name> <x> <y> <z> <sizeX> <sizeY> <sizeZ> <r> <g> <b> [flags...]\n\
sky 0.38 0.66 0.93\n\
spawn 0 0.05 5 0\n\
box ground 0 -0.5 0 20 1 20 0.24 0.44 0.34 tiles\n\
box wall_n 0 1.75 -10 20 3.5 1 0.18 0.23 0.34 solid\n\
box wall_s 0 1.75 10 20 3.5 1 0.18 0.23 0.34 solid\n\
box wall_w -10 1.75 0 1 3.5 20 0.18 0.23 0.34 solid\n\
box wall_e 10 1.75 0 1 3.5 20 0.18 0.23 0.34 solid\n\
box crate 2 0.6 -2 1.2 1.2 1.2 0.86 0.42 0.24 solid\n\
box star 0 1.5 -3 0.5 0.5 0.5 1.00 0.78 0.18 ghost spin bob glow\n";

const TEMPLATE_SKIN_MODEL: &str = "# My NX-spaces player skin\n\
# Origin at the feet center, +Y up, facing -Z. Keep within x/z -0.75..0.75 and y -0.01..2.2.\n\
# box <x> <y> <z> <sizeX> <sizeY> <sizeZ> <r> <g> <b>\n\
box -0.11 0.42 0 0.16 0.84 0.20 0.16 0.18 0.24\n\
box 0.11 0.42 0 0.16 0.84 0.20 0.16 0.18 0.24\n\
box -0.11 0.07 -0.04 0.18 0.14 0.28 0.09 0.09 0.11\n\
box 0.11 0.07 -0.04 0.18 0.14 0.28 0.09 0.09 0.11\n\
box 0 1.16 0 0.46 0.64 0.26 0.92 0.48 0.16\n\
box 0 1.30 -0.135 0.30 0.12 0.02 0.97 0.85 0.55\n\
box -0.31 1.16 0 0.14 0.60 0.18 0.86 0.42 0.13\n\
box 0.31 1.16 0 0.14 0.60 0.18 0.86 0.42 0.13\n\
box -0.31 0.83 0 0.13 0.12 0.16 0.86 0.66 0.50\n\
box 0.31 0.83 0 0.13 0.12 0.16 0.86 0.66 0.50\n\
box 0 1.51 0 0.16 0.10 0.16 0.82 0.62 0.47\n\
box 0 1.68 0 0.32 0.28 0.30 0.88 0.68 0.52\n\
box 0 1.84 0.01 0.34 0.10 0.32 0.20 0.14 0.10\n";

const TEMPLATE_SKIN_INI: &str = "# NX-spaces player skin metadata (optional)\n\
title = My Skin\n\
author = Your Name\n\
version = 0.1.0\n\
description = A simple box model player skin built with NX-spaces.\n";

const TEMPLATE_LUA: &str = "-- My NX-spaces Lua script\n\
-- Callbacks: on_start, on_update(dt), on_interact(name), on_enter_zone(name), on_leave_zone(name)\n\
local collected = false\n\
\n\
function on_start()\n\
    game.log(\"my game started\")\n\
end\n\
\n\
function on_update(dt)\n\
    if not collected and world.is_visible(\"star\") and world.distance(\"star\") < 1.3 then\n\
        world.set_visible(\"star\", false)\n\
        collected = true\n\
        game.log(\"you got the star!\")\n\
    end\n\
end\n";

#[cfg(test)]
mod tests {
    use super::*;

    fn sample() -> BTreeMap<String, Vec<u8>> {
        let mut files = BTreeMap::new();
        files.insert("activity.png".to_string(), template_png());
        files.insert("map.nxmap".to_string(), TEMPLATE_MAP.as_bytes().to_vec());
        files.insert("main.lua".to_string(), TEMPLATE_LUA.as_bytes().to_vec());
        files
    }

    #[test]
    fn crc32_known_value() {
        assert_eq!(crc32(b"123456789"), 0xCBF4_3926);
    }

    #[test]
    fn zip_roundtrip_and_validate() {
        let files = sample();
        let summary = validate_files(&files).expect("template must validate");
        assert_eq!((summary.png_w, summary.png_h), (64, 64));
        assert_eq!(summary.boxes, 7);
        let zip = build_zip(&files).expect("zip must build");
        let back = read_zip(&zip).expect("zip must read");
        assert_eq!(files, back);
        validate_files(&back).expect("packed files must validate");
    }

    #[test]
    fn optional_pack_ini_is_validated_and_packed() {
        let mut files = sample();
        files.insert(
            "pack.ini".to_string(),
            b"# meta\ntitle = Base Sandbox\nauthor = NX-spaces team\nversion = 0.2.0\ndescription = Collect the cubes.\n".to_vec(),
        );
        let summary = validate_files(&files).expect("pack.ini must validate");
        assert_eq!(summary.meta.title.as_deref(), Some("Base Sandbox"));
        let zip = build_zip(&files).expect("zip must build");
        let back = read_zip(&zip).expect("zip must read");
        assert!(back.contains_key("pack.ini"));
        validate_files(&back).expect("packed files must validate");
    }

    #[test]
    fn bad_pack_ini_is_rejected() {
        let mut files = sample();
        files.insert("pack.ini".to_string(), b"unknown = value\n".to_vec());
        assert!(validate_files(&files).is_err());
        files.insert("pack.ini".to_string(), b"title = Caf\xc3\xa9\n".to_vec());
        assert!(validate_files(&files).is_err());
    }

    #[test]
    fn bad_name_is_rejected() {
        let mut files = sample();
        files.insert(
            "map.nxmap".to_string(),
            b"spawn 0 0 0\nbox crate 0 0 0 1 1 1 1 1 1 solid\nbox crate 1 0 0 1 1 1 1 1 1\n".to_vec(),
        );
        assert!(validate_files(&files).is_err());
    }

    #[test]
    fn addon_roundtrip_and_metadata() {
        let mut files = BTreeMap::new();
        files.insert(
            "model.nxmodel".to_string(),
            b"# cone\nbox 0 0.05 0 0.5 0.1 0.5 0.95 0.45 0.1\nbox 0 0.3 0 0.2 0.5 0.2 0.98 0.5 0.1\n".to_vec(),
        );
        files.insert(
            "addon.ini".to_string(),
            b"title = Cone\nauthor = Test\nversion = 0.1.0\ndescription = Demo add-on\nsolid = false\n".to_vec(),
        );
        let summary = validate_addon_files(&files).expect("addon must validate");
        assert_eq!(summary.boxes, 2);
        assert!(!summary.solid);
        assert_eq!(summary.meta.title.as_deref(), Some("Cone"));
        let zip = build_zip(&files).expect("zip must build");
        let back = read_zip(&zip).expect("zip must read");
        validate_addon_files(&back).expect("packed add-on must validate");
    }

    fn sample_skin() -> BTreeMap<String, Vec<u8>> {
        let mut files = BTreeMap::new();
        files.insert(
            "model.nxmodel".to_string(),
            b"# simple player\nbox 0 1.15 0 0.46 0.62 0.26 0.92 0.48 0.16\nbox 0 1.68 0 0.32 0.28 0.30 0.88 0.68 0.52\nbox 0 0.42 0 0.32 0.84 0.20 0.16 0.18 0.24\n".to_vec(),
        );
        files.insert(
            "skin.ini".to_string(),
            b"title = Explorer\nauthor = Test\nversion = 0.1.0\ndescription = Demo skin\n".to_vec(),
        );
        files.insert("icon.png".to_string(), template_png());
        files
    }

    #[test]
    fn skin_roundtrip_and_metadata() {
        let files = sample_skin();
        let summary = validate_skin_files(&files).expect("skin must validate");
        assert_eq!(summary.boxes, 3);
        assert_eq!(summary.meta.title.as_deref(), Some("Explorer"));
        assert_eq!(summary.icon, Some((64, 64)));
        let zip = build_zip(&files).expect("zip must build");
        let back = read_zip(&zip).expect("zip must read");
        validate_skin_files(&back).expect("packed skin must validate");
    }

    #[test]
    fn skin_bounds_and_limits_are_enforced() {
        let mut files = sample_skin();
        files.insert(
            "model.nxmodel".to_string(),
            b"box 0 0.5 0 1.6 1.0 0.4 1 1 1\n".to_vec(),
        );
        assert!(validate_skin_files(&files).is_err());

        files.insert(
            "model.nxmodel".to_string(),
            b"box 0 0.1 0 0.5 0.4 0.4 1 1 1\n".to_vec(),
        );
        assert!(validate_skin_files(&files).is_err());

        files.insert(
            "model.nxmodel".to_string(),
            b"box 0 1.2 0 0.5 2.3 0.4 1 1 1\n".to_vec(),
        );
        assert!(validate_skin_files(&files).is_err());

        files.insert(
            "model.nxmodel".to_string(),
            b"box 0 0.9 0 0.5 1.8 0.4 1 1 1\n".to_vec(),
        );
        assert!(validate_skin_files(&files).is_ok());

        // Limits and metadata validation.
        let mut many = String::new();
        for i in 0..33 {
            many.push_str(&format!("box 0 {i}.0 0 0.1 0.1 0.1 1 1 1\n"));
        }
        files.insert("model.nxmodel".to_string(), many.into_bytes());
        assert!(validate_skin_files(&files).is_err());

        files = sample_skin();
        files.insert(
            "model.nxmodel".to_string(),
            b"box 0 0.9 0 0.5 1.8 0.4 0 0 0\n".to_vec(),
        );
        files.insert("skin.ini".to_string(), b"solid = true\n".to_vec());
        assert!(validate_skin_files(&files).is_err());
        files.remove("skin.ini");
        files.insert("extra.txt".to_string(), b"nope".to_vec());
        assert!(validate_skin_files(&files).is_err());
    }

    #[test]
    fn skin_template_validates() {
        let mut files = BTreeMap::new();
        files.insert(
            "model.nxmodel".to_string(),
            TEMPLATE_SKIN_MODEL.as_bytes().to_vec(),
        );
        files.insert("skin.ini".to_string(), TEMPLATE_SKIN_INI.as_bytes().to_vec());
        files.insert("icon.png".to_string(), template_png());
        let summary = validate_skin_files(&files).expect("skin template must validate");
        assert_eq!(summary.boxes, 13);
        assert_eq!(summary.meta.title.as_deref(), Some("My Skin"));
    }

    #[test]
    fn addon_limits_are_enforced() {
        let mut files = BTreeMap::new();
        let mut model = String::new();
        for i in 0..33 {
            model.push_str(&format!("box 0 {i}.0 0 1 1 1 1 1 1\n"));
        }
        files.insert("model.nxmodel".to_string(), model.into_bytes());
        assert!(validate_addon_files(&files).is_err());

        files.insert("model.nxmodel".to_string(), b"box 0 0 0 1 1 1 0.9 0.8 0.7\n".to_vec());
        assert!(validate_addon_files(&files).is_ok());
        files.insert("model.nxmodel".to_string(), b"box 0 0 0 0 1 1 0.9 0.8 0.7\n".to_vec());
        assert!(validate_addon_files(&files).is_err());
        files.insert("model.nxmodel".to_string(), b"box 0 0 0 1 1 1 1.5 0.8 0.7\n".to_vec());
        assert!(validate_addon_files(&files).is_err());
    }
}
