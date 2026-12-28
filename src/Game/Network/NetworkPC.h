#pragma once

#include "../Bugstar/BugstarInterface.h"

class CNetworkPC : public CBugstarNetwork {
public:
  static bool sm_network_up;
  CNetworkPC();
  virtual ~CNetworkPC();
  virtual unsigned int Connect(unsigned int port, char *host);
  virtual unsigned int Disconnect(int socket_id);
  virtual int SendBytes(int socket_id, void *buffer, long unsigned int size);
  virtual int RecvBytes(int socket_id, void *buffer, long unsigned int size);
  static void SetNetworkUp(bool val);
  static bool IsNetworkUp();
  static bool InitNetwork();
  static bool ShutdownNetwork();
  int _CheckError();
};
