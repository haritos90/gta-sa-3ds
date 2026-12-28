// $GTASA_PORT_RENDER_CHECK for the Metal backend (#4680, #4664): window_sdl2.cpp's PortWindowRenderCheck on macOS, as
// render_check_vulkan.cpp is for Vulkan: the window with its Metal layer as the renderer makes it, the system's
// device, one frame cleared to green and presented, and a cleared texture read back to check the device draws; then
// out, before the data folder is looked for (no game files needed). CI's macOS jobs run it on the runners' GPU.
// Exit status: 0 drawn, 1 failed, 2 no Metal device on this machine (a runner without a GPU: CI skips, saying so).
// With $GTASA_PORT_RENDER_CHECK_MODES as well, the window then goes to full screen and back to an 800x600 window as the
// game's mode changes do (PortWindowSetVideoMode), a frame presented in each, and each size is checked: the window's
// against the desktop's or the mode's, the layer's drawable against the window's in pixels (CI's runners; it takes over
// the display, so it isn't the default).
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "platform.h"
#include "portlog.h"  // PortLog: the ports' log, written by its own thread (#5733)

namespace {

// the window system's events for MS milliseconds (a full-screen change on macOS is an animation), dropped
void PumpFor(int ms)
{
    for (int waited = 0; waited < ms; waited += 10)
    {
        PortEvent event;
        while (PortWindowPollEvent(&event))
            ;
        usleep(10000);
    }
}

// one frame cleared and presented at the window's drawable size; its texture's size
bool PresentCleared(CAMetalLayer *layer, id<MTLCommandQueue> queue, int *width, int *height)
{
    PortWindowGetDrawableSize(width, height);
    if (*width <= 0 || *height <= 0)
        return false;
    layer.drawableSize = CGSizeMake(*width, *height);
    id<CAMetalDrawable> drawable = [layer nextDrawable];
    if (!drawable)
        return false;
    id<MTLCommandBuffer> cmd = [queue commandBuffer];
    MTLRenderPassDescriptor *frame = [MTLRenderPassDescriptor renderPassDescriptor];
    frame.colorAttachments[0].texture = drawable.texture;
    frame.colorAttachments[0].loadAction = MTLLoadActionClear;
    frame.colorAttachments[0].storeAction = MTLStoreActionStore;
    frame.colorAttachments[0].clearColor = MTLClearColorMake(0.0, 1.0, 0.0, 1.0);
    [[cmd renderCommandEncoderWithDescriptor:frame] endEncoding];
    [cmd presentDrawable:drawable];
    [cmd commit];
    [cmd waitUntilCompleted];
    *width = (int)drawable.texture.width;
    *height = (int)drawable.texture.height;
    return cmd.status == MTLCommandBufferStatusCompleted;
}

// full screen, then an 800x600 window: each size as it should be
bool ModesCheck(SDL_Window *window, CAMetalLayer *layer, id<MTLCommandQueue> queue)
{
    SDL_DisplayMode desktop;
    if (SDL_GetDesktopDisplayMode(SDL_GetWindowDisplayIndex(window), &desktop) != 0)
    {
        PortLogInfo("render check: modes: no desktop mode: %s\n", SDL_GetError());
        return false;
    }
    bool ok = true;
    for (int step = 0; step < 2; step++)
    {
        PortVideoMode mode = {800, 600, 32, step == 0, desktop.refresh_rate};
        PortWindowSetVideoMode(mode);
        PumpFor(2000);
        int pointWidth, pointHeight, width, height;
        SDL_GetWindowSize(window, &pointWidth, &pointHeight);
        bool presented = PresentCleared(layer, queue, &width, &height);
        bool fullScreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP) == SDL_WINDOW_FULLSCREEN_DESKTOP;
        // the window: the desktop's width and its height less a notch's or menu bar's at most, or the mode's size
        bool sized = step == 0 ? fullScreen && pointWidth == desktop.w && pointHeight <= desktop.h &&
                                     pointHeight >= desktop.h - 80
                               : !fullScreen && pointWidth == mode.width && pointHeight == mode.height;
        // the drawable: the window in pixels, a whole multiple of its points (1 or 2 on a Retina display)
        int scale = pointWidth > 0 ? width / pointWidth : 0;
        bool pixels = scale >= 1 && width == pointWidth * scale && height == pointHeight * scale;
        PortLogInfo("render check: %s: window %dx%d (desktop %dx%d), drawable %dx%d%s%s%s\n",
                    step == 0 ? "full screen" : "window 800x600", pointWidth, pointHeight, desktop.w, desktop.h, width,
                    height, presented ? "" : ", not presented", sized ? "" : ", wrong window size",
                    pixels ? "" : ", drawable isn't the window's pixels");
        ok = ok && presented && sized && pixels;
    }
    return ok;
}

}  // namespace

