// The front end's menu screens. The unit holds no code, only this table, as
// Android's Menus.cpp (the DWARF puts it at Menus.cpp:34). PC's screens aren't
// Android's (44 of them, and other entries), so the values are the original's
// .data at 8ce008.
#include "Menus.h"
#ifdef PLATFORM_3DS
#include "frontend_3ds.h"
#endif

// PC's table. Since #5680 it's one of two (Menus.h's aScreens points at the one
// in use): the PlayStation 2 menu style's is built from it (Frontend_PS2.cpp)
sMenuScreen aScreensPC[NUM_MENU_SCREENS] = {
    // 0
    {"FEP_STA",
     SCR_MAIN,
     3,
     {
         {MENUOPT_SCROLL_STATS, "FES_PLA", TI_OPTION, 0, 57, 120,
          MENU_ALIGN_LEFT},
         {MENUOPT_SCROLL_STATS, "FES_MON", TI_OPTION, 0, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_SCROLL_STATS, "FES_WEA", TI_OPTION, 0, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_SCROLL_STATS, "FES_CRI", TI_OPTION, 0, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_SCROLL_STATS, "FES_GAN", TI_OPTION, 0, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_SCROLL_STATS, "FES_ACH", TI_OPTION, 0, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_SCROLL_STATS, "FES_MIS", TI_OPTION, 0, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_SCROLL_STATS, "FES_MSC", TI_OPTION, 0, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_MAIN, 320, 380,
          MENU_ALIGN_CENTRE},
     }},
    // 1
    {"FEH_LOA",
     SCR_MAIN,
     1,
     {
         {MENUOPT_CHOOSE_NEWGAME, "FES_NGA", TI_ENTER, SCR_NEWGAME, 80, 150,
          MENU_ALIGN_LEFT},
         {MENUOPT_JUMP, "FES_LOA", TI_ENTER, SCR_LOADGAME, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_JUMP, "FES_DEL", TI_ENTER, SCR_DELETEGAME, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, 0, 490, 380, MENU_ALIGN_LEFT},
     }},
    // 2
    {"FEH_BRI",
     SCR_MAIN,
     4,
     {
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_MAIN, 57, 410,
          MENU_ALIGN_LEFT},
     }},
    // 3
    {"FEH_AUD",
     SCR_OPTIONS,
     1,
     {
         {MENUOPT_SLIDER_MUSICVOLUME, "FEA_MUS", TI_OPTION, SCR_AUDIO, 57, 100,
          MENU_ALIGN_LEFT},
         {MENUOPT_SLIDER_SFXVOLUME, "FEA_SFX", TI_OPTION, SCR_AUDIO, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_BASS, "FEA_BAS", TI_OPTION, SCR_AUDIO, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_AUTO_RETUNE, "FEA_ART", TI_OPTION, SCR_AUDIO, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_JUMP, "FEA_TIT", TI_ENTER, SCR_AUDIO_MP3, 320, 225,
          MENU_ALIGN_CENTRE},
         {MENUOPT_CHANNEL, "FEA_RSS", TI_OPTION, SCR_AUDIO, 57, 260,
          MENU_ALIGN_LEFT},
         {MENUOPT_JUMP, "FET_DEF", TI_ENTER, SCR_DEFAULT_AUDIO, 320, 367,
          MENU_ALIGN_CENTRE},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_MAIN, 0, 0, MENU_ALIGN_CENTRE},
     }},
    // 4
    // Display Setup. Not PC's rows (#5683; the user's layout, 2026-12-14): its
    // settings are on four pages, Screen,
    // Graphics (PC's Advanced screen), Interface and Other, each with its
    // Restore Defaults, and Display Setup leads to
    // them, as Options leads to its screens. PC's rows here were Brightness,
    // Legend, Radar Mode, HUD Mode and Subtitles
    // (Interface's now), Store Gallery Photos (Other's), Advanced and Restore
    // Defaults, and since #5680 Menu Style
    // (Interface's)
    {"FEH_DIS",
     SCR_OPTIONS,
     2,
     {
         {MENUOPT_JUMP, "FED_SCN", TI_ENTER, SCR_DISPLAY_SCREEN, 320, 152,
          MENU_ALIGN_CENTRE},
         {MENUOPT_JUMP, "FED_GFX", TI_ENTER, SCR_DISPLAY_ADVANCED, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_JUMP, "FED_IFC", TI_ENTER, SCR_DISPLAY_INTERFACE, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_JUMP, "FED_HPG", TI_ENTER, SCR_DISPLAY_HUD, 0, 0,
          MENU_ALIGN_CENTRE}, // HUD (not PC's)
         {MENUOPT_JUMP, "FED_BL4", TI_ENTER, SCR_DISPLAY_OTHER, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_OPTIONS, 320, 315,
          MENU_ALIGN_CENTRE},
     }},
    // 5
    {"FEH_MAP",
     SCR_MAIN,
     2,
     {
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_MAIN, 57, 410,
          MENU_ALIGN_LEFT},
     }},
    // 6
    {"FES_NGA",
     SCR_GAME,
     0,
     {
         {MENU_SUBTITLE, "FESZ_QR", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_NO, "FEM_NO", TI_ENTER, SCR_GAME, 320, 215,
          MENU_ALIGN_CENTRE},
         {MENUOPT_NEWGAME, "FEM_YES", TI_ENTER, SCR_NEWGAME, 320, 240,
          MENU_ALIGN_CENTRE},
     }},
    // 7
    {"FES_NGA",
     SCR_GAME,
     0,
     {
         {MENU_SUBTITLE, "FEN_NGS", TI_STRING, 0, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_JUMP, "FEN_NGX", TI_ENTER, SCR_NEWGAME, 320, 150,
          MENU_ALIGN_CENTRE},
         {MENUOPT_CHOOSE_MISSIONPACK, "FEN_MPX", TI_MPACK, 0, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_CHOOSE_MISSIONPACK, "FEN_MPX", TI_MPACK, 0, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_CHOOSE_MISSIONPACK, "FEN_MPX", TI_MPACK, 0, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_CHOOSE_MISSIONPACK, "FEN_MPX", TI_MPACK, 0, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_CHOOSE_MISSIONPACK, "FEN_MPX", TI_MPACK, 0, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_CHOOSE_MISSIONPACK, "FEN_MPX", TI_MPACK, 0, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_CHOOSE_MISSIONPACK, "FEN_MPX", TI_MPACK, 0, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_CHOOSE_MISSIONPACK, "FEN_MPX", TI_MPACK, 0, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_CHOOSE_MISSIONPACK, "FEN_MPX", TI_MPACK, 0, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_CHOOSE_MISSIONPACK, "FEN_MPX", TI_MPACK, 0, 0, 0,
          MENU_ALIGN_CENTRE},
     }},
    // 8
    {"FES_LMI",
     SCR_GAME,
     0,
     {
         {MENU_SUBTITLE, "FESZ_QM", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_NO, "FEM_NO", TI_ENTER, SCR_GAME, 320, 215,
          MENU_ALIGN_CENTRE},
         {MENUOPT_LOAD_MISSION, "FEM_YES", TI_ENTER, 0, 320, 240,
          MENU_ALIGN_CENTRE},
     }},
    // 9
    {"FET_LG",
     SCR_GAME,
     1,
     {
         {MENU_SUBTITLE, "FES_SEL", TI_STRING, 0, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_SELECTGAMESLOT, "FEM_SL1", TI_SLOT1, 0, 80, 150,
          MENU_ALIGN_LEFT},
         {MENUOPT_SELECTGAMESLOT, "FEM_SL2", TI_SLOT2, 0, 80, 170,
          MENU_ALIGN_LEFT},
         {MENUOPT_SELECTGAMESLOT, "FEM_SL3", TI_SLOT3, 0, 80, 190,
          MENU_ALIGN_LEFT},
         {MENUOPT_SELECTGAMESLOT, "FEM_SL4", TI_SLOT4, 0, 80, 210,
          MENU_ALIGN_LEFT},
         {MENUOPT_SELECTGAMESLOT, "FEM_SL5", TI_SLOT5, 0, 80, 230,
          MENU_ALIGN_LEFT},
         {MENUOPT_SELECTGAMESLOT, "FEM_SL6", TI_SLOT6, 0, 80, 250,
          MENU_ALIGN_LEFT},
         {MENUOPT_SELECTGAMESLOT, "FEM_SL7", TI_SLOT7, 0, 80, 270,
          MENU_ALIGN_LEFT},
         {MENUOPT_SELECTGAMESLOT, "FEM_SL8", TI_SLOT8, 0, 80, 290,
          MENU_ALIGN_LEFT},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, 0, 490, 380, MENU_ALIGN_CENTRE},
     }},
    // 10
    {"FES_DEL",
     SCR_GAME,
     2,
     {
         {MENU_SUBTITLE, "FES_SED", TI_STRING, 0, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_SELECTGAMESLOT, "FEM_SL1", TI_SLOT1, 0, 80, 150,
          MENU_ALIGN_LEFT},
         {MENUOPT_SELECTGAMESLOT, "FEM_SL2", TI_SLOT2, 0, 80, 170,
          MENU_ALIGN_LEFT},
         {MENUOPT_SELECTGAMESLOT, "FEM_SL3", TI_SLOT3, 0, 80, 190,
          MENU_ALIGN_LEFT},
         {MENUOPT_SELECTGAMESLOT, "FEM_SL4", TI_SLOT4, 0, 80, 210,
          MENU_ALIGN_LEFT},
         {MENUOPT_SELECTGAMESLOT, "FEM_SL5", TI_SLOT5, 0, 80, 230,
          MENU_ALIGN_LEFT},
         {MENUOPT_SELECTGAMESLOT, "FEM_SL6", TI_SLOT6, 0, 80, 250,
          MENU_ALIGN_LEFT},
         {MENUOPT_SELECTGAMESLOT, "FEM_SL7", TI_SLOT7, 0, 80, 270,
          MENU_ALIGN_LEFT},
         {MENUOPT_SELECTGAMESLOT, "FEM_SL8", TI_SLOT8, 0, 80, 290,
          MENU_ALIGN_LEFT},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, 0, 490, 380, MENU_ALIGN_CENTRE},
     }},
    // 11
    {"FET_LG",
     SCR_LOADGAME,
     0,
     {
         {MENU_SUBTITLE, "FESZ_QL", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_NO, "FEM_NO", TI_ENTER, SCR_LOADGAME, 320, 215,
          MENU_ALIGN_CENTRE},
         {MENUOPT_YES, "FEM_YES", TI_ENTER, SCR_LOAD_WARNING, 320, 240,
          MENU_ALIGN_CENTRE},
     }},
    // 12
    {"FES_DEL",
     SCR_DELETEGAME,
     0,
     {
         {MENU_SUBTITLE, "FESZ_QD", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_NO, "FEM_NO", TI_ENTER, SCR_DELETEGAME, 320, 215,
          MENU_ALIGN_CENTRE},
         {MENUOPT_YES, "FEM_YES", TI_ENTER, SCR_DELETE_WARNING, 320, 240,
          MENU_ALIGN_CENTRE},
     }},
    // 13
    {"FET_LG", SCR_LOADGAME, 0},
    // 14
    {"FES_DEL", SCR_DELETEGAME, 0},
    // 15
    {"FES_DEL",
     SCR_GAME,
     0,
     {
         {MENU_SUBTITLE, "FES_DSC", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_JUMP, "FEM_OK", TI_ENTER, SCR_GAME, 320, 240,
          MENU_ALIGN_CENTRE},
     }},
    // 16
    {"FET_SG",
     -1,
     0,
     {
         {MENU_SUBTITLE, "FES_SES", TI_STRING, 0, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_SELECTSAVESLOT, "FEM_SL1", TI_SLOT1, SCR_SAVEGAMEPROCEED, 80,
          150, MENU_ALIGN_LEFT},
         {MENUOPT_SELECTSAVESLOT, "FEM_SL2", TI_SLOT2, SCR_SAVEGAMEPROCEED, 80,
          170, MENU_ALIGN_LEFT},
         {MENUOPT_SELECTSAVESLOT, "FEM_SL3", TI_SLOT3, SCR_SAVEGAMEPROCEED, 80,
          190, MENU_ALIGN_LEFT},
         {MENUOPT_SELECTSAVESLOT, "FEM_SL4", TI_SLOT4, SCR_SAVEGAMEPROCEED, 80,
          210, MENU_ALIGN_LEFT},
         {MENUOPT_SELECTSAVESLOT, "FEM_SL5", TI_SLOT5, SCR_SAVEGAMEPROCEED, 80,
          230, MENU_ALIGN_LEFT},
         {MENUOPT_SELECTSAVESLOT, "FEM_SL6", TI_SLOT6, SCR_SAVEGAMEPROCEED, 80,
          250, MENU_ALIGN_LEFT},
         {MENUOPT_SELECTSAVESLOT, "FEM_SL7", TI_SLOT7, SCR_SAVEGAMEPROCEED, 80,
          270, MENU_ALIGN_LEFT},
         {MENUOPT_SELECTSAVESLOT, "FEM_SL8", TI_SLOT8, SCR_SAVEGAMEPROCEED, 80,
          290, MENU_ALIGN_LEFT},
         {MENUOPT_LEAVESAFEHOUSE, "FESZ_CA", TI_ENTER, 0, 470, 380,
          MENU_ALIGN_CENTRE},
     }},
    // 17
    {"FET_SG",
     SCR_SAVEGAMELIST,
     0,
     {
         {MENU_SUBTITLE, "FESZ_QZ", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_NO, "FEM_NO", TI_ENTER, SCR_SAVEGAMELIST, 320, 215,
          MENU_ALIGN_CENTRE},
         {MENUOPT_YES, "FEM_YES", TI_ENTER, SCR_SAVE_WARNING_SCR, 320, 240,
          MENU_ALIGN_CENTRE},
     }},
    // 18
    {"FET_SG", SCR_SAVEGAMELIST, 0},
    // 19
    {"FET_SG",
     SCR_SAVEGAMELIST,
     0,
     {
         {MENU_SUBTITLE, "FES_SSC", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_RESUME, "FEM_OK", TI_ENTER, 0, 320, 240, MENU_ALIGN_CENTRE},
     }},
    // 20
    {"FET_SG",
     SCR_MAIN,
     0,
     {
         {MENU_SUBTITLE, "", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_JUMP, "FEM_OK", TI_ENTER, 0, 320, 270, MENU_ALIGN_CENTRE},
     }},
    // 21
    {"FET_LG",
     SCR_MAIN,
     0,
     {
         {MENU_SUBTITLE, "", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_JUMP, "FEM_OK", TI_ENTER, 0, 320, 270, MENU_ALIGN_CENTRE},
     }},
    // 22
    {"FET_SG",
     SCR_GAME,
     0,
     {
         {MENU_SUBTITLE, "FES_CHE", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_JUMP, "FEM_OK", TI_ENTER, SCR_SAVEGAMELIST, 320, 240,
          MENU_ALIGN_CENTRE},
     }},
    // 23
    // Display Setup's Restore Defaults; since #5683 the Screen page's (Screen's
    // settings only: Frontend_PC.cpp's
    // SetDisplayPageDefaults). PC's was Display Setup's, row 7. No row leads
    // here since #5817 (the user's request:
    // Screen and Graphics have no Restore Defaults), nor to Graphics' (48); the
    // screens stay
    {"FED_SCN",
     SCR_DISPLAY_SCREEN,
     5,
     {
         {MENU_SUBTITLE, "FED_RDP", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_JUMP, "FEM_NO", TI_ENTER, SCR_DISPLAY_SCREEN, 320, 215,
          MENU_ALIGN_CENTRE},
         {MENUOPT_DEFAULT, "FEM_YES", TI_ENTER, SCR_DISPLAY_SCREEN, 320, 240,
          MENU_ALIGN_CENTRE},
     }},
    // 24
    {"FEH_AUD",
     SCR_AUDIO,
     6,
     {
         {MENU_SUBTITLE, "FED_RDP", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_JUMP, "FEM_NO", TI_ENTER, SCR_AUDIO, 320, 215,
          MENU_ALIGN_CENTRE},
         {MENUOPT_DEFAULT, "FEM_YES", TI_ENTER, SCR_AUDIO, 320, 240,
          MENU_ALIGN_CENTRE},
     }},
    // 25
    {"FET_CTL",
     SCR_CONTROLLER_CONFIG_PC,
     5, // Restore Defaults' row, under the Vibration (#5638) and Player
        // (#5954) rows
     {
         {MENU_SUBTITLE, "FED_RDP", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_JUMP, "FEM_NO", TI_ENTER, SCR_CONTROLLER_CONFIG_PC, 320, 215,
          MENU_ALIGN_CENTRE},
         {MENUOPT_DEFAULT, "FEM_YES", TI_ENTER, SCR_CONTROLLER_CONFIG_PC, 320,
          240, MENU_ALIGN_CENTRE},
     }},
    // 26
    {"FEA_TIT",
     SCR_AUDIO,
     4,
     {
         {MENU_SUBTITLE, "FEA_SUB", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_PLAY_MODE, "FEA_MPM", TI_OPTION, SCR_AUDIO_MP3, 57, 190,
          MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_MP3_MEDIA_SCAN, "FEA_AMS", TI_OPTION, SCR_AUDIO_MP3, 0,
          0, MENU_ALIGN_LEFT},
         {MENUOPT_SCAN, "FEA_SCN", TI_ENTER, SCR_AUDIO_MP3, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_AUDIO, 320, 360,
          MENU_ALIGN_CENTRE},
     }},
    // 27
    // PC's Display Setup > Advanced: since #5683 Display's Graphics page
    // (FED_GFX; PC's title was Display's), what the
    // picture is made of: PC's Draw Distance, Visual FX Quality, Antialiasing
    // (its entries are FXAA and multisampling
    // together since #5683, Frontend_PC.cpp) and Mip Mapping, and not PC's,
    // Smooth Gradients (#5614). PC's rows here
    // that went to the Screen page: Frame Limiter, Resolution, and Vertical
    // Sync in PC's Widescreen row's place (#5554:
    // widescreen is always on); Discord Presence (#5599) went to Other. #5683's
    // Restore Defaults row here is gone
    // since #5817, as on the Screen page (the user's request: the other Display
    // pages keep theirs). Draw Into Fog (#5783, sa.ini's DrawDistanceToFog only
    // before) is under Draw
    // Distance, the setting it works with. Render Scale (#5816) is under
    // Antialiasing, the other of the scene's
    // resolution; Back 30 lower for it. Since #5824 the first row leads to the
    // Draw Distance page (FED_DDP), which has
    // PC's Draw Distance slider (this row before) and the spawn distances (the
    // user's layout, 2026-12-23)
    {"FED_GFX",
     SCR_DISPLAY,
     1,
     {
         {MENUOPT_JUMP, "FED_DDP", TI_ENTER, SCR_DISPLAY_DRAW_DISTANCE, 57, 127,
          MENU_ALIGN_LEFT},
         {MENUOPT_FX_QUALITY, "FED_FXQ", TI_OPTION, SCR_DISPLAY_ADVANCED, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_ANTIALIASING, "FED_AAS", TI_OPTION, SCR_DISPLAY_ADVANCED, 0,
          0, MENU_ALIGN_LEFT},
         {MENUOPT_RENDER_SCALE, "FED_RSC", TI_OPTION, SCR_DISPLAY_ADVANCED, 0,
          0, MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_MIPMAP, "FED_MIP", TI_OPTION, SCR_DISPLAY_ADVANCED, 0,
          0, MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_SMOOTH_GRADIENTS, "FED_SMG", TI_OPTION,
          SCR_DISPLAY_ADVANCED, 0, 0, MENU_ALIGN_LEFT},
         // PS2 Visuals (#5791): the PlayStation 2's look, last, as the page's
         // one switch of the whole picture's style
         {MENUOPT_ONOFF_PS2_VISUALS, "FED_PSV", TI_OPTION, SCR_DISPLAY_ADVANCED,
          0, 0, MENU_ALIGN_LEFT},
         // Vector Map and Icons (#5977): the radar map and the icons from SVG
         {MENUOPT_ONOFF_VECTOR_ART, "FED_VEC", TI_OPTION, SCR_DISPLAY_ADVANCED,
          0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_DISPLAY, 320, 360,
          MENU_ALIGN_CENTRE},
     }},
    // 28
    // reached from Display's Interface page since #5683 (PC's Options' fourth
    // row before)
    {"FEH_LAN",
     SCR_DISPLAY_INTERFACE,
     3,
     {
         {MENUOPT_LANGUAGE_ENGLISH, "FEL_ENG", TI_ENTER, SCR_LANGUAGE, 320, 132,
          MENU_ALIGN_CENTRE},
         {MENUOPT_LANGUAGE_SPANISH, "FEL_SPA", TI_ENTER, SCR_LANGUAGE, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_DISPLAY, 490, 380,
          MENU_ALIGN_LEFT},
     }},
    // 29
    {"FET_SG",
     SCR_GAME,
     0,
     {
         {MENU_SUBTITLE, "FED_LWR", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_JUMP, "FEC_OKK", TI_ENTER, SCR_SAVEGAMELIST, 0, 0, 0},
     }},
    // 30
    {"FET_SG",
     SCR_SAVEGAMELIST,
     0,
     {
         {MENU_SUBTITLE, "FEC_SVU", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_JUMP, "FEC_OKK", TI_ENTER, SCR_SAVEGAMELIST, 0, 0, 0},
     }},
    // 31
    {"FET_LG",
     SCR_SAVEGAMELIST,
     0,
     {
         {MENU_SUBTITLE, "FEC_SVU", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_NONE, "", TI_ENTER, 0, 0, 0, 0},
     }},
    // 32
    {"FET_LG",
     SCR_GAME,
     0,
     {
         {MENU_SUBTITLE, "FEC_LUN", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_GAME, 0, 0, 0},
     }},
    // 33
    {"FET_OPT",
     SCR_MAIN,
     5,
     {
         {MENUOPT_JUMP, "FEO_CON", TI_ENTER, SCR_CONTROLLER_CONFIG_PC, 210, 152,
          MENU_ALIGN_CENTRE},
         {MENUOPT_JUMP, "FEO_AUD", TI_ENTER, SCR_AUDIO, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_JUMP, "FEO_DIS", TI_ENTER, SCR_DISPLAY, 0, 0,
          MENU_ALIGN_CENTRE},
         // PC's Language row (FEH_LAN, the Language screen) is Display's
         // Interface page's since #5683
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, 0, 490, 380, MENU_ALIGN_LEFT},
     }},
    // 34
    {"FEM_MM",
     -1,
     0,
     {
         {MENUOPT_JUMP, "FEP_STG", TI_ENTER, SCR_GAME, 320, 170,
          MENU_ALIGN_CENTRE},
         {MENUOPT_JUMP, "FEP_OPT", TI_ENTER, SCR_OPTIONS, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_JUMP, "FEP_QUI", TI_ENTER, SCR_QUIT, 0, 0, MENU_ALIGN_CENTRE},
     }},
    // 35
    {"FET_QG",
     SCR_MAIN,
     6,
     {
         {MENU_SUBTITLE, "FEQ_SRE", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_NOSELECTED, "FEM_NO", TI_ENTER, SCR_MAIN, 320, 215,
          MENU_ALIGN_CENTRE},
         {MENUOPT_QUITGAME, "FEM_YES", TI_ENTER, SCR_MAIN, 320, 240,
          MENU_ALIGN_CENTRE},
     }},
    // 36
    {"FET_CTL",
     SCR_OPTIONS,
     0,
     {
         // not PC's row: the player whose settings the page shows (#5954),
         // in the place of PC's Configuration row (the control method), which
         // is gone (the user's choice: the method is the device used last)
         {MENUOPT_PLAYER_SELECT, "FEC_PLY", TI_OPTION, SCR_CONTROLLER_CONFIG_PC,
          57, 150, MENU_ALIGN_LEFT},
         {MENUOPT_JUMP, "FEC_RED", TI_ENTER, SCR_REDEFINE_CHOICE, 320, 195,
          MENU_ALIGN_CENTRE},
         // PC's one row went to the mouse's or the joypad's settings by the
         // control method; both are rows of their own now (#5954), with the
         // pages' own titles
         {MENUOPT_JUMP, "FEC_MOU", TI_ENTER, SCR_CONTROLLER_MOUSESETTINGS, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_JUMP, "FEJ_TIT", TI_ENTER, SCR_CONTROLLER_JOYPADSETTINGS, 0,
          0, MENU_ALIGN_CENTRE},
         // not PC's row: the pad's vibration (#5638; the user's choice,
         // 2026-12-11), PC's own m_PrefsUseVibration.
         // Its label is PC's own FEC_VIB ("Vibration" in all five languages),
         // which PC's texts keep from the
         // PlayStation 2's controller menu and PC's menus never show. Between
         // the mouse/joypad settings and Restore
         // Defaults, in the gap PC leaves there; Restore Defaults and Back move
         // down a row to keep PC's spacing
         {MENUOPT_ONOFF_VIBRATION, "FEC_VIB", TI_OPTION,
          SCR_CONTROLLER_CONFIG_PC, 57, 290, MENU_ALIGN_LEFT},
         {MENUOPT_JUMP, "FET_DEF", TI_ENTER, SCR_DEFAULT_CONTROLS, 320, 330,
          MENU_ALIGN_CENTRE},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, 0, 0, 0, MENU_ALIGN_CENTRE},
     }},
    // 37
    {"FET_CTL",
     SCR_CONTROLLER_CONFIG_PC,
     1, // Redefine Controls, under the Player row (#5954)
     {
         {MENUOPT_JUMP_CONTROLS_FOOT, "FET_CFT", TI_ENTER,
          SCR_CONTROLLER_REDEFINE, 320, 190, MENU_ALIGN_CENTRE},
         {MENUOPT_JUMP_CONTROLS_CAR, "FET_CCR", TI_ENTER,
          SCR_CONTROLLER_REDEFINE, 0, 0, MENU_ALIGN_CENTRE},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_CONTROLLER_CONFIG_PC, 320, 270,
          MENU_ALIGN_CENTRE},
     }},
    // 38
    {"FET_CTL", SCR_REDEFINE_CHOICE, 0},
    // 39
    {"FEC_MOU",
     SCR_CONTROLLER_CONFIG_PC,
     2, // the Mouse Settings row (#5954)
     {
         {MENUOPT_SLIDER_MS_SPD_HORIZONTAL, "FEC_MSH", TI_OPTION,
          SCR_CONTROLLER_MOUSESETTINGS, 40, 130, MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_MS_Y_INVERSION, "FEC_IVV", TI_OPTION,
          SCR_CONTROLLER_MOUSESETTINGS, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_MOUSE_STEERING, "FET_MST", TI_OPTION,
          SCR_CONTROLLER_MOUSESETTINGS, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_MOUSE_FLYING, "FET_MFL", TI_OPTION,
          SCR_CONTROLLER_MOUSESETTINGS, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, 0, 320, 290, MENU_ALIGN_CENTRE},
     }},
    // 40
    {"FEJ_TIT",
     SCR_CONTROLLER_CONFIG_PC,
     3, // the Joypad Settings row (#5954)
     {
         {MENUOPT_ONOFF_JOY_LEFT_X_INVERSION, "FEJ_INX", TI_OPTION,
          SCR_CONTROLLER_JOYPADSETTINGS, 40, 130, MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_JOY_LEFT_Y_INVERSION, "FEJ_INY", TI_OPTION,
          SCR_CONTROLLER_JOYPADSETTINGS, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_JOY_LEFT_AXIS_INVERSION, "FEJ_INA", TI_OPTION,
          SCR_CONTROLLER_JOYPADSETTINGS, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_JOY_RIGHT_X_INVERSION, "FEJ_RNX", TI_OPTION,
          SCR_CONTROLLER_JOYPADSETTINGS, 40, 245, MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_JOY_RIGHT_Y_INVERSION, "FEJ_RNY", TI_OPTION,
          SCR_CONTROLLER_JOYPADSETTINGS, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_JOY_RIGHT_AXIS_INVERSION, "FEJ_RNA", TI_OPTION,
          SCR_CONTROLLER_JOYPADSETTINGS, 0, 0, MENU_ALIGN_LEFT},
         // not PC's row: the right stick's sensitivity (#5954)
         {MENUOPT_STICK_SENSITIVITY, "FEJ_SNS", TI_OPTION,
          SCR_CONTROLLER_JOYPADSETTINGS, 40, 330, MENU_ALIGN_LEFT},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, 0, 320, 370, MENU_ALIGN_CENTRE},
     }},
    // 41
    {"FET_PAU",
     -1,
     0,
     {
         {MENUOPT_RESUME, "FEP_RES", TI_ENTER, 0, 320, 140, MENU_ALIGN_CENTRE},
         {MENUOPT_JUMP, "FEH_SGA", TI_ENTER, SCR_GAME, 0, 0, MENU_ALIGN_CENTRE},
         {MENUOPT_JUMP, "FEH_MAP", TI_ENTER, SCR_MAP, 0, 0, MENU_ALIGN_CENTRE},
         {MENUOPT_JUMP, "FEP_STA", TI_ENTER, 0, 0, 0, MENU_ALIGN_CENTRE},
         {MENUOPT_JUMP, "FEH_BRI", TI_ENTER, SCR_BRIEF, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_JUMP, "FEP_OPT", TI_ENTER, SCR_OPTIONS, 0, 0,
          MENU_ALIGN_CENTRE},
         {MENUOPT_JUMP, "FEP_QUI", TI_ENTER, SCR_QUIT, 0, 0, MENU_ALIGN_CENTRE},
     }},
    // 42
    {"",
     0,
     0,
     {
         {MENUOPT_NONE, "", TI_ENTER, 0, 0, 0, 0},
     }},
    // 43
    {"",
     0,
     0,
     {
         {MENUOPT_NONE, "", TI_ENTER, 0, 0, 0, 0},
     }},
    // 44: the PlayStation 2 menu style's Controller page (#5680), in its own
    // table only
    {""},
    // not PC's screens (#5683; the user's layout, 2026-12-14). 45: Display's
    // Screen page: Advanced's Resolution,
    // Frame Limiter and Vertical Sync, and not PC's, the display the game opens
    // on (sa.ini's [Display] Display, the
    // start-up window's choice) and Frame Pacing (#5588, sa.ini's only before).
    // No Restore Defaults row since #5817
    // (its screen, 23, stays)
    {"FED_SCN",
     SCR_DISPLAY,
     0,
     {
         {MENUOPT_RESOLUTION, "FED_RES", TI_OPTION, SCR_DISPLAY_SCREEN, 57, 127,
          MENU_ALIGN_LEFT},
         // Display Mode (#5808; the user's request, 2026-12-23): Full Screen,
         // Borderless or Windowed, sa.ini's
         // WindowMode, shown at once
         {MENUOPT_WINDOW_MODE, "FED_WMD", TI_OPTION, SCR_DISPLAY_SCREEN, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_DISPLAY_MONITOR, "FED_MON", TI_OPTION, SCR_DISPLAY_SCREEN, 0,
          0, MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_VSYNC, "FED_VSY", TI_OPTION, SCR_DISPLAY_SCREEN, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_FRAME, "FEM_FRM", TI_OPTION, SCR_DISPLAY_SCREEN, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_FRAME_PACING, "FED_FPC", TI_OPTION, SCR_DISPLAY_SCREEN,
          0, 0, MENU_ALIGN_LEFT},
#if !defined(__APPLE__)
         // Start-up Window (the user's request, 2026-12-15): Show or Skip the
         // device selection window at the start, its
         // "Don't ask again" (sa.ini's SkipDeviceWindow). macOS has no window
         // (one renderer), so no row there. Back 30
         // lower for each row past the fifth (Display Mode, #5808, and this
         // one)
         {MENUOPT_STARTUP_WINDOW, "FED_SUW", TI_OPTION, SCR_DISPLAY_SCREEN, 0,
          0, MENU_ALIGN_LEFT},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_DISPLAY, 320, 360,
          MENU_ALIGN_CENTRE},
#else
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_DISPLAY, 320, 330,
          MENU_ALIGN_CENTRE},
