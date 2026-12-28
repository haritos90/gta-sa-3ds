#include "progress_screen_3ds.h"

#include <math.h>
#include <stdio.h>

static int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                                            \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

static bool IsWholePixel(float value)
{
    return floorf(value) == value;
}

static void CheckCommonInvariants(const PortProgressLayout &layout)
{
    CHECK(layout.screenW == 400.0f);
    CHECK(layout.screenH == 240.0f);

    // Top bar sits flush at the top edge across full screen width.
    CHECK(layout.headerLeft == 0.0f);
    CHECK(layout.headerRight == 400.0f);
    CHECK(layout.headerTop == 0.0f);
    CHECK(layout.headerBottom == 26.0f);
    CHECK(layout.headerAccentTop == layout.headerBottom);
    CHECK(layout.headerAccentBottom == 27.0f);
    CHECK(layout.headerPadX == 16.0f);
    CHECK(layout.badgeY >= layout.headerTop);
    CHECK(layout.badgeY + 16.0f <= layout.headerBottom);
    CHECK(layout.titleY >= layout.headerTop);
    CHECK(layout.titleY + 20.0f <= layout.headerBottom);

    // Bottom panel sits flush at the bottom edge across full screen width.
    CHECK(layout.cardLeft == 0.0f);
    CHECK(layout.cardRight == 400.0f);
    CHECK(layout.cardBottom == 240.0f);
    CHECK(layout.cardAccentBottom == layout.cardTop);
    CHECK(layout.cardAccentTop == layout.cardTop - 1.0f);

    // Horizontal content margins and two-column grid stay inside panel bounds.
    CHECK(layout.innerLeft == 16.0f);
    CHECK(layout.innerRight == 384.0f);
    CHECK(layout.contentWidth == 368.0f);
    CHECK(layout.col0Right > layout.innerLeft);
    CHECK(layout.col1Left > layout.col0Right);
    CHECK(layout.col1Left < layout.innerRight);

    // Vertical bands partition the top screen with zero gaps and zero overlap.
    CHECK(layout.bandTop == layout.headerAccentBottom);
    CHECK(layout.bandBottom == layout.cardAccentTop);
    CHECK(layout.artTop == layout.bandTop);
    CHECK(layout.artBottom == layout.bandBottom);
    CHECK(layout.artTop >= layout.headerBottom);
    CHECK(layout.artTop >= layout.headerAccentBottom);
    CHECK(layout.artBottom <= layout.cardTop);
    CHECK(layout.artBottom <= layout.cardAccentTop);
    CHECK(layout.artBottom > layout.artTop);

    // Splash artwork sits on integer pixels with symmetrical black pillarboxes.
    CHECK(IsWholePixel(layout.artLeft));
    CHECK(IsWholePixel(layout.artRight));
    CHECK(IsWholePixel(layout.artTop));
    CHECK(IsWholePixel(layout.artBottom));
    CHECK(layout.artLeft > 0.0f);
    CHECK(layout.artRight < 400.0f);
    CHECK(layout.artRight > layout.artLeft);
    const float leftBar = layout.artLeft;
    const float rightBar = layout.screenW - layout.artRight;
    CHECK(fabsf(leftBar - rightBar) <= 1.0f);

    // Rendered splash aspect ratio stays within one percent of native 4:3.
    const float artW = layout.artRight - layout.artLeft;
    const float artH = layout.artBottom - layout.artTop;
    const float targetAspect = 4.0f / 3.0f;
    const float aspectError = fabsf((artW / artH) - targetAspect) / targetAspect;
    CHECK(aspectError < 0.01f);

    // Subtitle and progress bar remain strictly inside the bottom panel.
    CHECK(layout.subtitleY >= layout.cardTop);
    CHECK(layout.subtitleY + 12.5f <= layout.barTop);
    CHECK(layout.barTop >= layout.cardTop);
    CHECK(layout.barBottom > layout.barTop);
    CHECK(layout.barBottom <= layout.cardBottom);
}

static void CheckCompactMode()
{
    const PortProgressLayout layout = PortProgressComputeLayout(true);
    CheckCommonInvariants(layout);

    CHECK(layout.cardTop == 194.0f);
    CHECK(layout.cardAccentTop == 193.0f);
    CHECK(layout.artTop == 27.0f);
    CHECK(layout.artBottom == 193.0f);
    CHECK(layout.artLeft == 89.0f);
    CHECK(layout.artRight == 310.0f);

    CHECK(layout.subtitleY == 200.0f);
    CHECK(layout.barTop == 219.0f);
    CHECK(layout.barBottom == 229.0f);
}

static void CheckTelemetryMode()
{
    const PortProgressLayout layout = PortProgressComputeLayout(false);
    CheckCommonInvariants(layout);

    CHECK(layout.cardTop == 144.0f);
    CHECK(layout.cardAccentTop == 143.0f);
    CHECK(layout.artTop == 27.0f);
    CHECK(layout.artBottom == 143.0f);
    CHECK(layout.artLeft == 123.0f);
    CHECK(layout.artRight == 278.0f);

    CHECK(layout.subtitleY == 149.0f);
    CHECK(layout.barTop == 166.0f);
    CHECK(layout.barBottom == 176.0f);

    CHECK(layout.rowY[0] == 181.0f);
    CHECK(layout.rowY[1] == 197.0f);
    CHECK(layout.rowY[0] >= layout.barBottom);
    CHECK(layout.rowY[0] + 12.0f <= layout.rowY[1]);
    CHECK(layout.rowY[1] + 12.0f <= layout.dividerTop);

    CHECK(layout.dividerTop == 215.0f);
    CHECK(layout.dividerBottom == 216.0f);
    CHECK(layout.dividerBottom <= layout.footerTop);

    CHECK(layout.footerTop == 217.0f);
    CHECK(layout.footerBottom == 238.0f);
    CHECK(layout.footerBottom <= layout.cardBottom);
    CHECK(layout.footerSingleY >= layout.footerTop);
    CHECK(layout.footerSingleY + 11.0f <= layout.footerBottom);
    CHECK(layout.footerWrapY >= layout.footerTop);
    // Two wrapped footer lines at 11 px glyph height fit within the footer band.
    const float twoLineBottom = layout.footerWrapY + (11.0f / 20.0f) * 18.0f + 11.0f;
    CHECK(twoLineBottom <= layout.footerBottom);
    CHECK(layout.promptY >= layout.footerTop);
    CHECK(layout.promptY + 12.0f <= layout.footerBottom);
}

static void CheckModeOrdering()
{
    const PortProgressLayout compact = PortProgressComputeLayout(true);
    const PortProgressLayout telemetry = PortProgressComputeLayout(false);

    CHECK(compact.cardTop > telemetry.cardTop);
    CHECK(compact.artBottom > telemetry.artBottom);
    CHECK((compact.artRight - compact.artLeft) > (telemetry.artRight - telemetry.artLeft));
}

int main()
{
    CheckCompactMode();
    CheckTelemetryMode();
    CheckModeOrdering();
    if (failures)
        return 1;
    printf("progress screen layout ok\n");
    return 0;
}
