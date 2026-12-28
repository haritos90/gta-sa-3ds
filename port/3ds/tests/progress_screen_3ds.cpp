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
    CHECK(layout.headerBottom == 22.0f);
    CHECK(layout.headerAccentTop == layout.headerBottom);
    CHECK(layout.headerAccentBottom == 23.0f);
    CHECK(layout.headerPadX == 16.0f);
    CHECK(layout.badgeY >= layout.headerTop);
    CHECK(layout.badgeY + 14.0f <= layout.headerBottom);
    CHECK(layout.titleY >= layout.headerTop);
    CHECK(layout.titleY + 17.0f <= layout.headerBottom);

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
    CHECK(layout.subtitleY + 11.5f <= layout.barTop);
    CHECK(layout.barTop >= layout.cardTop);
    CHECK(layout.barBottom > layout.barTop);
    CHECK(layout.barBottom <= layout.cardBottom);
}

static void CheckCompactMode()
{
    const PortProgressLayout layout = PortProgressComputeLayout(true);
    CheckCommonInvariants(layout);

    CHECK(layout.cardTop == 212.0f);
    CHECK(layout.cardAccentTop == 211.0f);
    CHECK(layout.artTop == 23.0f);
    CHECK(layout.artBottom == 211.0f);
    CHECK(layout.subtitleY == 215.0f);
    CHECK(layout.barTop == 228.0f);
    CHECK(layout.barBottom == 235.0f);
}

static void CheckBannerFooterMode()
{
    const PortProgressLayout layout = PortProgressComputeLayoutForState(0, true);
    CheckCommonInvariants(layout);

    CHECK(layout.cardTop == 198.0f);
    CHECK(layout.cardAccentTop == 197.0f);
    CHECK(layout.artTop == 23.0f);
    CHECK(layout.artBottom == 197.0f);
    CHECK(layout.rowY[0] == 0.0f);
    CHECK(layout.rowY[1] == 0.0f);
    CHECK(layout.dividerTop == 223.0f);
    CHECK(layout.dividerBottom == 224.0f);
    CHECK(layout.footerTop == 225.0f);
    CHECK(layout.footerBottom == 239.0f);
    CHECK(layout.footerSingleY + 10.5f <= layout.footerBottom);
    CHECK(layout.promptY + 11.0f <= layout.footerBottom);
}

static void CheckOneRowTelemetryMode()
{
    const PortProgressLayout layout = PortProgressComputeLayoutForState(2, true);
    CheckCommonInvariants(layout);

    CHECK(layout.cardTop == 183.0f);
    CHECK(layout.cardAccentTop == 182.0f);
    CHECK(layout.rowY[0] == 209.0f);
    CHECK(layout.rowY[1] == 0.0f);
    CHECK(layout.rowY[0] >= layout.barBottom);
    CHECK(layout.rowY[0] + 11.0f <= layout.dividerTop);
    CHECK(layout.dividerTop == 223.0f);
    CHECK(layout.footerBottom == 239.0f);
}

static void CheckTelemetryMode()
{
    const PortProgressLayout layout = PortProgressComputeLayout(false);
    CheckCommonInvariants(layout);

    CHECK(layout.cardTop == 170.0f);
    CHECK(layout.cardAccentTop == 169.0f);
    CHECK(layout.artTop == 23.0f);
    CHECK(layout.artBottom == 169.0f);

    CHECK(layout.subtitleY == 173.0f);
    CHECK(layout.barTop == 186.0f);
    CHECK(layout.barBottom == 193.0f);

    CHECK(layout.rowY[0] == 196.0f);
    CHECK(layout.rowY[1] == 209.0f);
    CHECK(layout.rowY[0] >= layout.barBottom);
    CHECK(layout.rowY[0] + 11.0f <= layout.rowY[1]);
    CHECK(layout.rowY[1] + 11.0f <= layout.dividerTop);

    CHECK(layout.dividerTop == 223.0f);
    CHECK(layout.dividerBottom == 224.0f);
    CHECK(layout.dividerBottom <= layout.footerTop);

    CHECK(layout.footerTop == 225.0f);
    CHECK(layout.footerBottom == 239.0f);
    CHECK(layout.footerBottom <= layout.cardBottom);
    CHECK(layout.footerSingleY >= layout.footerTop);
    CHECK(layout.footerSingleY + 10.5f <= layout.footerBottom);
    CHECK(layout.promptY >= layout.footerTop);
    CHECK(layout.promptY + 11.0f <= layout.footerBottom);
}

static void CheckModeOrdering()
{
    const PortProgressLayout compact = PortProgressComputeLayout(true);
    const PortProgressLayout banner = PortProgressComputeLayoutForState(0, true);
    const PortProgressLayout oneRow = PortProgressComputeLayoutForState(1, true);
    const PortProgressLayout telemetry = PortProgressComputeLayout(false);

    CHECK(compact.cardTop > banner.cardTop);
    CHECK(banner.cardTop > oneRow.cardTop);
    CHECK(oneRow.cardTop > telemetry.cardTop);
    CHECK(compact.artBottom > banner.artBottom);
    CHECK(banner.artBottom > oneRow.artBottom);
    CHECK(oneRow.artBottom > telemetry.artBottom);
    CHECK((compact.artRight - compact.artLeft) > (banner.artRight - banner.artLeft));
    CHECK((banner.artRight - banner.artLeft) > (telemetry.artRight - telemetry.artLeft));
}

int main()
{
    CheckCompactMode();
    CheckBannerFooterMode();
    CheckOneRowTelemetryMode();
    CheckTelemetryMode();
    CheckModeOrdering();
    if (failures)
        return 1;
    printf("progress screen layout ok\n");
    return 0;
}
