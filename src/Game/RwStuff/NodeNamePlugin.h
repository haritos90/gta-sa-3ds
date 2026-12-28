// NodeNamePlugin.cpp's frame node name plugin. Android declares these where it
// calls them; this is their home.
#pragma once

#include <rwcore.h>

RwBool NodeNamePluginAttach();
void SetFrameNodeName(RwFrame *pFrame, const char *pName);
const char *GetFrameNodeName(RwFrame *pFrame);