#endif
     }},
    // 46: Display's Interface page: PC's Display Setup's Brightness (first, by
    // its slider: SLIDER_Y), Legend and
    // Subtitles, Menu Style (#5680), and PC's Language screen (Options' row
    // before). HUD Mode and Radar Mode are the
    // HUD page's, and Subtitles leads to the Subtitles page (the user's
    // choices, 2026-12-14)
    {"FED_IFC",
     SCR_DISPLAY,
     2,
     {
         {MENUOPT_SLIDER_BRIGHTNESS, "FED_BRI", TI_OPTION,
          SCR_DISPLAY_INTERFACE, 57, 127, MENU_ALIGN_LEFT},
         // HUD Mode, Radar Mode and Legend are the HUD page's, and Subtitles
         // leads to its own page (the user's
         // choices, 2026-12-14)
         {MENUOPT_JUMP, "FED_STP", TI_ENTER, SCR_DISPLAY_SUBTITLES, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_MENU_STYLE, "FED_MNS", TI_OPTION, SCR_DISPLAY_INTERFACE, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_JUMP, "FEH_LAN", TI_ENTER, SCR_LANGUAGE, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_JUMP, "FET_DEF", TI_ENTER, SCR_DEFAULT_INTERFACE, 320, 265,
          MENU_ALIGN_CENTRE},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_DISPLAY, 0, 0,
          MENU_ALIGN_CENTRE},
     }},
    // 47: Display's Other page (FED_BL4, PC's own "Other"): the game's settings
    // that aren't the picture's or the
    // interface's (the user's choice, 2026-12-14): Discord Presence (#5599,
    // Advanced's before), Skip Intro (#5539,
    // sa.ini's only before), Traffic Variety (#5807), Keep Traffic When Turning
    // (#5851) and PC's Store Gallery Photos
    // (Display Setup's)
    {"FED_BL4",
     SCR_DISPLAY,
     4, // Display's fifth row since the HUD page (#5683's fourth)
     {
         {MENUOPT_ONOFF_DISCORD, "FED_DRP", TI_OPTION, SCR_DISPLAY_OTHER, 57,
          127, MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_SKIP_INTRO, "FED_SKI", TI_OPTION, SCR_DISPLAY_OTHER, 0,
          0, MENU_ALIGN_LEFT},
         // Traffic Variety (#5807, sa.ini's only before; the user's choice of
         // page, 2026-12-24)
         {MENUOPT_ONOFF_TRAFFIC_VARIETY, "FED_TRV", TI_OPTION,
          SCR_DISPLAY_OTHER, 0, 0, MENU_ALIGN_LEFT},
         // Keep Traffic When Turning (#5851), beside Traffic Variety
         {MENUOPT_ONOFF_KEEP_TRAFFIC, "FED_KTR", TI_OPTION, SCR_DISPLAY_OTHER,
          0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_GALLERY, "FED_GLS", TI_OPTION, SCR_DISPLAY_OTHER, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_JUMP, "FET_DEF", TI_ENTER, SCR_DEFAULT_OTHER, 320, 330,
          MENU_ALIGN_CENTRE},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_DISPLAY, 0, 0,
          MENU_ALIGN_CENTRE},
     }},
    // 48, 49, 50: the Graphics, Interface and Other pages' Restore Defaults, as
    // the Screen page's (23)
    {"FED_GFX",
     SCR_DISPLAY_ADVANCED,
     5,
     {
         {MENU_SUBTITLE, "FED_RDP", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_JUMP, "FEM_NO", TI_ENTER, SCR_DISPLAY_ADVANCED, 320, 215,
          MENU_ALIGN_CENTRE},
         {MENUOPT_DEFAULT, "FEM_YES", TI_ENTER, SCR_DISPLAY_ADVANCED, 320, 240,
          MENU_ALIGN_CENTRE},
     }},
    {"FED_IFC",
     SCR_DISPLAY_INTERFACE,
     4,
     {
         {MENU_SUBTITLE, "FED_RDP", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_JUMP, "FEM_NO", TI_ENTER, SCR_DISPLAY_INTERFACE, 320, 215,
          MENU_ALIGN_CENTRE},
         {MENUOPT_DEFAULT, "FEM_YES", TI_ENTER, SCR_DISPLAY_INTERFACE, 320, 240,
          MENU_ALIGN_CENTRE},
     }},
    {"FED_BL4",
     SCR_DISPLAY_OTHER,
     3,
     {
         {MENU_SUBTITLE, "FED_RDP", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_JUMP, "FEM_NO", TI_ENTER, SCR_DISPLAY_OTHER, 320, 215,
          MENU_ALIGN_CENTRE},
         {MENUOPT_DEFAULT, "FEM_YES", TI_ENTER, SCR_DISPLAY_OTHER, 320, 240,
          MENU_ALIGN_CENTRE},
     }},
    // 51: Display's HUD page (FED_HPG; the user's request and layout,
    // 2026-12-14): PC's HUD Mode and Radar Mode
    // (Interface's before), and not PC's, HUD Aspect, 4:3 (the HUD in the 4:3
    // box in the middle, #5554) or Widescreen
    // (at the screen's edges), and HUD Scale, 50% to 150%
    // (CSprite2d::SetHudAnchor; the menus' text too); and PC's
    // Legend, with Radar Mode. Its Display row is fourth, so Display's Back is
    // 25 lower than #5683's 290
    {"FED_HPG",
     SCR_DISPLAY,
     3,
     {
         {MENUOPT_HUD_MODE, "FED_HUD", TI_OPTION, SCR_DISPLAY_HUD, 57, 127,
          MENU_ALIGN_LEFT},
         {MENUOPT_RADAR_MODE, "FED_RDR", TI_OPTION, SCR_DISPLAY_HUD, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_LEGEND, "MAP_LEG", TI_OPTION, SCR_DISPLAY_HUD, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_HUD_ASPECT, "FED_HAS", TI_OPTION, SCR_DISPLAY_HUD, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_HUD_SCALE, "FED_HSC", TI_OPTION, SCR_DISPLAY_HUD, 0, 0,
          MENU_ALIGN_LEFT},
         {MENUOPT_JUMP, "FET_DEF", TI_ENTER, SCR_DEFAULT_HUD, 320, 330,
          MENU_ALIGN_CENTRE},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_DISPLAY, 0, 0,
          MENU_ALIGN_CENTRE},
     }},
    // 52: the HUD page's Restore Defaults, as the other pages'
    {"FED_HPG",
     SCR_DISPLAY_HUD,
     5,
     {
         {MENU_SUBTITLE, "FED_RDP", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_JUMP, "FEM_NO", TI_ENTER, SCR_DISPLAY_HUD, 320, 215,
          MENU_ALIGN_CENTRE},
         {MENUOPT_DEFAULT, "FEM_YES", TI_ENTER, SCR_DISPLAY_HUD, 320, 240,
          MENU_ALIGN_CENTRE},
     }},
    // 53: Display > Interface's Subtitles page (FED_STP; the user's request,
    // 2026-12-14): PC's Subtitles switch
    // (Interface's row before), and not PC's, the subtitles' Size (50% to 200%,
    // independent of HUD Scale), Colour,
    // Background (off or a colour) and its Opacity (CHud::DrawSubtitles)
    {"FED_STP",
     SCR_DISPLAY_INTERFACE,
     1,
     {
         {MENUOPT_ONOFF_SUBTITLES, "FED_SUB", TI_OPTION, SCR_DISPLAY_SUBTITLES,
          57, 127, MENU_ALIGN_LEFT},
         {MENUOPT_SUBTITLE_SIZE, "FED_SSZ", TI_OPTION, SCR_DISPLAY_SUBTITLES, 0,
          0, MENU_ALIGN_LEFT},
         {MENUOPT_SUBTITLE_COLOUR, "FED_SCL", TI_OPTION, SCR_DISPLAY_SUBTITLES,
          0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_SUBTITLE_BACKGROUND, "FED_SBG", TI_OPTION,
          SCR_DISPLAY_SUBTITLES, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_SUBTITLE_OPACITY, "FED_SOP", TI_OPTION, SCR_DISPLAY_SUBTITLES,
          0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_JUMP, "FET_DEF", TI_ENTER, SCR_DEFAULT_SUBTITLES, 320, 330,
          MENU_ALIGN_CENTRE},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_DISPLAY_INTERFACE, 0, 0,
          MENU_ALIGN_CENTRE},
     }},
    // 54: the Subtitles page's Restore Defaults
    {"FED_STP",
     SCR_DISPLAY_SUBTITLES,
     5,
     {
         {MENU_SUBTITLE, "FED_RDP", TI_STRING, 0, 0, 0, 0},
         {MENUOPT_JUMP, "FEM_NO", TI_ENTER, SCR_DISPLAY_SUBTITLES, 320, 215,
          MENU_ALIGN_CENTRE},
         {MENUOPT_DEFAULT, "FEM_YES", TI_ENTER, SCR_DISPLAY_SUBTITLES, 320, 240,
          MENU_ALIGN_CENTRE},
     }},
    // 55: Display > Graphics' Draw Distance page (FED_DDP; the user's layout,
    // 2026-12-23): PC's Draw Distance slider
    // (Graphics' first row before; its slider is drawn at SLIDER_Y, so it stays
    // first), Draw Into Fog (#5783, Graphics'
    // before: the user's choice, 2026-12-24), and not PC's, Car Spawn Distance
    // and Pedestrian Spawn Distance (#5824:
    // CCarCtrl::GetCarSpawnDistScale, CPopulation::GetPedSpawnDistScale) and
    // Grass Distance (CPlantMgr::GetRangeScale).
    // Back goes to Graphics' Draw Distance row. No Restore Defaults, as
    // Graphics since #5817
    {"FED_DDP",
     SCR_DISPLAY_ADVANCED,
     0,
     {
         {MENUOPT_SLIDER_LOD, "FEM_LOD", TI_OPTION, SCR_DISPLAY_DRAW_DISTANCE,
          57, 127, MENU_ALIGN_LEFT},
         {MENUOPT_ONOFF_DRAW_TO_FOG, "FED_DTF", TI_OPTION,
          SCR_DISPLAY_DRAW_DISTANCE, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_CAR_SPAWN_DISTANCE, "FED_CSD", TI_OPTION,
          SCR_DISPLAY_DRAW_DISTANCE, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_PED_SPAWN_DISTANCE, "FED_PSD", TI_OPTION,
          SCR_DISPLAY_DRAW_DISTANCE, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_GRASS_DISTANCE, "FED_GRD", TI_OPTION,
          SCR_DISPLAY_DRAW_DISTANCE, 0, 0, MENU_ALIGN_LEFT},
         {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_DISPLAY_ADVANCED, 320, 300,
          MENU_ALIGN_CENTRE},
     }},
};

// the table in use (#5680): PC's until the menu style is read
// (Frontend_PS2.cpp's UseMenuStyleTable)
sMenuScreen *aScreens = aScreensPC;
#ifdef PLATFORM_3DS
// Patch 3DS screen overrides onto aScreensPC before startup reads the menu
// table.
namespace {
struct PortScreensBootstrap {
  PortScreensBootstrap() { PortFrontendInitScreens(); }
} gPortScreensBootstrap;
} // namespace
#endif
