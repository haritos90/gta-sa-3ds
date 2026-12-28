#include "LoadMonitor.h"
#include "../Maths/Maths.h"
#include "../Peds/PlayerPed.h"
#include "../Vehicles/Vehicle.h"
#include "MovieTool.h"
#include "Timer.h"
#include "player.h"
#include <string.h>

CLoadMonitor g_LoadMonitor;

CLoadMonitor::CLoadMonitor() {
  m_bInFrame = false;
  m_bUseLoadMonitor = true;
  m_eProcLevel = eProcLevelOk;
  m_bEnableAmbientCrime = true;
  m_LastTime = CTimer::GetTimeInMilliseconds();
  m_NumFramesThisSec = 0;
  m_FPS = 0;

  for (int t = 0; t < eNumLoadTypes; t++) {
    m_iMaxCycles[t] = 0;
    m_fAveragedCyclesThisSecond[t] = 0.0f;
    memset(m_iCyclesHistory[t], 0, sizeof(m_iCyclesHistory[t]));
  }

  m_fPeakLevels[ePedAI] = LOADMONITOR_PEAK_PED_AI;
  m_fPeakLevels[eCollision] = LOADMONITOR_PEAK_COLLISION;
  m_fPeakLevels[eNumStreamingRequests] = LOADMONITOR_PEAK_STREAMING_REQUESTS;
  m_fPeakLevels[eMoveSpeed] = LOADMONITOR_PEAK_MOVE_SPEED;

  m_DisplayType = eNone;
  m_VarConsoleDisplayType = eNone;
}

CLoadMonitor::~CLoadMonitor() {}

void CLoadMonitor::BeginFrame() {
  for (int t = 0; t < eNumLoadTypes; t++)
    m_iCyclesThisFrame[t] = 0;

  m_bInFrame = true;
}

void CLoadMonitor::StartTimer(ELoadType type) {
  m_iStartTimes[type] = CTimer::GetCurrentTimeInCycles();
}

void CLoadMonitor::EndTimer(ELoadType type) {
  m_iCyclesThisFrame[type] +=
      CTimer::GetCurrentTimeInCycles() - m_iStartTimes[type];
}

void CLoadMonitor::Render() {}

void CLoadMonitor::EndFrame() {
  int t;
  CPlayerPed *ped = FindPlayerPed();
  CVector movevec;
  float movespeed;

  if (ped) {
    if (ped->m_nPedFlags.bInVehicle && ped->m_pMyVehicle) {
      movevec = ped->m_pMyVehicle->m_vecMoveSpeed;
      movevec *= TIMER_STEPS_PER_SECOND;
    } else {
      movevec = ped->m_vecMoveSpeed;
      movevec *= TIMER_STEPS_PER_SECOND;
    }
    movespeed = movevec.Magnitude();
    m_iCyclesThisFrame[eMoveSpeed] = movespeed;
  }

  for (t = 0; t < eNumLoadTypes; t++) {
    if (m_iCyclesThisFrame[t] > m_iMaxCycles[t])
      m_iMaxCycles[t] = m_iCyclesThisFrame[t];
    m_fAveragedCyclesThisSecond[t] += m_iCyclesThisFrame[t];
  }

  uint32 mstime = CTimer::GetTimeInMilliseconds();
  uint32 delta = mstime - m_LastTime;

  if (delta > LOADMONITOR_RESTART_TIME) {
    m_NumFramesThisSec = 0;
    m_LastTime = CTimer::GetTimeInMilliseconds();
    return;
  } else if (delta < LOADMONITOR_SAMPLE_TIME) {
    m_NumFramesThisSec++;
  } else {
    m_FPS = m_NumFramesThisSec;
    m_LastTime = CTimer::GetTimeInMilliseconds();

    if (m_NumFramesThisSec == 0)
      m_NumFramesThisSec = 1;
    float recip = 1.0f / m_NumFramesThisSec;

    for (t = 0; t < eNumLoadTypes; t++)
      m_fAveragedCyclesThisSecond[t] *= recip;

    m_NumFramesThisSec = 0;

    for (t = 0; t < eNumLoadTypes; t++) {
      for (int a = LOADMONITOR_HISTORY_SIZE - 1; a > 0; a--)
        m_iCyclesHistory[t][a] = m_iCyclesHistory[t][a - 1];
      m_iCyclesHistory[t][0] = m_fAveragedCyclesThisSecond[t];
      m_fAveragedCyclesThisSecond[t] = 0.0f;
    }

    m_eProcLevel = eProcLevelOk;

    float average, val, normalized;

    for (t = 0; t < eNumLoadTypes; t++) {
      if (m_iMaxCycles[t]) {
        average = 0.0f;
        for (int a = 0; a < LOADMONITOR_HISTORY_SIZE; a++)
          average += m_iCyclesHistory[t][a];
        average /= LOADMONITOR_HISTORY_SIZE;

        if (average > m_iMaxCycles[t])
          average = m_iMaxCycles[t];

        m_fSmoothedValues[t] = average;
      } else {
        m_fSmoothedValues[t] = 0.0f;
      }

      // PC tests eMoveSpeed first and loads each arm's value at its own
      // constant offset, so the two types are separate branches here (Android's
      // single `t != 2 && t != 3` test, a switch or `||` don't give that).
      if (t == eMoveSpeed)
        val = m_fSmoothedValues[t];
      else if (t == eNumStreamingRequests)
        val = m_fSmoothedValues[t];
      else
        val = m_fSmoothedValues[t] / CTimer::GetCyclesPerMillisecond();

      normalized = val / m_fPeakLevels[t];

      if (normalized > LOADMONITOR_HIGH_LEVEL &&
          m_eProcLevel < eProcLevelHigh) {
        m_eProcLevel = eProcLevelHigh;
      } else if (normalized > LOADMONITOR_MEDIUM_LEVEL &&
                 m_eProcLevel < eProcLevelMed) {
        m_eProcLevel = eProcLevelMed;
      }

      m_fNormalizedPeakRangeValues[t] = normalized;
      m_fSmoothedValues[t] /= m_iMaxCycles[t];
    }
  }

  if (m_bForceProcLevel)
    m_eProcLevel = m_eProcLevelToForce;
}
