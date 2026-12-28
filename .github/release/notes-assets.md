
## Downloads

| Asset | What it is |
|---|---|
| `gtasa-pc-@VERSION@-windows-x86.zip` | Windows, 32-bit: the exe (Direct3D 9, OpenGL and Vulkan), its PDB, and the D3DX 9, OpenAL Soft and FFmpeg DLLs it loads. Copy into your game's folder |
| `gtasa-pc-@VERSION@-windows-x64.zip` | Windows, 64-bit: the same, for x64 |
| `gtasa-pc-@VERSION@-linux-x86-64.tar.xz` | Linux x86-64: the port (SDL2, GL ES 2 or Vulkan, OpenAL, FFmpeg), on Ubuntu 24.04's libraries (README.txt lists them) |
| `gtasa-pc-@VERSION@-linux-i386.tar.xz` | Linux i386: the same, 32-bit (needs your GPU's 32-bit driver) |
| `gtasa-pc-@VERSION@-linux-aarch64.tar.xz` | Linux aarch64 (arm64): built and started on GitHub's arm64 runner (Mesa's software renderers); **untested on real hardware** |
| `gtasa-pc-@VERSION@-linux-*-debug.tar.xz` | each Linux build's `gta_sa.debug` (DWARF): unpack beside `gta_sa` and gdb finds it |
| `gtasa-pc-@VERSION@-macos-universal.zip` | macOS 15 or later, Apple Silicon and Intel: `gtasa-pc.app` (Metal), signed ad hoc, not notarised: the first start needs right-click, Open (or `xattr -dr com.apple.quarantine gtasa-pc.app`) |
| `gtasa-pc-@VERSION@-macos-universal-debug.zip` | the .app's dSYM, for lldb and crash reports |
| `SHA256SUMS` | the assets' SHA-256 |

No game files are in any of them, apart from the scripts and the text data files: each needs your own copy of *Grand Theft Auto: San Andreas*
1.0 for PC. Every build has the fixes of PC's own bugs. Every archive has `data/script/main.scm` and `script.img`, the game's
scripts compiled from source with the script fixes above: copy them into your game's `data/script/` after keeping your
own (`data/script/README.txt`). They include the PlayStation 2's two-player games (#5954), which add missions to
`main.scm`: this release's builds load every save, older or newer, with them, but the original 1.0 `gta_sa.exe` with these
scripts can't load saves made before them (and the builds' saves stay in 1.0's layout, so older builds load them). Every archive also has the game's text data files with the data fixes above (`data/`'s
`.dat`, `.ide` and `.ipl` files, `handling.cfg` and the rest, `models/effects.fxp`, `stream.ini`, `audio/CONFIG`), each
at its path in the game's folder: copy them over your game's after keeping your own (`data/README-data-files.txt`).

Every archive also has `vector/`: the radar map and the icons as SVG files, drawn with Display > Graphics' **Vector Map
and Icons** (#5977). The map is a vectorized trace (hdmap1, #5977) of a higher-resolution render of San Andreas' radar
map from a fan mod whose author we haven't been able to identify. If it's yours, please open an issue so we can credit
you properly. A copy in your user folder's `vector/` (the same layout) is drawn in place of the archive's, so a map or
icon you've edited needs no rebuild.
