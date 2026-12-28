// Partial: declarations are added as decompiled units need them.
#pragma once

#include <stddef.h>

// a text field's buffer (CBug's SetSummary, SetPlatform, SetVersion,
// SetComponent), bugstar.cnf's lines and its settings (ParseParameterLine; the
// method and the user, target and address strings)
#define BUGSTAR_FIELD_VALUE_LENGTH 2048 // real name unknown
#define BUGSTAR_CONFIG_LINE_LENGTH 100  // real name unknown
#define BUGSTAR_NUM_CONFIG_PARAMS 4     // real name unknown
#define BUGSTAR_METHOD_LENGTH 10        // real name unknown
#define BUGSTAR_NAME_LENGTH 64          // real name unknown

// The DWARF's anonymous enums (bugstarinterface.h:6 and :13):
// CBugstarInterface::SendMsg's message ids, and the field ids CBug::SetField
// writes before each field's data
enum {
  MSG_BUG = 0,
  MSG_USER = 1000,
};

enum {
  BUG_ASSIGNED_TO,
  BUG_ID,
  BUG_NUMBER,
  BUG_REPORTER,
  BUG_ATTEMPTS,
  BUG_VERIFICATIONS,
  BUG_SEVERITY,
  BUG_STATUS,
  BUG_CREATION_TS,
  BUG_SHORT_DESC,
  BUG_PRODUCT,
  BUG_REP_PLATFORM,
  BUG_VERSION,
  BUG_FIXED_IN_VERSION,
  BUG_COMPONENT,
  BUG_RESOLUTION,
  BUG_DESCRIPTION,
  BUG_CUSTOMFIELDS,
};

class CBugstarNetwork;

class CBug {
protected:
  void *m_buff;
  unsigned int m_buff_size;

public:
  CBug() {
    m_buff = nullptr;
    m_buff_size = 0;
  }
  ~CBug() { ClearBugBuffer(); }
  void SetField(int id, void *data, unsigned int size);
  void AppendData(void *data, unsigned int size);
  void ClearBugBuffer();
  void *GetMessage();
  unsigned int GetMessageSize();
  void SetOwner(const char *val);
  void SetSeverity(const char *val);
  void SetSummary(const char *val, ...);
  void SetProduct(const char *val);
  void SetPlatform(unsigned int val);
  void SetVersion(unsigned int val);
  void SetComponent(unsigned int val);
  void BeginField(const char *name, const char *dtype);
  void EndField();
  void BeginCustomFieldData();
  void EndCustomFieldData();
  void AddCustomFieldData(void *data, unsigned int size);
};

class CBugstarNetwork {
public:
  CBugstarNetwork() {}
  virtual ~CBugstarNetwork() {}
  virtual unsigned int Connect(unsigned int, char *) = 0;
  virtual unsigned int Disconnect(int) = 0;
  virtual int SendBytes(int, void *, long unsigned int) = 0;
  virtual int RecvBytes(int, void *, long unsigned int) = 0;
};

class CBugstarInterface {
protected:
  CBugstarNetwork *m_network;
  unsigned int m_port;
  unsigned int m_socket;
  char m_method[BUGSTAR_METHOD_LENGTH];
  char m_user_name[BUGSTAR_NAME_LENGTH];
  char m_target_name[BUGSTAR_NAME_LENGTH];
  char m_target_ip[BUGSTAR_NAME_LENGTH];

public:
  CBugstarInterface(CBugstarNetwork *);
  virtual ~CBugstarInterface();
  int SendMsg(unsigned int msg_id, void *data, unsigned int data_size);
  void CreateBug(float x, float y, float z, char *grid, char *owner,
                 void *screen, unsigned int screen_size);

protected:
  virtual void Init();
  virtual void Term();
  virtual void ReadConfigData() = 0;
  virtual void ParseParameterLine(char *param);
  void SendData(void *data, unsigned int size);
  void RecvData(void **data, unsigned int *size);
};
