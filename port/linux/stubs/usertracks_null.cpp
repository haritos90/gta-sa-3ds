// CAEUserRadioTrackManager (AEUserRadioTrackManager.cpp's user tracks: Windows' shell folders and its WMA and QuickTime
// decoders) with no tracks, for both audio devices, until #4460 gives the port its own
#include "Audio/AEUserRadioTrackManager.h"

#include <string.h>

CAEUserRadioTrackManager AEUserRadioTrackManager;

CAEUserRadioTrackManager::CAEUserRadioTrackManager()
{
    m_pTrackInfo = NULL;
    m_bTracksLoaded = false;
    m_bInitialised = false;
    m_nNumTracks = 0;
    memset(m_bDecoderAvailable, 0, sizeof(m_bDecoderAvailable));
    m_ThreadID = 0;
    m_hThread = NULL;
    m_nScanState = 0;
}

CAEUserRadioTrackManager::~CAEUserRadioTrackManager() {}

void CAEUserRadioTrackManager::SetScanState(Int32 state) { m_nScanState = state; }
void CAEUserRadioTrackManager::Shutdown() {}
Int32 CAEUserRadioTrackManager::GetNextTrackID() { return -1; }
Int8 CAEUserRadioTrackManager::GetPlayMode() { return 0; }
void CAEUserRadioTrackManager::SetLastTrackID(Int32) {}
bool CAEUserRadioTrackManager::InitializeUtrax() { return false; }
CAEStreamingDecoder *CAEUserRadioTrackManager::CreateDecoder(Int32) { return NULL; }
void CAEUserRadioTrackManager::CancelScan() {}
// the scan ends at once, finding nothing (3: failed, as with no "User Tracks" folder)
bool CAEUserRadioTrackManager::startUtraxThread()
{
    m_nScanState = 3;
    return true;
}
