#pragma once

// not PC's: what gtasamf's mods (thirdparty/gtasamf, spec 006) read and change
// in the game: the player, the main script's globals, the stats, the gang
// territories, the collectibles, radar blips and the help box, from the game's
// own classes. Passed at start in gtasamf_embed_host.game; on retail PC gtasamf
// reads the same through the symbols file (docs/embedding.md there)
#include "gtasamf/embed.h"

const gtasamf_embed_game *GtasamfGameTable();
