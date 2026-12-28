#pragma once

#include <rwcore.h>

/* functions (defined in p2resort.c) */
void _rx_rxRadixExchangeSort(void *elements, RwUInt32 numElements,
                             RwUInt32 elementSize, RwUInt32 elementKeyOffset,
                             RwUInt32 keyLo, RwUInt32 keyHi);

void _rxSelectionSort(void *elements, RwUInt32 numElements,
                      RwUInt32 elementSize, RwUInt32 elementKeyOffset,
                      RwUInt32 keyLo, RwUInt32 keyHi);
