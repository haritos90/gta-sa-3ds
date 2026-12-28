#pragma once

#include "../Core/dma.h"
#include "../Maths/Vector.h"

// an audio zone's name (m_Name's characters). Real name unknown: Android has
// the literal
#define AUDIO_ZONE_NAME_LENGTH 8 // real name unknown
// CAudioBox keeps its corners as Int16 eighths of a unit. Real name unknown:
// Android has the literal
#define AUDIO_BOX_COORD_SCALE 8.0f // real name unknown
// the audio spheres and boxes CAudioZones can hold, and how many of each can be
// active at once. Real names unknown: Android has the literals
#define NUM_AUDIO_SPHERES 3       // real name unknown
#define NUM_AUDIO_BOXES 158       // real name unknown
#define NUM_ACTIVE_AUDIO_ZONES 10 // real name unknown

class CAudioZoneData {
public:
  char m_Name[AUDIO_ZONE_NAME_LENGTH];
  Int16 m_Sound;
  Int16 m_bActive : 1;
};

class CAudioSphere : public CAudioZoneData {
public:
  CVector m_Coors;
  float m_Range;
};

class CAudioBox : public CAudioZoneData {
public:
  Int16 m_iMinX;
  Int16 m_iMinY;
  Int16 m_iMinZ;
  Int16 m_iMaxX;
  Int16 m_iMaxY;
  Int16 m_iMaxZ;
  float GetMinX() { return m_iMinX / AUDIO_BOX_COORD_SCALE; }
  float GetMinY() { return m_iMinY / AUDIO_BOX_COORD_SCALE; }
  float GetMinZ() { return m_iMinZ / AUDIO_BOX_COORD_SCALE; }
  float GetMaxX() { return m_iMaxX / AUDIO_BOX_COORD_SCALE; }
  float GetMaxY() { return m_iMaxY / AUDIO_BOX_COORD_SCALE; }
  float GetMaxZ() { return m_iMaxZ / AUDIO_BOX_COORD_SCALE; }
  CVector GetMinCoors();
  CVector GetMaxCoors();
  void SetMinCoors(CVector Val) {
    m_iMinX = Val.x * AUDIO_BOX_COORD_SCALE;
    m_iMinY = Val.y * AUDIO_BOX_COORD_SCALE;
    m_iMinZ = Val.z * AUDIO_BOX_COORD_SCALE;
  }
  void SetMaxCoors(CVector Val) {
    m_iMaxX = Val.x * AUDIO_BOX_COORD_SCALE;
    m_iMaxY = Val.y * AUDIO_BOX_COORD_SCALE;
    m_iMaxZ = Val.z * AUDIO_BOX_COORD_SCALE;
  }
};

class CAudioZones {
public:
  static CAudioSphere m_aSpheres[NUM_AUDIO_SPHERES];
  static CAudioBox m_aBoxes[NUM_AUDIO_BOXES];
  static Int32 m_NumSpheres;
  static Int32 m_NumBoxes;
  static Int32 m_NumActiveSpheres;
  static Int32 m_NumActiveBoxes;
  static Int32 m_aActiveSpheres[NUM_ACTIVE_AUDIO_ZONES];
  static Int32 m_aActiveBoxes[NUM_ACTIVE_AUDIO_ZONES];
  static bool m_bRenderAudioZones;
  static void Init();
  static void Update(bool bForceUpdate, CVector TestCoors);
  static void RegisterAudioSphere(char *pName, Int32 Sound, bool bActive,
                                  float CoorsX, float CoorsY, float CoorsZ,
                                  float Range);
  static void RegisterAudioBox(char *pName, Int32 Sound, bool bActive,
                               float MinCoorsX, float MinCoorsY,
                               float MinCoorsZ, float MaxCoorsX,
                               float MaxCoorsY, float MaxCoorsZ);
  static void SwitchAudioZone(char *pName, bool bNewActive);
};

// the audio zones' sounds (m_Sound of the spheres and boxes): from the DWARF,
// an anonymous enum (audiozones.h:100), as Android's audiozones.h has it
enum {
  AZ_DESERT,
  AZ_GRASSLAND,
  AZ_FORREST,
  AZ_CITY,
  AZ_BISTRO,
  AZ_BEACHPARTY,
  AZ_HOUSEPARTY,
  AZ_SFHUB,
  AZ_REFINERY,
  AZ_AIRPORT,
  AZ_AWARDCEREMONY,
  AZ_MUSAK,
  AZ_SHIPDECK,
  AZ_LOUD,
  AZ_ROOM,
  AZ_RADIOROOM,
  AZ_CRACKLAB,
  AZ_CASINO,
  AZ_HOSPITAL,
  AZ_AREA69,
  AZ_ABATTOIR,
  AZ_SEVEN11,
  AZ_AIRPORTINTERIOR,
  AZ_DAMGENERATORSINTERIOR,
  AZ_OFFTRACKBETTING,
  AZ_OFFICE,
  AZ_HOUSE,
  AZ_GYM,
  AZ_BAR,
  AZ_CLUB,
  AZ_RADIO,
  AZ_HIFI,
  AZ_MOTEL,
  AZ_CELLBLOCK,
  AZ_PLEASUREDOMES,
  AZ_STORE,
  AZ_JETINT,
  AZ_COUNTRYBAR,
  AZ_TRAILERINT,
  AZ_POICESTATION,
  AZ_BONDAGE,
  AZ_STADIUM,
  AZ_HIPHOPSTORE,
  AZ_COOLSTORE,
  AZ_FASTFOOD,
  AZ_DINER,
  AZ_RADIOSTORE,
  AZ_SEXSHOP,
  AZ_AMMUNATION,
  AZ_GARAGE,
  AZ_WAREHOUSE,
  AZ_CARGOJETINT,
  AZ_RADIO_CLASSIC_HIP_HOP,
  AZ_RADIO_COUNTRY,
  AZ_RADIO_CLASSIC_ROCK,
  AZ_RADIO_DISCO_FUNK_SOUL,
  AZ_RADIO_HOUSE_CLASSICS,
  AZ_RADIO_MODERN_HIP_HOP,
  AZ_RADIO_MODERN_ROCK,
  AZ_RADIO_NEW_JACK_SWING,
  AZ_RADIO_REGGAE,
  AZ_RADIO_RARE_GROOVE,
  AZ_RADIO_TALK,
  AZ_RADIO_POLICE,
  AZ_ELECTRICAL_STORE,
  AZ_VIDEOGAME,
  AZ_STRIP_CLUB,
  AZ_STRIP_CLUB2,
};
