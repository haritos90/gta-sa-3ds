# PlayStation 2 Disc Data Setup

This guide describes how to convert a PlayStation 2 _Grand Theft Auto: San Andreas_ DVD `.iso` image into a standalone Nintendo 3DS dataset, copy it to `sdmc:/3ds/gtasa-ps2/`, switch between PC 1.0 and PS2 editions, and understand the technical differences between the two datasets.

In this guide, `sdmc:/` refers to the root of the Nintendo 3DS SD card (for example `E:\` when the SD card mounts as drive `E:` on Windows). No game data is distributed with the port or the converter.

## Supported disc images

Because a full PlayStation 2 DVD image (`~4.2–4.5 GiB`) exceeds the `4 GiB` FAT32 file size limit on a Nintendo 3DS SD card, conversion runs on Windows, macOS, or Linux using [`texcache-convert`](https://github.com/haritos90/gta-sa-3ds-texcache-convert/releases). The source `.iso` is opened read-only and never modified.

The converter identifies the disc from `SYSTEM.CNF` (`BOOT2` serial and version) and accepts the known retail PlayStation 2 serials:

| Serial | Video / Build | Status |
| --- | --- | --- |
| `SLUS-20946` | NTSC-U (`VER = 3.00`) | Verified (`273` output files, English `AMERICAN.GXT`) |
| `SLES-52541` | PAL (`VER = 2.01`) | Verified (`277` output files, English/French/German/Italian/Spanish `.gxt`) |
| `SLUS-20946` (other `VER`), `SLES-52541` (other `VER`), `SLES-52927`, `SLPM-65984`, `SLPM-66788`, `SLPM-55092`, `SLPM-55292` | Other retail PS2 builds | Recognized with an untested-build warning |

Unknown, non-ISO9660, truncated, or damaged images are refused before writing output.

## Storage requirements

- **Computer local drive:** At least `4.5 GiB` of free space for the converted output folder and `textures.cache` (keep both the `.iso` and output folder on a local drive, then copy to the SD card afterward).
- **FAT32 3DS SD card (`sdmc:/3ds/gtasa-ps2/`):** At least `4.5 GiB` free for a standalone PS2 installation:
  - Converted game data: `~3.5 GiB` (`273` files for `SLUS-20946` v3.00, `277` files for `SLES-52541` v2.01).
  - Precomputed `textures.cache`: `~283.5 MiB` (`3,620` dictionaries / `32,083` textures).
  - Runtime caches (`collision.cache`, `geometry.cache`, player outfit caches), `sa.ini`, and saves.
- **Dual PC 1.0 + PS2 SD card:** Keep at least `10.5 GiB` free total when storing both `sdmc:/3ds/gtasa/` (`~5.5 GiB` with cache) and `sdmc:/3ds/gtasa-ps2/` (`~4.0 GiB` with cache) side by side.

## Step 1: Convert the PS2 `.iso` on a computer

Download `texcache-convert` for Windows, macOS, or Linux from [gta-sa-3ds-texcache-convert Releases](https://github.com/haritos90/gta-sa-3ds-texcache-convert/releases) and extract the archive (see [`02-texcache-convert.md`](02-texcache-convert.md) for archive extraction, SHA-256 verification, and macOS/Windows first-run steps).

### Option A — Interactive wizard

1. Run `texcache-convert` with no arguments (double-click `texcache-convert.exe` on Windows, or run `./texcache-convert` in Terminal on macOS/Linux).
2. Select or drag-and-drop the PS2 `.iso` file when prompted for the source.
3. Choose an empty local output folder (for example `C:\gtasa-ps2` or `~/gtasa-ps2`).
4. Let conversion complete. The converter extracts and converts world archives (`models/*.img`), loose texture dictionaries, native SPU2 ADPCM audio packs and `PS2AUDIO.DAT`, scripts, localized `.gxt` text tables (remapping PS2 button tokens and injecting missing port UI strings), and precomputes `texcache/textures.cache`.

### Option B — Command-line one-liner

Pass the `.iso` path and an empty output folder:

- **Windows (Command Prompt or PowerShell):**

```powershell
.\texcache-convert.exe "C:\Games\gtasa-ps2.iso" "C:\gtasa-ps2"
```

- **macOS / Linux:**

```sh
./texcache-convert ~/gtasa-ps2.iso ~/gtasa-ps2
```

To skip host `textures.cache` generation and let the console decode palettised textures on the fly or generate the cache later, pass `--no-texcache`. Precomputing `textures.cache` on a computer is strongly recommended because on-console generation takes hours.

## Step 2: Copy to the 3DS SD card

Copy the entire contents of the output folder into `sdmc:/3ds/gtasa-ps2/` on the SD card:

```text
sdmc:/
└── 3ds/
    ├── dspfirm.cdc                    # Optional dump via Rosalina or DSP1 (bundled OpenDSP fallback if absent)
    ├── gtasa-launcher.ini             # Created automatically only when both PC and PS2 folders exist
    ├── gtasa/                         # Optional PC 1.0 dataset (independent caches and saves)
    └── gtasa-ps2/
        ├── anim/
        ├── audio/
        │   ├── CONFIG/                # Includes PS2AUDIO.DAT and remapped lookup tables
        │   ├── SFX/                   # Native SPU2 ADPCM banks
        │   └── streams/               # P2AD interleaved ADPCM streams
        ├── data/
        ├── models/
        ├── text/
        ├── stream.ini
        ├── texcache/
        │   └── textures.cache         # Precomputed ETC1/ETC1A4 cache (~283.5 MiB)
        ├── cache/                     # Created at runtime: collision.cache, geometry.cache, player/
        └── user/                      # Created at runtime: sa.ini, saves (GTASAsf<n>.b; slots 1–8 and scrolling slots above 8), retry.bin
```

## Switching between PC 1.0 and PS2 editions

- **Single edition installed:** When only `sdmc:/3ds/gtasa/` or only `sdmc:/3ds/gtasa-ps2/` is present, the game boots straight into that dataset with no boot picker and does not create `gtasa-launcher.ini`.
- **Both editions installed:** A startup boot picker lets you choose **PC 1.0** or **PS2** and optionally toggle **Remember choice** (`sdmc:/3ds/gtasa-launcher.ini`).
- **Force the picker at boot:** Hold `L` or `SELECT` while launching the game to open the edition picker even when a default is remembered.
- **Switch from in-game:** Open **Options -> Game Edition** to switch directly to the other installed edition (restarting the CIA title) or toggle the remembered default.

## Save compatibility

PC 1.0 and PS2 `main.scm` mission scripts have different global variable layouts and mission table offsets. Saved games are **not** cross-compatible between PC 1.0 and PS2 datasets:

- Each edition stores its save slots (`GTASAsf<n>.b`, supporting slots 1–8 and scrolling slots above 8), Mission Retry snapshot (`retry.bin`), settings (`sa.ini`), and caches in its own folder (`sdmc:/3ds/gtasa/user/` vs `sdmc:/3ds/gtasa-ps2/user/`).
- The save loader validates script headers before modifying live state and refuses saves from the opposite edition cleanly with an on-screen error instead of crashing or corrupting progress.

## Technical differences from PC 1.0 data

- **Smaller texture footprint:** PS2 textures use palettised formats and lower source resolutions, yielding a `283.5 MiB` `textures.cache` (versus `698.96 MiB` for PC 1.0) and lower runtime texture memory pressure.
- **Native PS2 audio path:** SFX banks and speech play from native SPU2 ADPCM data, and radio/cutscene streams play from `P2AD` interleaved ADPCM containers rather than Ogg Vorbis.
- **Memory rebalance on New 3DS:** When running the PS2 dataset on a full New 3DS grant, the engine rebalances pools to `26 MiB` texture / `28 MiB` streaming (versus `34 MiB` / `22 MiB` on PC 1.0) to match PS2's smaller textures and larger streaming footprint.
- **Shadows and pickups:** Legacy stencil shadows are unavailable on PS2 geometry and automatically use the shadow atlas; 2-player free-roam and rampage pickups present in the PS2 script are hidden cleanly on the single-player 3DS port.
- **Gameplay and graphics presets:** Graphics and Gameplay presets (PC / PS2 / Custom) remain selectable in **Options -> Graphics** regardless of dataset; Old 3DS defaults to the PS2 preset for both graphics and gameplay.
