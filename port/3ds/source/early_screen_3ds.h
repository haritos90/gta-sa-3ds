#ifndef GTASA_3DS_EARLY_SCREEN_H
#define GTASA_3DS_EARLY_SCREEN_H

#include <stdint.h>

// Pre-RenderWare top-screen error card rendered in 400x240 BGR8:
// - used only when RenderWare or game fonts cannot boot
void PortEarlyErrorScreen(const char *title, const char *const *lines, int lineCount,
                          const char *prompt, uint64_t timeoutMs);

// Pre-RenderWare boot picker for selecting between PC and PS2 SD folders.
// Returns true to launch with outPs2 and outRemember filled, or false to exit.
bool PortEarlyBootPicker(bool initialPs2, bool initialRemember, bool *outPs2, bool *outRemember);

#endif
