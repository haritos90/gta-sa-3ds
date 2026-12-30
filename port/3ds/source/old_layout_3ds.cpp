#include "old_layout_3ds.h"

#include <math.h>

#include "gyro_3ds.h"
#include "input_3ds.h"
#include "touch_sticks_3ds.h"

namespace {

PortBottomRect Rect(int x0, int y0, int x1, int y1)
{
    PortBottomRect rect;
    rect.x0 = x0;
    rect.y0 = y0;
    rect.x1 = x1;
    rect.y1 = y1;
    return rect;
}

bool IsButton(PortOldLayoutControl control)
{
    return control == PORT_OLD_LAYOUT_ZL || control == PORT_OLD_LAYOUT_BACK || control == PORT_OLD_LAYOUT_ZR;
}

int RoundToInt(float value)
{
    return (int)floorf(value + 0.5f);
}

int ToRaw(float share)
{
    return RoundToInt(share * (float)PORT_TOUCH_STICK_RAW_MAX);
}

}  // namespace

bool PortOldLayoutRect(PortOldLayoutPage page, PortOldLayoutControl control, PortBottomRect *outRect)
{
    if (page == PORT_OLD_LAYOUT_PAGE_PLAY || page == PORT_OLD_LAYOUT_PAGE_PLAY_DPAD ||
        page == PORT_OLD_LAYOUT_PAGE_PLAY_SHOULDERS) {
        if (control == PORT_OLD_LAYOUT_ZL)
            *outRect = Rect(0, 0, 107, PORT_OLD_LAYOUT_STRIP_BOTTOM);
        else if (control == PORT_OLD_LAYOUT_BACK)
            *outRect = Rect(107, 0, 213, PORT_OLD_LAYOUT_STRIP_BOTTOM);
        else if (control == PORT_OLD_LAYOUT_ZR)
            *outRect = Rect(213, 0, PORT_BOTTOM_SCREEN_WIDTH, PORT_OLD_LAYOUT_STRIP_BOTTOM);
        else if (page == PORT_OLD_LAYOUT_PAGE_PLAY && control == PORT_OLD_LAYOUT_STICK)
            *outRect = Rect(PORT_OLD_LAYOUT_MAP_SIDE, PORT_OLD_LAYOUT_HUD_BOTTOM, PORT_BOTTOM_SCREEN_WIDTH,
                            PORT_BOTTOM_SCREEN_HEIGHT);
        else if (page == PORT_OLD_LAYOUT_PAGE_PLAY_DPAD) {
            const int half = PORT_OLD_LAYOUT_DPAD_ARM / 2;
            const int outer = half + PORT_OLD_LAYOUT_DPAD_ARM;
            const int cx = PORT_OLD_LAYOUT_DPAD_X;
            const int cy = PORT_OLD_LAYOUT_DPAD_Y;
            if (control == PORT_OLD_LAYOUT_DPAD_UP)
                *outRect = Rect(cx - half, cy - outer, cx + half, cy - half);
            else if (control == PORT_OLD_LAYOUT_DPAD_DOWN)
                *outRect = Rect(cx - half, cy + half, cx + half, cy + outer);
            else if (control == PORT_OLD_LAYOUT_DPAD_LEFT)
                *outRect = Rect(cx - outer, cy - half, cx - half, cy + half);
            else if (control == PORT_OLD_LAYOUT_DPAD_RIGHT)
                *outRect = Rect(cx + half, cy - half, cx + outer, cy + half);
            else
                return false;
        } else {
            return false;
        }
        return true;
    }
    if (page == PORT_OLD_LAYOUT_PAGE_PAUSE_MAP) {
        if (control == PORT_OLD_LAYOUT_ZL)
            *outRect = Rect(PORT_OLD_LAYOUT_PAUSE_ZOOM_X0, PORT_OLD_LAYOUT_PAUSE_ZOOM_Y0,
                            PORT_OLD_LAYOUT_PAUSE_ZOOM_MID_X, PORT_OLD_LAYOUT_PAUSE_ZOOM_Y1);
        else if (control == PORT_OLD_LAYOUT_ZR)
            *outRect = Rect(PORT_OLD_LAYOUT_PAUSE_ZOOM_MID_X, PORT_OLD_LAYOUT_PAUSE_ZOOM_Y0,
                            PORT_OLD_LAYOUT_PAUSE_ZOOM_X1, PORT_OLD_LAYOUT_PAUSE_ZOOM_Y1);
        else
            return false;
        return true;
    }
    return false;
}

