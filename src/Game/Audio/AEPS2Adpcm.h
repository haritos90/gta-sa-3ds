#pragma once

#include <stddef.h>
#include <stdint.h>

static const uint32_t PS2A_FLAG_SFX_ADPCM = 0x01u;
static const uint32_t PS2A_FLAG_STREAMS_ADPCM = 0x02u;

static const uint32_t PS2A_HEADER_BYTES = 32u;
static const uint32_t PS2A_MAX_REMOVED_CTX = 16u;
static const uint32_t PS2A_SCRIPT_BANKS_COUNT = 30u;
static const uint32_t PS2A_GEN_ROWS = 103u;
static const uint32_t PS2A_GEN_VOICES = 209u;
static const uint32_t PS2A_PLY_MAX_ROWS = 111u;
static const uint32_t PS2A_PLY_VOICES = 20u;
static const uint32_t PS2A_GFD_MAX_ROWS = 120u;
static const uint32_t PS2A_GFD_VOICES = 18u;
static const uint32_t PS2A_CTX_MAX_ROWS = 360u;
static const uint32_t PS2A_CTX_COLS = 8u;

bool AEPS2AudioLoad(const char *path);
bool AEPS2AudioLoadFromMemory(const uint8_t *data, size_t size);
// Callers must stop and join audio threads before calling AEPS2AudioShutdown().
void AEPS2AudioShutdown();

bool AEPS2AudioActive();
bool AEPS2AudioUsesAdpcmSfx();
bool AEPS2AudioUsesAdpcmStreams();

const int32_t *AEPS2ScriptBanksLookup();
int32_t AEPS2ScriptNullBank();
int32_t AEPS2ScannerBankBase();
int16_t AEPS2ResolveScannerBank(int16_t pcFallback);
int16_t AEPS2ResolveScriptNullBank(int16_t pcFallback);

const uint8_t (*AEPS2GenSpeechLookup())[PS2A_GEN_VOICES][2];
const int16_t (*AEPS2PlySpeechLookup())[PS2A_PLY_VOICES][2];
const int16_t (*AEPS2GfdSpeechLookup())[PS2A_GFD_VOICES][2];
const int16_t (*AEPS2SpeechContextLookup())[PS2A_CTX_COLS];

int32_t AEPS2TranslateScriptSpeechContext(int32_t ctx);

void AEPS2DecodeAdpcmBlock(const uint8_t block[16], int16_t out[28],
                           int32_t &s1, int32_t &s2);
size_t AEPS2DecodeAdpcmMono(const uint8_t *src, size_t srcBytes, int16_t *dst,
                            size_t dstSamples, int32_t *s1 = nullptr,
                            int32_t *s2 = nullptr);
size_t AEPS2AdpcmToPcmBytes(size_t adpcmBytes);
bool AEPS2StripSilentAdpcmLeadIn(const uint8_t **src, size_t *srcBytes,
                                 int *loopStartOffset);
