#include "credits.h"
#include "../Core/Timer.h"

bool CCredits::bCreditsGoing;
UInt32 CCredits::CreditsStartTime;

void CCredits::Start() {
  bCreditsGoing = true;
  CreditsStartTime = CTimer::GetTimeInMilliseconds();
}

void CCredits::Stop() { bCreditsGoing = false; }
