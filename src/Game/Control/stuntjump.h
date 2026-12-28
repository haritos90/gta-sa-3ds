#pragma once

#include "../Core/dma.h"
#include "../Maths/Vector.h"
#include "../Templates/Pool.h"

class CBoundBox {
public:
  CVector m_vecMin;
  CVector m_vecMax;
  CBoundBox() {}
  CBoundBox(CVector vecMin, CVector vecMax) {
    m_vecMin = vecMin;
    m_vecMax = vecMax;
  }
  bool IsPointWithin(const CVector &vecTest);
};

class CStuntJump {
public:
  CBoundBox m_bbStart;
  CBoundBox m_bbEnd;
  CVector m_vecCamera;
  int32 m_iScore;
  bool m_bPassed;
  bool m_bFound;
};

typedef class CPool<CStuntJump, CStuntJump> CStuntJumpPool;

#define NUM_STUNT_JUMPS (256)

// CStuntJumpManager::Update's tuning: the speed a jump needs (in units a
// second, the move speed times Timer.h's TIMER_STEPS_PER_SECOND), its slow
// motion, its timings (ms) and the reward for the last one
#define STUNTJUMP_MIN_SPEED 20.0f // real name unknown
#define STUNTJUMP_TIME_SCALE 0.3f // real name unknown
#define STUNTJUMP_MIN_JUMP_TIME                                                \
  100 // real name unknown: a collision before this doesn't end the jump
#define STUNTJUMP_PASSENGER_SPEECH_TIME                                        \
  1000 // real name unknown: a passenger comments once the jump lasts this long
#define STUNTJUMP_LANDED_TIME                                                  \
  300 // real name unknown: the slow motion goes on this long after the landing
#define STUNTJUMP_ALL_DONE_REWARD                                              \
  10000 // real name unknown: the last jump's score, whatever its own
#define STUNTJUMP_MESSAGE_TIME 5000        // real name unknown
#define STUNTJUMP_REWARD_MESSAGE_TIME 6000 // real name unknown

class CStuntJumpManager {
public:
  static CStuntJumpPool *mp_poolStuntJumps;

private:
  static CStuntJump *mp_Active;
  static bool m_bActive;
  static bool m_bHitReward;
  static int32 m_iTimer;
  static int32 m_iNumCompleted;
  static int32 m_iNumJumps;

public:
  static int32 GetNumStuntJumps() { return m_iNumJumps; }
  enum JumpState {
    JUMP_INACTIVE,
    JUMP_JUMPING,
    JUMP_LANDED,
  };

private:
  static CStuntJumpManager::JumpState m_jumpState;

public:
  static void Init();
  static void Shutdown();
  static void ShutdownForRestart();
  static void Update();
  static void Render();
  static int32 AddOne(const CBoundBox &r_bbStart, const CBoundBox &r_bbEnd,
                      const CVector &r_vecCamera, int32 iScore);
  static void SetActive(bool bNewState);
  static bool Save();
  static bool Load();
};
