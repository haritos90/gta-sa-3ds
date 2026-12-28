#pragma once

class CEvent;
class CPed;

class CEventSource {
public:
  // The DWARF's anonymous enum in CEventSource (EventSources.h:11): what
  // ComputeEventSourceType returns
  enum {
    EVENT_SOURCE_UNDEFINED,
    EVENT_SOURCE_PLAYER,
    EVENT_SOURCE_FRIEND,
    EVENT_SOURCE_THREAT,
    MAX_NUM_EVENT_SOURCES,
  };
  CEventSource();
  ~CEventSource();
  static int ComputeEventSourceType(const CEvent &event,
                                    const CPed &pedActedOnByEvent);
};
