#pragma once

#include "BugstarInterface.h"

class CBugstarNetwork;

// the Bugstar server's port
#define BUGSTAR_PORT 3490 // real name unknown

class CBugstarPC : public CBugstarInterface {
public:
  CBugstarPC(CBugstarNetwork *);
  virtual void Init();
  virtual void ReadConfigData();
};
