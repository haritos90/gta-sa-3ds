// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Animation/AnimBlendAssociation.h"
#include "../Core/dma.h"
#include "../Maths/Vector.h"

// the phone booths' pool and a phone's messages. Real names unknown: Android
// has the literals
#define MAX_NUM_PHONES 50    // real name unknown
#define NUM_PHONE_MESSAGES 6 // real name unknown

// CPhoneInfo's tuning: the phones' search ranges, their ringing and where the
// player picks one up. Timings in ms
#define PHONE_MESSAGE_TIME                                                     \
  3000 // real name unknown: each message's, and the call lasts their sum
#define PHONE_GRAB_RANGE                                                       \
  100.0f // real name unknown: GrabPhone takes the nearest within this
#define PHONE_FREE_RANGE 60.0f // real name unknown: FindNearestFreePhone's
#define PHONE_RING_TIME                                                        \
  1880 // real name unknown: a ring, and the pause between two
#define PHONE_RING_SHAKE_MASK                                                  \
  1023 // real name unknown: a ringing booth's random wobble, the mask over the
       // scale
#define PHONE_RING_SHAKE_SCALE 16000.0f // real name unknown
#define PHONE_PICK_UP_RANGE 1.0f        // real name unknown: in x and in y
#define PHONE_PICK_UP_FACING                                                   \
  0.85f // real name unknown: the cosine the player must be within of the
        // booth's front
#define PHONE_RING_AGAIN_TIME                                                  \
  60000 // real name unknown: a repeated message's phone rings again after this
#define PHONE_FAR_RANGE_SQR                                                    \
  10000.0f // real name unknown: beyond this from the camera a phone is no
           // longer nearby
#define PHONE_NEAR_RANGE_SQR                                                   \
  6400.0f // real name unknown: and within this it becomes nearby
#define PHONE_NEAR_CHECK_FRAMES                                                \
  15 // real name unknown: a far phone is tested one frame in 16

class CEntity;

typedef enum {
  VACANT,
  OCCUPIED,
  DESTROYED,
  SCRIPT_DISABLED,
  SCRIPT_RINGING_MESSAGEONCE,
  SCRIPT_RINGING_MESSAGEREPEATEDLY,
  SCRIPT_RINGING_MESSAGEREPEATEDLY_ALREADY,
  SCRIPT_QUIET_MESSAGEONCE,
  SCRIPT_QUIET_MESSAGEREPEATEDLY,
  SCRIPT_RINGING_NOMESSAGE,
} ePhoneState;

class CPhone {
public:
  CVector vecPosition;
  char *apMessages[NUM_PHONE_MESSAGES];
  UInt32 TimeStuffHappened;
  CEntity *pEntity;
  ePhoneState nState;
  bool bNearBy;
  CPhone();
  ~CPhone();
};

class CPhoneInfo {
public:
  Int32 nNumPhones;
  Int32 nNumScriptPhones;
  CPhone ms_aPhone[MAX_NUM_PHONES];
  CPhoneInfo();
  ~CPhoneInfo();
  void Initialise();
  void Shutdown();
  int32 FindNearestFreePhone(CVector *vecPos);
  bool PhoneAtThisPosition(CVector vecPos);
  void Update();
  Int32 GrabPhone(float CoorX, float CoorY);
  void SetPhoneMessage_Repeatedly(Int32 Index, char *pMessage1, char *pMessage2,
                                  char *pMessage3, char *pMessage4,
                                  char *pMessage5, char *pMessage6);
  void SetPhoneMessage_JustOnce(Int32 Index, char *pMessage1, char *pMessage2,
                                char *pMessage3, char *pMessage4,
                                char *pMessage5, char *pMessage6);
  bool HasMessageBeenDisplayed(Int32 Index);
  bool8 IsMessageBeingDisplayed(Int32 Index);
  // libGTASA's DWARF declares these (phones.h:74, :75); no libGTASA unit
  // defines them
  bool Save();
  bool Load();
};

extern CPhoneInfo gPhoneInfo;

void PhonePickUpCB(CAnimBlendAssociation *pAnim, void *pData);
void PhonePutDownCB(CAnimBlendAssociation *pAnim, void *pData);
