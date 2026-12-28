# fmtlog 2.3.0 (vendored)

The ports' log (`port/linux/platform/portlog.cpp`, #5733) queues its lines in fmtlog's per-thread queues and writes
them from a thread of its own. Header-only (`FMTLOG_HEADER_ONLY`), compiled in that one unit (C++17, fmtlog's need),
for every port and the Windows exes. It's built on {fmt}: `thirdparty/fmt-11.1.3`, the release fmtlog 2.3.0's `fmt`
submodule pins. See `docs/third-party.md`.

- **Upstream:** <https://github.com/MengRao/fmtlog/archive/refs/tags/v2.3.0.tar.gz>, GitHub's archive of the
  [v2.3.0 tag](https://github.com/MengRao/fmtlog/releases/tag/v2.3.0) (13 February 2025, commit
  `308b2317d4e9c21d3b203d104007fde127dcdbfa`), sha256
  `769dee37a6375e2c4784c936c7191aaa755e669ef9ed311c412153305878ba56`.
- **Our changes:** none; the files are byte for byte upstream's.
- **Taken:** `fmtlog.h`, `fmtlog-inl.h` and `LICENSE`.
- **Left out:** `fmtlog.cc` (the static library's one line, `#include "fmtlog-inl.h"`), the build files, the `fmt`
  submodule (vendored separately), the tests and the README.
- **Licence:** MIT (`LICENSE`), Copyright (c) 2021 Meng Rao.

The files' sha256:

| File | sha256 |
|---|---|
| `fmtlog.h` | `42737ec17c55df0b3fb3ef2d02e34d903e094301b2bca0184491a2df8b6fb054` |
| `fmtlog-inl.h` | `17a66d11d3af0c0f7f6fb0db7e5c37da8f83c8149df72b7b9243c6d6d3840029` |
| `LICENSE` | `b9b1a2f457815e249fff31a1030cc06b4e1e9b22545a87d7364ee51cc8df6f6a` |

`tools/vendor-thirdparty.py` re-creates this directory from the tarball and diffs it.
