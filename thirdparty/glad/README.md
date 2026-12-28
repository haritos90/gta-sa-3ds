# GLAD loader (#5726)

Generated with [GLAD 2.0.8](https://github.com/Dav1dde/glad/tree/v2.0.8), commit
`73db193f853e2ee079bf3ca8a64aa2eaf6459043`. Normal builds compile the committed C file; they do not run Python,
fetch specifications, or require system GL/EGL development headers or libGLESv2 at link time.

The merged API covers **OpenGL ES 2.0–3.2** and **desktop OpenGL compatibility 1.0–4.3**. Windows already uses
OpenGL 4.1's ES shader compatibility; 4.2 supplies the optional internal-format sample-count query. The extension
list in `extensions.txt` covers the renderer's texture formats, program binaries, alpha test and 16-bit targets.

## Regeneration

From the repository root, in a Python virtual environment:

```sh
python -m pip install glad2==2.0.8 Jinja2==3.1.6 MarkupSafe==3.0.4
python thirdparty/glad/generate.py
```

The script runs the following generator command, with `PYTHONHASHSEED=0`:

```sh
python -m glad --reproducible --api 'gl:compatibility=4.3,gles2=3.2' \
  --extensions thirdparty/glad/extensions.txt --merge --out-path thirdparty/glad c --mx
```

`--reproducible` uses GLAD's bundled specifications, not the current Khronos registry. Their SHA-256 hashes:

- `gl.xml`: `5f6729a142ec29f58967381b9efd4bd41ba90749a0f8bffb52bf457d54263461`
- `khrplatform.h`: `7b1e01aaa7ad8f6fc34b5c7bdf79ebf5189bb09e2c4d2e79fc5d350623d11e83`

`--mx` generates a context table. `generate.py` also writes `include/glad/loader.h`, a mechanical set of aliases
from the usual `gl*` and `GLAD_GL_*` names to the renderer's one active `GladGLContext`. `PortLoadGL` loads a fresh,
zero-initialized table and replaces the old one; failed loads clear it. Thus context retries/restarts cannot retain
an unavailable function or extension from a previous context. Only the selected backend's context initializes it;
D3D9, Vulkan, Metal and the headless window do not load a GL driver through it.

SDL supplies ES entry points, WGL supplies desktop GL entry points. The existing diagnostic probes use their own
short-lived contexts and lookups, so they do not alter this table. `PortGLShaderSource` preserves the old Windows
loader's `#version 100` prefix for ES shader sources on desktop GL; it leaves ES contexts and explicit versions alone.

## License

See [LICENSE](LICENSE), copied from the pinned GLAD release, and the SPDX/license notices in the generated files.
GLAD's generator is MIT; generated output is offered under WTFPL or CC0-1.0 with the Khronos specifications' Apache-2.0
terms. The Khronos platform header includes its own license notice.
