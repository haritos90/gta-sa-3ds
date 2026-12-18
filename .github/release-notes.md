Pre-public alpha patch release `v0.4.1` for the New Nintendo 3DS, New Nintendo 3DS XL, and New Nintendo 2DS XL.

## Highlights Since `v0.4.0`

- **Smoother New 3DS C-Stick controls:** Replaces the fixed 30% un-rescaled axial deadzone with a circular radial deadzone rescaled smoothly from zero, eliminating sudden camera jumps when leaving the center deadzone.
- **C-Stick sensitivity and deadzone tuning:** Adds `C-STICK SENSITIVITY` (`50%–200%`, default `100%`) and `C-STICK DEADZONE` (`5%–40%`, default `15%`) sliders under `Options > Controller Setup > Joypad Settings`, persisted in `sa.ini` with `Restore Defaults` support and bottom-screen descriptions.
- **Organized axis inversions submenu:** Moves the 6 Circle Pad and C-Stick axis inversion toggles into `Axis Inversions` under `Joypad Settings`.
- **Standalone `texcache-convert` releases:** Desktop texture cache converter binaries now ship in [haritos90/gta-sa-3ds-texcache-convert](https://github.com/haritos90/gta-sa-3ds-texcache-convert/releases); this release ships the optimized New 3DS `.cia`, FBI Remote Install QR code, and `SHA256SUMS`.
