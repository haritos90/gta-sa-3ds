#pragma once

// not PC's: gtasamf's UI (thirdparty/gtasamf, spec 005): the notice in the
// game's menus and the framework's window, drawn through RenderWare Im2D. The
// game gives it its RenderWare at start (GtasamfRwTable, in
// gtasamf_embed_host.rw) and calls it after CPad::UpdatePads and after the menu
// is drawn; on retail PC the same calls are hooks (docs/embedding.md there)
#include "gtasamf/embed.h"

const gtasamf_embed_rw *GtasamfRwTable();
