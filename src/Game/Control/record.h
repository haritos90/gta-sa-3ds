#pragma once

#include "../Core/dma.h"
#include <rwcore.h>

#define MAX_PLAYBACKS 16
#define MAX_RECORDINGS 475
#define VEHICLE_RECORDING_MATRIX_SCALE                                         \
  127.0f // same as COMPRESSED_MATRIX_SCALE (matrix.h)
#define VEHICLE_RECORDING_STEER_SCALE 20.0f
#define VEHICLE_RECORDING_PEDAL_SCALE 100.0f
#define VEHICLE_RECORDING_SPEED_SCALE                                          \
  16383.5f // real name unknown: Android's getters have the literal

// SaveOrRetrieveDataForThisFrame's step (the time since four frames back, a
// quarter of it per frame) and the step it complains about, the radius it marks
// round a playback for collision with a train, RegisterRecordingFile's number
// for a name it can't read, and the most Load reads. Real names unknown:
// Android has the literals
#define VEHICLE_RECORDING_TIME_STEP_SCALE 0.25f      // real name unknown
#define VEHICLE_RECORDING_BIG_STEP 500.0f            // real name unknown
#define VEHICLE_RECORDING_TRAIN_COLLISION_RANGE 5.0f // real name unknown
#define VEHICLE_RECORDING_DEFAULT_FILE_NUMBER 850    // real name unknown
#define VEHICLE_RECORDING_MAX_FILE_SIZE 9999999      // real name unknown

class CMatrix;
class CVector;
class CVehicle;
class CVehicleRecordingStreaming;
class CVehicleStateEachFrame;

class CVehicleStateEachFrame {
public:
  UInt32 TimeInRecording;
  Int16 SpeedX;
  Int16 SpeedY;
  Int16 SpeedZ;
  Int8 Matrix_xx;
  Int8 Matrix_yx;
  Int8 Matrix_zx;
  Int8 Matrix_xy;
  Int8 Matrix_yy;
  Int8 Matrix_zy;
  Int8 SteerAngle;
  Int8 Gas;
  Int8 Brake;
  Int8 HandBrake;
  float CoorsX;
  float CoorsY;
  float CoorsZ;
  // In parentheses, a product with the getter's result multiplies by the
  // reciprocal first, as InterpolateInfoForCar does
  float GetSpeedX() { return (SpeedX / VEHICLE_RECORDING_SPEED_SCALE); }
  float GetSpeedY() { return (SpeedY / VEHICLE_RECORDING_SPEED_SCALE); }
  float GetSpeedZ() { return (SpeedZ / VEHICLE_RECORDING_SPEED_SCALE); }
  void SetSpeedX(float);
  void SetSpeedY(float);
  void SetSpeedZ(float);
};

class CVehicleRecordingStreaming {
public:
  Int32 FileNameNumber;
  UInt8 *pRecordingData;
  Int32 RecordingDataSize;
  UInt8 NumTimesUsed;
};

class CVehicleRecording {
public:
  static CVehicle *pVehicleForPlayback[MAX_PLAYBACKS];
  static UInt8 *pPlaybackBuffer[MAX_PLAYBACKS];
  static Int32 PlaybackIndex[MAX_PLAYBACKS];
  static Int32 PlaybackBufferSize[MAX_PLAYBACKS];
  static float PlaybackRunningTime[MAX_PLAYBACKS];
  static float PlaybackSpeed[MAX_PLAYBACKS];
  static bool bPlaybackGoingOn[MAX_PLAYBACKS];
  static bool bPlaybackLooped[MAX_PLAYBACKS];
  static bool bPlaybackPaused[MAX_PLAYBACKS];
  static bool bUseCarAI[MAX_PLAYBACKS];
  static UInt8 DisplayMode[MAX_PLAYBACKS];
  static Int32 PlayBackStreamingIndex[MAX_PLAYBACKS];
  static CVehicleRecordingStreaming StreamingArray[MAX_RECORDINGS];
  static Int32 NumPlayBackFiles;
  static void InitAtStartOfGame();
  static void Init();
  static void ShutDown();
  static void SaveOrRetrieveDataForThisFrame();
  static void StoreInfoForMatrix(CMatrix *, CVehicleStateEachFrame *);
  static void StoreInfoForCar(CVehicle *, CVehicleStateEachFrame *);
  static void RestoreInfoForMatrix(CMatrix &mat,
                                   CVehicleStateEachFrame *pCarState);
  static void RestoreInfoForCar(CVehicle *pCar,
                                CVehicleStateEachFrame *pCarState,
                                bool bAnimEnd);
  static void InterpolateInfoForCar(CVehicle *pCar,
                                    CVehicleStateEachFrame *pCarState,
                                    float Interp);
  static void StartPlaybackRecordedCar(CVehicle *pCar, UInt32 FileNum,
                                       bool bArgUseCarAI, bool bLooped);
  static void SetRecordingToPointClosestToCoors(Int32 C, CVector Coors);
  static void StopPlaybackRecordedCar(CVehicle *pCar);
  static void StopPlaybackWithIndex(Int32 C);
  static bool IsPlaybackGoingOnForCar(CVehicle *pCar);
  static bool IsPlaybackPausedForCar(CVehicle *pCar);
  static void SetPlaybackSpeed(CVehicle *pCar, float Speed);
  static void ChangeCarPlaybackToUseAI(CVehicle *pVeh);
  static void PausePlaybackRecordedCar(CVehicle *pCar);
  static void UnpausePlaybackRecordedCar(CVehicle *pCar);
  static void SkipToEndAndStopPlaybackRecordedCar(CVehicle *pCar);
  static void SkipForwardInRecording(CVehicle *pCar, float Dist);
  static void RenderLineSegment(Int32 &PointsStored);
  static void Render();
  static Int32 RegisterRecordingFile(const char *pFilename);
  static Int32 FindIndexWithFileNameNumber(Int32 ArgFileNameNumber);
  static Int32 GetRecordingNumber(int32);
  static void RequestRecordingFile(Int32 FileNameNo);
  static bool HasRecordingFileBeenLoaded(Int32 FileNameNo);
  static void RemoveRecordingFile(Int32 FileNameNo);
  static void Load(RwStream *pStream, Int32 Index, Int32 FileSize);
  static void SmoothRecording(Int32 Index);
  static void RemoveAllRecordingsThatArentUsed();
};
