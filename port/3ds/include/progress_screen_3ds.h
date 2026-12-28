#ifndef GTASA_3DS_PROGRESS_SCREEN_H
#define GTASA_3DS_PROGRESS_SCREEN_H

#include <math.h>
#include <stdint.h>

// Top-screen progress bar and modal notice UI state structures.
struct PortProgressRow {
    const char *label;
    const char *value;
};

struct PortProgressState {
    const char *title;
    const char *subtitle;
    // [0..1] for progress bar, < 0 for indeterminate pulse
    float fraction;
    const PortProgressRow *rows;
    int rowCount;
    const char *footer;
    const char *prompt;
};

// Non-overlapping top-screen layout rects for progress bars and pillarboxed splash art.
struct PortProgressLayout {
    float screenW;
    float screenH;

    float headerLeft;
    float headerTop;
    float headerRight;
    float headerBottom;
    float headerAccentTop;
    float headerAccentBottom;
    float headerPadX;
    float badgeY;
    float titleY;

    float bandTop;
    float bandBottom;
    float artLeft;
    float artTop;
    float artRight;
    float artBottom;

    float cardAccentTop;
    float cardAccentBottom;
    float cardLeft;
    float cardTop;
    float cardRight;
    float cardBottom;

    float innerLeft;
    float innerRight;
    float contentWidth;
    float col0Right;
    float col1Left;

    float subtitleY;
    float barTop;
    float barBottom;
    float rowY[2];
    float dividerTop;
    float dividerBottom;
    float footerTop;
    float footerBottom;
    float footerSingleY;
    float footerWrapY;
    float promptY;
};

// Compute flush top/bottom UI bars and a centered 4:3 splash band between them.
inline PortProgressLayout PortProgressComputeLayout(bool compactMode)
{
    PortProgressLayout layout;
    layout.screenW = 400.0f;
    layout.screenH = 240.0f;

    layout.headerLeft = 0.0f;
    layout.headerTop = 0.0f;
    layout.headerRight = layout.screenW;
    layout.headerBottom = 26.0f;
    layout.headerAccentTop = layout.headerBottom;
    layout.headerAccentBottom = layout.headerBottom + 1.0f;
    layout.headerPadX = 16.0f;
    layout.badgeY = layout.headerTop + 5.0f;
    layout.titleY = layout.headerTop + 3.0f;

    layout.cardLeft = 0.0f;
    layout.cardRight = layout.screenW;
    layout.cardTop = compactMode ? 194.0f : 144.0f;
    layout.cardBottom = layout.screenH;
    layout.cardAccentTop = layout.cardTop - 1.0f;
    layout.cardAccentBottom = layout.cardTop;

    layout.innerLeft = 16.0f;
    layout.innerRight = 384.0f;
    layout.contentWidth = layout.innerRight - layout.innerLeft;
    layout.col0Right = 193.0f;
    layout.col1Left = 207.0f;

    layout.bandTop = layout.headerAccentBottom;
    layout.bandBottom = layout.cardAccentTop;
    layout.artTop = layout.bandTop;
    layout.artBottom = layout.bandBottom;
    const float artH = layout.artBottom - layout.artTop;
    float artW = artH * (4.0f / 3.0f);
    if (artW > layout.screenW)
        artW = layout.screenW;
    const float roundedW = floorf(artW + 0.5f);
    layout.artLeft = floorf((layout.screenW - artW) * 0.5f + 0.5f);
    layout.artRight = layout.artLeft + roundedW;
    if (layout.artLeft < 0.0f)
        layout.artLeft = 0.0f;
    if (layout.artRight > layout.screenW)
        layout.artRight = layout.screenW;

    if (compactMode) {
        layout.subtitleY = 200.0f;
        layout.barTop = 219.0f;
        layout.barBottom = 229.0f;
        layout.rowY[0] = 0.0f;
        layout.rowY[1] = 0.0f;
        layout.dividerTop = 0.0f;
        layout.dividerBottom = 0.0f;
        layout.footerTop = 0.0f;
        layout.footerBottom = 0.0f;
        layout.footerSingleY = 0.0f;
        layout.footerWrapY = 0.0f;
        layout.promptY = 0.0f;
    } else {
        layout.subtitleY = 149.0f;
        layout.barTop = 166.0f;
        layout.barBottom = 176.0f;
        layout.rowY[0] = 181.0f;
        layout.rowY[1] = 197.0f;
        layout.dividerTop = 215.0f;
        layout.dividerBottom = 216.0f;
        layout.footerTop = 217.0f;
        layout.footerBottom = 238.0f;
        layout.footerSingleY = 222.0f;
        layout.footerWrapY = 217.0f;
        layout.promptY = 221.0f;
    }

    return layout;
}

void PortProgressScreenBegin(bool tryLoadSingleSplash);
void PortProgressScreenEnd();
bool PortProgressScreenActive();

void PortProgressScreenRender(const PortProgressState &state);

// Waits for any button press or timeoutMs (0 = no timeout)
// - returns false when Home / exit is requested
bool PortProgressScreenShowNotice(const char *title, const char *const *lines, int lineCount,
                                  const char *prompt, uint64_t timeoutMs);

// Interactive first-launch HOME Menu banner preset selector:
// - returns true when A confirms a preset, false when B skips or exit is requested
bool PortProgressScreenShowBannerChoice(int *inOutPreset);

// Render progress while building and installing a customized HOME Menu banner CIA.
int32_t PortProgressScreenApplyBanner(uint64_t titleId, const char *gameRootDir, const char *userDir,
                                      int preset, const char *appVersion, bool loadSplash,
                                      uint32_t *outResult);

// Game-loading and collision-cache progress helpers
void PortLoadProgressBegin();
void PortLoadProgressEnd();
void PortLoadProgressLoadingScreen(const char *msg, const char *msg2, bool buildingColCache);
void PortLoadProgressStep(const char *stage, int done, int total, bool buildingColCache);
void PortLoadProgressFlush(const char *stage, bool buildingColCache);

#endif