PortOldLayoutControl PortOldLayoutAt(PortOldLayoutPage page, int x, int y)
{
    for (int control = PORT_OLD_LAYOUT_ZL; control <= PORT_OLD_LAYOUT_DPAD_RIGHT; control++) {
        PortBottomRect rect;
        if (PortOldLayoutRect(page, (PortOldLayoutControl)control, &rect) && x >= rect.x0 && x < rect.x1 &&
            y >= rect.y0 && y < rect.y1)
            return (PortOldLayoutControl)control;
    }
    return PORT_OLD_LAYOUT_NONE;
}

unsigned PortOldLayoutDpadButton(PortOldLayoutControl control)
{
    switch (control) {
    case PORT_OLD_LAYOUT_DPAD_UP:
        return PORT3DS_BUTTON_DPAD_UP;
    case PORT_OLD_LAYOUT_DPAD_DOWN:
        return PORT3DS_BUTTON_DPAD_DOWN;
    case PORT_OLD_LAYOUT_DPAD_LEFT:
        return PORT3DS_BUTTON_DPAD_LEFT;
    case PORT_OLD_LAYOUT_DPAD_RIGHT:
        return PORT3DS_BUTTON_DPAD_RIGHT;
    default:
        return 0;
    }
}

void PortOldLayoutStickKnob(int x, int y, int *outDx, int *outDy)
{
    const float dx = (float)(x - PORT_OLD_LAYOUT_STICK_X);
    const float dy = (float)(y - PORT_OLD_LAYOUT_STICK_Y);
    const float length = sqrtf(dx * dx + dy * dy);
    const float scale =
        length > (float)PORT_OLD_LAYOUT_STICK_TRAVEL ? (float)PORT_OLD_LAYOUT_STICK_TRAVEL / length : 1.0f;
    *outDx = RoundToInt(dx * scale);
    *outDy = RoundToInt(dy * scale);
}

void PortOldLayoutDeflection(int x, int y, float *outX, float *outY)
{
    const float dx = (float)(x - PORT_OLD_LAYOUT_STICK_X);
    const float dy = (float)(y - PORT_OLD_LAYOUT_STICK_Y);
    const float dist = sqrtf(dx * dx + dy * dy);
    const float dead = (float)PORT_TOUCH_STICK_DEAD_CENTER;
    if (dist <= dead) {
        *outX = 0.0f;
        *outY = 0.0f;
        return;
    }
    float share = (dist - dead) / ((float)PORT_OLD_LAYOUT_STICK_TRAVEL - dead);
    if (share > 1.0f)
        share = 1.0f;
    const float scale = share / dist;
    *outX = dx * scale;
    *outY = dy * scale;
}

void PortOldLayoutStickAxes(int x, int y, int *outX, int *outY)
{
    float shareX = 0.0f;
    float shareY = 0.0f;
    PortOldLayoutDeflection(x, y, &shareX, &shareY);
    *outX = ToRaw(shareX);
    *outY = ToRaw(-shareY);
}

PortOldLayoutControl PortOldLayoutStep(PortOldLayoutLatch *latch, PortOldLayoutControl touched, unsigned nowMs,
                                       bool keepsLooks, bool cancelledBySlide)
{
    if (!keepsLooks)
        latch->latched = PORT_OLD_LAYOUT_NONE;
    if (touched != PORT_OLD_LAYOUT_NONE) {
        if (latch->touched != touched) {
            latch->touched = touched;
            latch->sinceMs = nowMs;
            latch->ending = latch->latched == touched;
        }
        latch->latched = PORT_OLD_LAYOUT_NONE;
        return touched;
    }
    if (keepsLooks && !cancelledBySlide && IsButton(latch->touched) && !latch->ending &&
        nowMs - latch->sinceMs <= PORT_OLD_LAYOUT_TAP_MS)
        latch->latched = latch->touched;
    latch->touched = PORT_OLD_LAYOUT_NONE;
    latch->ending = false;
    return latch->latched;
}

int PortOldLayoutDefaultGyroMode(bool isOld3ds)
{
    return isOld3ds ? PORT_GYRO_ON_FOOT : PORT_GYRO_OFF;
}
