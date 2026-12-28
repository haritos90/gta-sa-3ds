# {fmt} 11.1.3 (vendored)

What fmtlog (`thirdparty/fmtlog-2.3.0`) is built on, for the ports' log (`port/linux/platform/portlog.cpp`, #5733):
header-only (`FMT_HEADER_ONLY`), in that one unit. 11.1.3 is the release fmtlog 2.3.0's `fmt` submodule pins (commit
`9cf9f38e`); fmtlog reaches into {fmt}'s internals, so a newer {fmt} isn't taken without a fmtlog that's been made for
it. `FMT_UNICODE` is 0 there (the lines go through `"{}"` as bytes, with no width), which MSVC otherwise wants `/utf-8`
for. See `docs/third-party.md`.

- **Upstream:** <https://github.com/fmtlib/fmt/archive/refs/tags/11.1.3.tar.gz>, GitHub's archive of the
  [11.1.3 tag](https://github.com/fmtlib/fmt/releases/tag/11.1.3) (commit `9cf9f38eded63e5e0fb95cd536ba51be601d7fa2`),
  sha256 `67cd23ea86ccc359693e2ce1ba8d1bab533c02d743c09b15f3131102d0c2fc1c`. (The release's own `fmt-11.1.3.zip`, sha256
  `7df2fd3426b18d552840c071c977dc891efe274051d2e7c47e2c83c3918ba6df`, has the same three headers byte for byte.)
- **Our changes:** none; the files are byte for byte upstream's.
- **Taken:** `include/fmt/base.h`, `include/fmt/format.h`, `include/fmt/format-inl.h` (what `fmt/format.h` includes in
  a header-only build) and `LICENSE`.
- **Left out:** the other headers (`chrono.h`, `printf.h`, `ranges.h`...: fmtlog includes none), `src/`, the build
  files, the documentation, `support/` and the tests.
- **Licence:** MIT, with {fmt}'s optional exception for object code (`LICENSE`), Copyright (c) 2012 - present, Victor
  Zverovich and {fmt} contributors.

The files' sha256:

| File | sha256 |
|---|---|
| `include/fmt/base.h` | `c497220ce8e8dfa5c15f9f82e5c78a4626527aacb83d23f179c96edcc91d7412` |
| `include/fmt/format.h` | `27df9fa0d67a328c7e7619cc67f71a29a6ae61e9948e60ccdcb75b52f1b7e1e5` |
| `include/fmt/format-inl.h` | `02f79502fc57326bbafec8f07c2b664ac0bcb83cb444ee464359dba83c10c36f` |
| `LICENSE` | `07580f2a3b35709ce703d523f447b242f6dfec7582a8c0df102c7fa2849375f8` |

`tools/vendor-thirdparty.py` re-creates this directory from the tarball and diffs it.
