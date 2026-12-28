#pragma once

using tAudioEvent = int;

using tSoundReference = short;

// a volume (in dB) that is silence: CAEAudioUtility::AudioLog10's floor, and
// what the engine sets a sound or channel to for none. Real name unknown:
// Android has the literal
#define AE_VOLUME_SILENT -100.0f // real name unknown

// frequency ratios for whole semitones up and down (2 to the power of n / 12),
// as sounds' pitch shifts. Real names unknown: Android has the literals
#define AE_SEMITONES_DOWN_4 0.7937005f // real name unknown
#define AE_SEMITONES_DOWN_3 0.8408964f // real name unknown
#define AE_SEMITONES_DOWN_2 0.8908987f // real name unknown
#define AE_SEMITONES_DOWN_1 0.9438743f // real name unknown
#define AE_SEMITONES_UP_1 1.0594631f   // real name unknown
#define AE_SEMITONES_UP_2 1.122462f    // real name unknown
#define AE_SEMITONES_UP_3 1.1892071f   // real name unknown
#define AE_SEMITONES_UP_4 1.2599211f   // real name unknown
#define AE_SEMITONES_UP_5 1.3348398f   // real name unknown

// a mission audio slot's position (each coordinate) while it has none, played
// in the front end. Real name unknown
#define AE_NO_AUDIO_POSITION -1000.0f // real name unknown

// the vehicle audio types (tVehicleAudioSettings::VehicleAudioType)
enum {
  AE_CAR,
  AE_BIKE,
  AE_BMX,
  AE_BOAT,
  AE_AIRCRAFT_HELICOPTOR,
  AE_AIRCRAFT_PLANE,
  AE_AIRCRAFT_SEAPLANE,
  AE_ONE_GEAR,
  AE_TRAIN,
  AE_SPECIAL,
  AE_NO_VEHICLE
};

// the vehicle audio types for names
// (tVehicleAudioSettings::VehicleAudioTypeForName; anonymous in the DWARF,
// Code/Audio/AEBasicDefinitions.h:114)
enum {
  AE_VAT_OFFROAD,
  AE_VAT_TWO_DOOR,
  AE_VAT_SPORTS_CAR,
  AE_VAT_RIG,
  AE_VAT_STATION_WAGON,
  AE_VAT_SEDAN,
  AE_VAT_TRUCK,
  AE_VAT_FIRETRUCK,
  AE_VAT_GARBAGE_TRUCK,
  AE_VAT_STRETCH,
  AE_VAT_LOWRIDER,
  AE_VAT_VAN,
  AE_VAT_AMBULANCE,
  AE_VAT_HELICOPTER,
  AE_VAT_TAXI,
  AE_VAT_PICK_UP,
  AE_VAT_ICE_CREAM_VAN,
  AE_VAT_BUGGY,
  AE_VAT_POLICE_VAN,
  AE_VAT_BOAT,
  AE_VAT_COACH,
  AE_VAT_TANK,
  AE_VAT_CONVERTIBLE,
  AE_VAT_HEARSE,
  AE_VAT_MONSTER_TRUCK,
  AE_VAT_MOPED,
  AE_VAT_TRAM,
  AE_VAT_GOLF_CART,
  AE_VAT_PLANE,
  AE_VAT_BIKE,
  AE_VAT_QUADBIKE,
  AE_VAT_COUPE,
  AE_VAT_BULLDOZER,
  AE_VAT_FORKLIFT,
  AE_VAT_TRACTOR,
  AE_VAT_COMBINE_HARVESTER,
  AE_VAT_KART,
  AE_VAT_MOWER,
  AE_VAT_POLICE_CAR,
  AE_VAT_TRAIN,
  AE_VAT_HOVERCRAFT,
  AE_VAT_BICYCLE,
  AE_VAT_SEA_PLANE,
  AE_VAT_DINGHY,
  AE_VAT_CAMPER_VAN,
  AE_VAT_FOUR_DOOR,
  AE_VAT_END,
};
