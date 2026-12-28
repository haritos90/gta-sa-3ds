// F12's screenshots (#5829): not PC's. PC had RwGrabScreen (Main.cpp: the front
// buffer as a BMP) but nothing called it. Here F12 (event.cpp's HandleKeyDown,
// every platform and renderer) saves the frame the player sees as a PNG in the
// user folder's Screenshots (InitUserDirectories': next to sa.ini and the
// saves), named gta-sa_YYYY-MM-DD_HH-MM-SS.png (a _2, _3... suffix for a second
// one in the same second), and says so in the log and, in play with no help
// text up, in the help box (FEC_SSV, sa_data_files).
//
// The image is the larger of the two sizes the frame has: with Render Scale
// above 1 (Frontend_PC.cpp's PortRenderScale) the screenshot's frame keeps the
// scale's scene open to its end (ScreenshotHoldsScene), so the HUD, the menus
// and the text are drawn into it at the scene's size, and the renderer saves
// that; at 1 or below it's the frame at the screen's size. Either way it's the
// frame through what the renderer does at its present (the gamma ramp, FXAA,
// Smooth Gradients), with the back buffer's aspect and no window borders or
// bars. The renderer reads the pixels at its swap (PortScreenshotTake), and a
// thread of its own converts them and writes the file, so the game waits only
// for the read.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// HandleKeyDown's: F12 went down (not its repeats)
void PortScreenshotRequest(void);

// the renderer's, at the frame's swap (before Render Scale's scene ends): 1 if
// this frame is to be saved, read and given to PortScreenshotSave; 0 if not
int PortScreenshotTake(void);

// PortScreenshotSave's flags: the pixels' rows bottom first (GL's), their bytes
// blue, green, red (D3D9's, Metal's BGRA8)
#define PORT_SCREENSHOT_BOTTOM_UP 1
#define PORT_SCREENSHOT_BGRA 2

// the renderer's: the frame's pixels (4 bytes each, rows of width * 4 bytes,
// the fourth byte ignored: the image is opaque), malloc'ed: the call takes them
// and frees them. ramp, if not NULL, is a gamma ramp still to apply (256 red,
// green, blue triplets, D3D9's full-screen ramp, which its back buffer doesn't
// have)
void PortScreenshotSave(unsigned char *pixels, int width, int height, int flags,
                        const unsigned char *ramp);

#ifdef __cplusplus
}

// the game's frame (Main.cpp's Idle and FrontendIdle), at its start: a
// screenshot asked for since the last frame is this frame's
void ScreenshotBeginFrame();

// the screenshot's frame with Render Scale above 1: the scene stays open to the
// frame's end (Idle skips its PortRenderScaleEndScene, the menus' frames open
// one), so that what's drawn after it is at the scene's size too
bool ScreenshotHoldsScene();

// the game's frame, in play: the help box's "Screenshot saved" for a file
// written since
void ScreenshotShowSaved();
#endif
