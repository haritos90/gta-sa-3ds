// PC: the render queue's backend, chosen at start-up (RQBackend.h, #4685): the
// backends linked in, the selected one's table, and the dispatchers through
// which the common code calls it. Not Android's.
#include "RQBackend.h"
#include "../../../../platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "rq_backends.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

RQBackend rqBackend;

// GTASA_RQ_BACKENDS: RQ_BACKEND(name, prefix) for each set linked in
// (port/linux/CMakeLists.txt)
#define RQ_BACKEND(name, prefix)                                               \
  extern "C" void prefix##RQBackendFill(RQBackend *table);
GTASA_RQ_BACKENDS
#undef RQ_BACKEND

namespace {

struct Linked {
  const char *name;
  void (*fill)(RQBackend *table);
};

const Linked linked[] = {
#define RQ_BACKEND(name, prefix) {name, prefix##RQBackendFill},
    GTASA_RQ_BACKENDS
#undef RQ_BACKEND
};

const Linked *selected;

const Linked *Find(const char *name) {
  for (unsigned i = 0; i < sizeof(linked) / sizeof(linked[0]); i++)
    if (strcmp(linked[i].name, name) == 0)
      return &linked[i];
  return nullptr;
}

// the first linked if none was selected (a start that skipped the selection,
// the render check)
void Need() {
  if (!selected)
    RQSelectBackend(linked[0].name);
}

} // namespace

bool RQHasBackend(const char *name) { return Find(name) != nullptr; }

bool RQSelectBackend(const char *name) {
  const Linked *backend = Find(name);
  if (!backend)
    return false;
  if (backend == selected)
    return true;
  if (renderQueue)
    return false; // the queue runs on the one it started with
  memset(&rqBackend, 0, sizeof(rqBackend));
  backend->fill(&rqBackend);
  selected = backend;
  if (getenv("GTASA_PORT_TRACE"))
    PortLogInfo("renderer: render queue backend %s (%s)\n", backend->name,
                rqBackend.description);
  return true;
}

bool RQBackendWantsVulkanWindow() {
  Need();
  return rqBackend.vulkanWindow;
}

bool RQBackendWantsMetalWindow() {
  Need();
  return rqBackend.metalWindow;
}

const char *RQSelectedBackend() {
  Need();
  return selected->name;
}

#if defined(RQ_SINGLE_BACKEND)
// one backend linked as it is (RQBackend.h): the set's own functions are the
// entries, and its commands are in the table from the start (no dispatcher's
// call selects it first)
namespace {
struct SelectTheOne {
  SelectTheOne() { Need(); }
} selectTheOne;
} // namespace
#else
#define RQBACKEND_ENTRY(field, ret, function, params, args)                    \
  ret function params {                                                        \
    Need();                                                                    \
    return rqBackend.field args;                                               \
  }
RQBACKEND_ENTRIES
#undef RQBACKEND_ENTRY
#endif
