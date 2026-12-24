#ifndef GTASA_3DS_POPULATION_TALLY_H
#define GTASA_3DS_POPULATION_TALLY_H

// Frame points at which test builds time loading and the making of pedestrians and cars.
enum PortPopulationMark {
    // Radar tiles load, then CStreaming::Update runs with its model conversions
    PORT_POPULATION_LOAD,
    PORT_POPULATION_STREAM,
    PORT_POPULATION_CONVERT,
    PORT_POPULATION_CONVERTED,
    PORT_POPULATION_LOADED,
    // An unpaused frame comes to the population update
    PORT_POPULATION_FRAME,
    // Around CPopulation::Update when it may add pedestrians
    PORT_POPULATION_PEDS,
    PORT_POPULATION_PEDS_DONE,
    // Around CCarCtrl::GenerateRandomCars
    PORT_POPULATION_CARS,
    PORT_POPULATION_CARS_DONE,
};

// What became of an attempt to make a random car or a police car.
enum PortCarOutcome {
    // No road at the wanted distance and side, or its traffic density turned the car down
    PORT_CAR_NO_ROAD,
    PORT_CAR_QUIET_ROAD,
    // Something stood at the place before the car was made, or touched the car itself
    PORT_CAR_TAKEN,
    PORT_CAR_BLOCKED,
    // The road ends there or goes on into a part that is not loaded
    PORT_CAR_NO_LINK,
    // No ground under the car, or none near the height of the road
    PORT_CAR_NO_GROUND,
    // Too near while in view, or too far
    PORT_CAR_IN_VIEW,
    PORT_CAR_FAR,
    // Not coming nearer to the player
    PORT_CAR_LEAVING,
    PORT_CAR_MADE,
    PORT_CAR_OUTCOMES,
};

#ifdef GTASA_3DS_TEST_HARNESS
void PortTestPopulationMark(int mark);
void PortTestCarOutcome(int outcome, bool police);
#define PORT_POPULATION_MARK(mark) PortTestPopulationMark(mark)
#define PORT_CAR_OUTCOME(outcome, police) PortTestCarOutcome(outcome, police)
#else
#define PORT_POPULATION_MARK(mark)
#define PORT_CAR_OUTCOME(outcome, police)
#endif

// One of the PORT_UPDATE_COUNT values summed since the last snap, this frame included.
#if defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)
unsigned PortUpdateCounted(int count);
#else
static inline unsigned PortUpdateCounted(int)
{
    return 0;
}
#endif

#endif
