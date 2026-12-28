// Stand-ins for what streaming couldn't load (#5711, #5712), not PC's: sa.ini's
// [Game] ShowMissingAssets. With it on (the default), a TXD the streaming gave
// up on (missing, corrupt or truncated, or refused as too big) is replaced by
// an empty dictionary whose textures all look up as a black and magenta
// checker, and an atomic model it gave up on by a box the size of its collision
// bounds, textured with the word MISSING. With it off, or for what isn't given
// up, the game is PC's: a given-up file isn't drawn, and a texture a model
// names but its TXD hasn't (1.0 has such) is untextured. Both stand-ins are
// built in code at start-up: nothing is read from the images or the data files.
#pragma once

#include <rpworld.h>
#include <rwcore.h>

#include "../Core/dma.h"

// sa.ini's ShowMissingAssets, read once: 1 (none, or one it can't read) or 0
bool MissingAssetsShown();
// at start-up (CStreaming::Init2), when shown: the checker and the MISSING
// textures
void MissingAssetsInit();
// the dictionary every stand-in TXD has as its parent:
// CTxdStore::TxdStoreFindCB gives the checker when it gets there. NULL when not
// shown
RwTexDictionary *MissingAssetsParentTxd();
RwTexture *MissingAssetsCheckerTexture();
// the MISSING box for model `index`, sized from its collision bounds (a 2 m
// cube without them): one atomic with a frame of its own, or NULL
RpAtomic *MissingAssetsCreateAtomic(int32 index);
#ifdef PLATFORM_3DS
// a texture name that only the stand-ins have: a model that shows one isn't the
// game's and is kept in no cache
bool MissingAssetsIsStandIn(const char *pTextureName);
#endif
