// RwD3D9GetCurrentD3DDevice's device while RWMBR renders, in the clang-built
// Windows exe (#4688): osw.cpp and Main.cpp ask PC's D3D9 device for its caps,
// its gamma ramp and the front buffer (psGrabScreen), and nothing else. This is
// an IDirect3DDevice9 with those methods, as render_null.cpp's PortD3D9Device
// is on Linux: the ramp goes to the backend's swap (PortRendererSetGammaRamp,
// docs/linux-port.md#gamma), the caps say the adapter has a full-screen gamma
// ramp, and the front buffer is a black surface of the window's size:
// psGrabScreen doesn't read it when RWMBR renders, it takes the camera raster's
// pixels (osw.cpp's GrabCameraRaster, #4725). Every other method fails with
// D3DERR_INVALIDCALL.

// d3d9.h's C form (each interface a struct with its table of methods, by name),
// in C++
#define CINTERFACE
#include <d3d9.h>
#include <stdlib.h>
#include <string.h>

void PortRendererSetGammaRamp(const unsigned short *red,
                              const unsigned short *green,
                              const unsigned short *blue);
void PortWindowGetDrawableSize(int *width, int *height);

static HRESULT STDMETHODCALLTYPE Invalid(void *self) {
  (void)self;
  return D3DERR_INVALIDCALL;
}

static ULONG STDMETHODCALLTYPE NoCount(void *self) {
  (void)self;
  return 1;
}

// ---- the front buffer's surface ----

typedef struct PortSurface {
  IDirect3DSurface9 surface;
  UINT width, height;
  unsigned char *pixels;
} PortSurface;

static ULONG STDMETHODCALLTYPE SurfaceRelease(IDirect3DSurface9 *self) {
  PortSurface *surface = (PortSurface *)self;
  free(surface->pixels);
  free(surface);
  return 0;
}

static HRESULT STDMETHODCALLTYPE SurfaceLockRect(IDirect3DSurface9 *self,
                                                 D3DLOCKED_RECT *locked,
                                                 const RECT *rect,
                                                 DWORD flags) {
  PortSurface *surface = (PortSurface *)self;
  (void)flags;
  locked->Pitch = surface->width * 4;
  locked->pBits = surface->pixels;
  if (rect && rect->left >= 0 && rect->top >= 0 &&
      (UINT)rect->left < surface->width && (UINT)rect->top < surface->height)
    locked->pBits =
        surface->pixels + rect->top * locked->Pitch + rect->left * 4;
  return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE SurfaceUnlockRect(IDirect3DSurface9 *self) {
  (void)self;
  return D3D_OK;
}

static IDirect3DSurface9Vtbl surfaceMethods;

// ---- the device ----

static D3DGAMMARAMP ramp;

static HRESULT STDMETHODCALLTYPE GetDeviceCaps(IDirect3DDevice9 *self,
                                               D3DCAPS9 *caps) {
  (void)self;
  memset(caps, 0, sizeof(*caps));
  caps->DeviceType = D3DDEVTYPE_HAL;
  caps->Caps2 = D3DCAPS2_FULLSCREENGAMMA;
  return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE GetDisplayMode(IDirect3DDevice9 *self,
                                                UINT swapChain,
                                                D3DDISPLAYMODE *mode) {
  int width, height;
  (void)self;
  (void)swapChain;
  PortWindowGetDrawableSize(&width, &height);
  mode->Width = width;
  mode->Height = height;
  mode->RefreshRate = 0;
  mode->Format = D3DFMT_X8R8G8B8;
  return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE CreateOffscreenPlainSurface(
    IDirect3DDevice9 *self, UINT width, UINT height, D3DFORMAT format,
    D3DPOOL pool, IDirect3DSurface9 **out, HANDLE *shared) {
  PortSurface *surface;
  (void)self;
  (void)format;
  (void)pool;
  (void)shared;
  *out = NULL;
  surface = (PortSurface *)calloc(1, sizeof(PortSurface));
  if (!surface)
    return E_OUTOFMEMORY;
  surface->surface.lpVtbl = &surfaceMethods;
  surface->width = width;
  surface->height = height;
  surface->pixels = (unsigned char *)calloc(
      (size_t)width * height ? (size_t)width * height : 1, 4);
  *out = &surface->surface;
  return D3D_OK;
}

static HRESULT STDMETHODCALLTYPE GetFrontBufferData(
    IDirect3DDevice9 *self, UINT swapChain, IDirect3DSurface9 *destination) {
  (void)self;
  (void)swapChain;
  (void)destination;
  return D3D_OK;
}

static void STDMETHODCALLTYPE SetGammaRamp(IDirect3DDevice9 *self,
                                           UINT swapChain, DWORD flags,
                                           const D3DGAMMARAMP *newRamp) {
  (void)self;
  (void)swapChain;
  (void)flags;
  ramp = *newRamp;
  PortRendererSetGammaRamp(ramp.red, ramp.green, ramp.blue);
}

static void STDMETHODCALLTYPE GetGammaRamp(IDirect3DDevice9 *self,
                                           UINT swapChain, D3DGAMMARAMP *out) {
  (void)self;
  (void)swapChain;
  *out = ramp;
}

static IDirect3DDevice9Vtbl deviceMethods;
static IDirect3DDevice9 device;

static void Fill(void **methods, size_t size) {
  size_t i;
  for (i = 0; i < size / sizeof(void *); i++)
    methods[i] = (void *)Invalid;
}

extern "C" void *RwD3D9GetCurrentD3DDevice(void) {
  if (!device.lpVtbl) {
    int i;
    // a desktop's own ramp, which D3D9's GetGammaRamp gives before anything set
    // one: the identity
    for (i = 0; i < 256; i++)
      ramp.red[i] = ramp.green[i] = ramp.blue[i] = (WORD)(i * 257);
    Fill((void **)&surfaceMethods, sizeof(surfaceMethods));
    surfaceMethods.AddRef =
        (ULONG(STDMETHODCALLTYPE *)(IDirect3DSurface9 *))NoCount;
    surfaceMethods.Release = SurfaceRelease;
    surfaceMethods.LockRect = SurfaceLockRect;
    surfaceMethods.UnlockRect = SurfaceUnlockRect;
    Fill((void **)&deviceMethods, sizeof(deviceMethods));
    deviceMethods.AddRef =
        (ULONG(STDMETHODCALLTYPE *)(IDirect3DDevice9 *))NoCount;
    deviceMethods.Release =
        (ULONG(STDMETHODCALLTYPE *)(IDirect3DDevice9 *))NoCount;
    deviceMethods.GetDeviceCaps = GetDeviceCaps;
    deviceMethods.GetDisplayMode = GetDisplayMode;
    deviceMethods.CreateOffscreenPlainSurface = CreateOffscreenPlainSurface;
    deviceMethods.GetFrontBufferData = GetFrontBufferData;
    deviceMethods.SetGammaRamp = SetGammaRamp;
    deviceMethods.GetGammaRamp = GetGammaRamp;
    device.lpVtbl = &deviceMethods;
  }
  return &device;
}
