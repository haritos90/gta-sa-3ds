#pragma once

#include "BugstarInterface.h"

class CBugstarNetwork;

// the Bugstar server's port
#define BUGSTAR_PORT 3490 // real name unknown

class CBugstarPC : public CBugstarInterface {
public:
  CBugstarPC(CBugstarNetwork *);
  void Init() override;
  void ReadConfigData() override;
};
