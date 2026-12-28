#include "EventSources.h"
#include "../Peds/Ped.h"
#include "../Peds/PedIntelligence.h"
#include "Events.h"

// Who the event's source is to the ped it acts on: a ped threatening it, a
// friendly ped, any other player (IsPlayer's 1 is EVENT_SOURCE_PLAYER), or
// EVENT_SOURCE_UNDEFINED for any other ped or no ped at all
int CEventSource::ComputeEventSourceType(const CEvent &event,
                                         const CPed &pedActedOnByEvent) {
  int iSourceType = EVENT_SOURCE_UNDEFINED;

  const CEntity *pEntityCreatedEvent = event.GetSourceEntity();
  if (pEntityCreatedEvent &&
      pEntityCreatedEvent->GetType() == ENTITY_TYPE_PED) {
    const CPed *pPedCreatedEvent = (const CPed *)pEntityCreatedEvent;

    const CPedIntelligence *pPedIntelligence =
        pedActedOnByEvent.GetPedIntelligence();

    if (pPedIntelligence->IsThreatenedBy(*pPedCreatedEvent))
      iSourceType = EVENT_SOURCE_THREAT;
    else if (pPedIntelligence->IsFriendlyWith(*pPedCreatedEvent))
      iSourceType = EVENT_SOURCE_FRIEND;
    else if (pPedCreatedEvent->IsPlayer())
      iSourceType = EVENT_SOURCE_PLAYER;
  }
  return iSourceType;
}