int PortWindowMetalRenderCheck()
{
    if (!PortWindowInitialise())
        return 1;
    bool ok = false, noDevice = false;
    PortWindowUseMetal(true);
    SDL_Window *window = (SDL_Window *)PortWindowCreate("gtasa-pc render check", 640, 480, false);
    if (window)
    {
        @autoreleasepool
        {
            CAMetalLayer *layer = (__bridge CAMetalLayer *)PortWindowMetalLayer();
            id<MTLDevice> device = MTLCreateSystemDefaultDevice();
            if (!device)
            {
                PortLogInfo("render check: no Metal device on this machine\n");
                noDevice = true;
            }
            else if (!layer)
                PortLogInfo("render check: no Metal layer on the window\n");
            else
            {
                PortLogInfo("render check: Metal device %s (%s memory)\n", device.name.UTF8String,
                            device.hasUnifiedMemory ? "unified" : "discrete");
                layer.device = device;
                layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
                int width, height;
                PortWindowShow();
                PortWindowGetDrawableSize(&width, &height);
                if (width > 0 && height > 0)
                    layer.drawableSize = CGSizeMake(width, height);
                id<MTLCommandQueue> queue = [device newCommandQueue];
                // a texture cleared to green and read back: a device that draws
                MTLTextureDescriptor *descriptor =
                    [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                       width:4
                                                                      height:4
                                                                   mipmapped:NO];
                descriptor.usage = MTLTextureUsageRenderTarget;
                descriptor.storageMode = MTLStorageModePrivate;
                id<MTLTexture> texture = [device newTextureWithDescriptor:descriptor];
                id<MTLBuffer> readBack = [device newBufferWithLength:4 * 4 * 4 options:MTLResourceStorageModeShared];
                id<MTLCommandBuffer> cmd = [queue commandBuffer];
                MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
                pass.colorAttachments[0].texture = texture;
                pass.colorAttachments[0].loadAction = MTLLoadActionClear;
                pass.colorAttachments[0].storeAction = MTLStoreActionStore;
                pass.colorAttachments[0].clearColor = MTLClearColorMake(0.0, 1.0, 0.0, 1.0);
                [[cmd renderCommandEncoderWithDescriptor:pass] endEncoding];
                id<MTLBlitCommandEncoder> blit = [cmd blitCommandEncoder];
                [blit copyFromTexture:texture
                                 sourceSlice:0
                                 sourceLevel:0
                                sourceOrigin:MTLOriginMake(0, 0, 0)
                                  sourceSize:MTLSizeMake(4, 4, 1)
                                    toBuffer:readBack
                           destinationOffset:0
                      destinationBytesPerRow:16
                    destinationBytesPerImage:64];
                [blit endEncoding];
                // and the window's frame: its drawable cleared and presented
                id<CAMetalDrawable> drawable = [layer nextDrawable];
                if (drawable)
                {
                    MTLRenderPassDescriptor *frame = [MTLRenderPassDescriptor renderPassDescriptor];
                    frame.colorAttachments[0].texture = drawable.texture;
                    frame.colorAttachments[0].loadAction = MTLLoadActionClear;
                    frame.colorAttachments[0].storeAction = MTLStoreActionStore;
                    frame.colorAttachments[0].clearColor = MTLClearColorMake(0.0, 1.0, 0.0, 1.0);
                    [[cmd renderCommandEncoderWithDescriptor:frame] endEncoding];
                    [cmd presentDrawable:drawable];
                }
                [cmd commit];
                [cmd waitUntilCompleted];
                const unsigned char *pixel = (const unsigned char *)readBack.contents + 5 * 4;
                bool green = pixel[0] < 0x20 && pixel[1] > 0xe0 && pixel[2] < 0x20;
                PortLogInfo("render check: drawable %dx%d%s, command buffer %s, cleared texture reads %02x%02x%02x\n",
                            width, height, drawable ? "" : " (none given)",
                            cmd.status == MTLCommandBufferStatusCompleted ? "completed" : "failed", pixel[0], pixel[1],
                            pixel[2]);
                ok = drawable && green && cmd.status == MTLCommandBufferStatusCompleted;
                if (ok && getenv("GTASA_PORT_RENDER_CHECK_MODES"))
                    ok = ModesCheck(window, layer, queue);
            }
        }
    }
    PortWindowDestroy();
    PortWindowShutdown();
    PortLogInfo("render check: %s\n", ok ? "ok" : noDevice ? "skipped (no Metal device)" : "failed");
    return ok ? 0 : noDevice ? 2 : 1;
}
