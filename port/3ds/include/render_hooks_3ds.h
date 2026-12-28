#ifndef GTASA_3DS_RENDER_HOOKS_H
#define GTASA_3DS_RENDER_HOOKS_H

#include <rwplcore.h>
#include <stdint.h>

struct RpAtomic;
struct RwCamera;
struct RwRaster;
struct RwTexture;

// Register inline RwRaster plugin storage before the RenderWare engine starts.
RwBool PortRenderRegisterPlugins(void);

// Update active projection depth bias from camera zShift without restarting the camera.
void PortRenderUpdateCameraZShift(RwCamera *camera);

// Run hardware bloom pass and manage offscreen shadow render targets.
bool PortRenderBloomPass(RwRaster *frontBuffer, int intensityLimit, int intensity);
void PortRenderMarkOffscreenTarget(RwRaster *raster, bool withDepth);
void PortRenderReleaseOffscreenTarget(RwRaster *raster);
// Configure viewport and 1-pixel inset scissor for shared shadow atlas tiles.
void PortRenderSetOffscreenTile(RwCamera *camera, int x, int y, int width, int height);
void PortRenderSetOffscreenScissor(int left, int top, int right, int bottom);
void PortRenderClearOffscreenTile();
bool PortRenderIsOffscreenPass();
// Enable or disable single-pass two-layer cross-rippling water sampling on texture unit 2.
void PortRenderBeginWaterDualLayer(RwTexture *waterTexture, float secondScale, float shiftSecondU, float shiftSecondV,
                                   uint32_t sparkleColor = 0u);
void PortRenderEndWaterDualLayer();

// Control stereoscopic rendering and query live top-screen frame rate telemetry.
void PortRenderSetStereoEnabled(bool enabled);
bool PortRenderStereoActive();
float PortRenderGetFps();
#ifdef GTASA_3DS_TEST_HARNESS
// Mean time per frame without the wait for the display, in milliseconds.
float PortRenderGetFrameMs();
#endif

// Configure bottom-screen scissor bounds and query active 2D render target dimensions.
void PortRenderSetBottomScissor(int x0, int y0, int x1, int y1);
void PortRenderClearBottomScissor();
int PortRenderPhysical2DWidth();
bool PortRenderIsBottomPass();

// Create a lossless GPU_A8 font atlas raster from row-major alpha texels.
RwRaster *PortRenderCreateAlphaFontRaster(int width, int height, const uint8_t *alphaPixels, bool nearestOnly);

// Submit and drain compact far-LOD atomic records for background core replay.
bool PortRenderFarCanSubmitAtomic();
void PortRenderFarPauseRecording(bool paused);
void PortRenderCollectFarList(void);
bool PortPipeCanQueueFarAtomic(RpAtomic *atomic);
int PortPipeTryQueueFarLodAtomic(RpAtomic *atomic, bool cullBackface);
// Return true when a static atomic can apply distance-fade alpha without mutating materials.
bool PortPipeUsesAlphaOverride(const RpAtomic *atomic);
#ifdef GTASA_3DS_COUNTERS
void PortPipeAccountFarLodAtomic(RpAtomic *atomic, bool cullBackface);
#endif

#ifdef GTASA_3DS_TEST_HARNESS
// Test harness callbacks invoked from game render passes during scripted runs.
void PortPostEffectsNoteFilter(RwRGBA col1, RwRGBA col2);
void PortTestDrawIm2DLines();
// True while a script hides the top screen HUD for a shot.
bool PortTestHudHidden();
// True while a text about to be printed on the top screen is left out of a shot.
bool PortTestTextsHidden();
// True while the help box and a script's own drawing are left out of a shot too.
bool PortTestOverlaysHidden();
// Draw the script's cue and its countdown over the finished top screen picture.
void PortTestDrawCue();
#endif

#endif
