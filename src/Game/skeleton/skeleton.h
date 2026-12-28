// Partial: declarations are added as decompiled units need them.
#pragma once

#include <rwcore.h>

enum RsInputDeviceType {
  rsKEYBOARD,
  rsMOUSE,
  rsPAD,
};

enum RsEventStatus {
  rsEVENTERROR,
  rsEVENTPROCESSED,
  rsEVENTNOTPROCESSED,
};

enum RsEvent {
  rsCAMERASIZE,
  rsCOMMANDLINE,
  rsFILELOAD,
  rsINITDEBUG,
  rsINPUTDEVICEATTACH,
  rsLEFTBUTTONDOWN,
  rsLEFTBUTTONUP,
  rsMOUSEMOVE,
  rsMOUSEWHEELMOVE,
  rsPLUGINATTACH,
  rsREGISTERIMAGELOADER,
  rsRIGHTBUTTONDOWN,
  rsRIGHTBUTTONUP,
  rsMIDDLEBUTTONDOWN,
  rsMIDDLEBUTTONUP,
  rsMOUSEWHEELMOVEDUP,
  rsMOUSEWHEELMOVEDDOWN,
  rsFIRST_XBUTTONUP,
  rsSECOND_XBUTTONUP,
  rsFIRST_XBUTTONDOWN,
  rsSECOND_XBUTTONDOWN,
  rsRWINITIALIZE,
  rsRWTERMINATE,
  rsSELECTDEVICE,
  rsINITIALIZE,
  rsTERMINATE,
  rsIDLE,
  rsFRONTENDIDLE,
  rsKEYDOWN,
  rsKEYUP,
  rsQUITAPP,
  rsPADBUTTONDOWN,
  rsPADBUTTONUP,
  rsPADANALOGUELEFT,
  rsPADANALOGUELEFTRESET,
  rsPADANALOGUERIGHT,
  rsPADANALOGUERIGHTRESET,
  rsPREINITCOMMANDLINE,
  rsACTIVATE,
  rsSETMEMORYFUNCS,
};

typedef RsEventStatus (*RsInputEventHandler)(RsEvent, void *);

struct RsInputDevice {
  RsInputDeviceType inputDeviceType;     // 0x0
  RwBool used;                           // 0x4
  RsInputEventHandler inputEventHandler; // 0x8
};

struct RsGlobalType {
  const RwChar *appName;  // 0x0
  RwInt32 screenWidth;    // 0x4
  RwInt32 screenHeight;   // 0x8
  RwInt32 maxFPS;         // 0xc
  RwBool quit;            // 0x10
  void *ps;               // 0x14: the platform's globals (psGlobalType)
  RsInputDevice keyboard; // 0x18
  RsInputDevice mouse;    // 0x24
  RsInputDevice pad;      // 0x30
};

extern RsGlobalType RsGlobal;

// The screen and HUD scaling helpers (SCREEN_WIDTH, HUD_MULT_X, SCALE_HUD_X,
// HUD_RIGHT_X...) are in Core/dma.h's shared helpers

enum RsKeyCodes {
  rsESC = 1000,
  rsF1,
  rsF2,
  rsF3,
  rsF4,
  rsF5,
  rsF6,
  rsF7,
  rsF8,
  rsF9,
  rsF10,
  rsF11,
  rsF12,
  rsINS,
  rsDEL,
  rsHOME,
  rsEND,
  rsPGUP,
  rsPGDN,
  rsUP,
  rsDOWN,
  rsLEFT,
  rsRIGHT,
  rsNUMPAD_FRW_SLASH,
  rsNUMPAD_STAR,
  rsNUMPAD_PLUS_SIGN,
  rsNUMPAD_MINUS,
  rsNUMPAD_DOT,
  rsNUMPAD_ONE,
  rsNUMPAD_TWO,
  rsNUMPAD_THREE,
  rsNUMPAD_FOUR,
  rsNUMPAD_FIVE,
  rsNUMLOCK,
  rsNUMPAD_SIX,
  rsNUMPAD_SEVEN,
  rsNUMPAD_EIGHT,
  rsNUMPAD_NINE,
  rsNUMPAD_ZERO,
  rsNUMPAD_ENTER,
  rsSCROLL_LOCK,
  rsPAUSE_BREAK,
  rsBACKSP,
  rsTAB,
  rsCAPSLK,
  rsENTER,
  rsLSHIFT,
  rsRSHIFT,
  rsSHIFT,
  rsLCTRL,
  rsRCTRL,
  rsLALT,
  rsRALT,
  rsLEFT_WINDOW_KEY,
  rsRIGHT_WINDOW_KEY,
  rsRIGHT_CLICK_MENU,
  rsNULL,
};

struct RsKeyStatus {
  RwInt32 keyCharCode;
};

RsEventStatus RsEventHandler(RsEvent event, void *param);

RwUInt8 RsKeyFromScanCode(RwUInt8 scan, RwBool shiftKeyDown);

RwBool RsInputDeviceAttach(RsInputDeviceType inputDevice,
                           RsInputEventHandler inputEventHandler);
RwUInt32 RsTimer();
void RsCameraShowRaster(RwCamera *camera);
RwImage *RsGrabScreen(RwCamera *camera);

// defined in Core/Main.cpp
RsEventStatus AppEventHandler(RsEvent event, void *param);

void RsWindowSetText(const RwChar *text);
void RsErrorMessage(const RwChar *text);
void RsWarningMessage(const RwChar *text);
RwChar RsPathGetSeparator();
RwBool RsCameraBeginUpdate(RwCamera *camera);
RwBool RsAlwaysOnTop(RwBool alwaysOnTop);
RwBool RsRegisterImageLoader();
void RsMouseSetVisibility(RwBool visible);
void RsMouseSetPos(RwV2d *pos);
RwBool RsSelectDevice();
RsEventStatus RsKeyboardEventHandler(RsEvent event, void *param);
RsEventStatus RsMouseEventHandler(RsEvent event, void *param);
RsEventStatus RsPadEventHandler(RsEvent event, void *param);
void RsPathnameDestroy(RwChar *buffer);
RwChar *RsPathnameCreate(const RwChar *srcBuffer);
void RsRwTerminate();
RwBool RsRwInitialize(void *displayID);
void RsTerminate();
RwBool RsInitialize();
RwBool RsSetModelTexturePath(const RwChar *objectPathName);
RwBool RsSetPresetView(RwCamera *camera, RwInt32 viewNum);
RwBool RsSetNextPresetView(RwCamera *camera);
RwBool RsSetPreviousPresetView(RwCamera *camera);
RwBool RsDestroyPresetViews();
RwBool RsLoadPresetViews();
RwChar *RsGetPresetViewDescription();
RwBool RsSavePresetView(RwCamera *camera);
