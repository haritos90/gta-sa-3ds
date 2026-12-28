#pragma once

// gGameState's values: the DWARF's anonymous enum (GameState.h:26; gGameState
// itself is a uint32, defined in osw.cpp)
enum {
  GS_START_UP,
  GS_INIT_LOGO_MPEG,
  GS_LOGO_MPEG,
  GS_INIT_INTRO_MPEG,
  GS_INTRO_MPEG,
  GS_INIT_ONCE,
  GS_INIT_FRONTEND,
  GS_FRONTEND,
  GS_INIT_PLAYING_GAME,
  GS_PLAYING_GAME,
};
