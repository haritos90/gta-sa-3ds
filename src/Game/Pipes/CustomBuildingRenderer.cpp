#include "CustomBuildingRenderer.h"
#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../Core/Clock.h"
#include "../Core/FileLoader.h"
#include "../Core/FileMgr.h"
#include "../Core/KeyGen.h"
#include "../RwStuff/PipelinePlugin.h"
#include "MBR/CustomBuildingPipeline.h"
#include <ctype.h>
#include <rpskin.h>
#include <string.h>
#ifndef PLATFORM_3DS
#include <unordered_set>
#endif

// The numbers left bare in this file (#4452): none counted. Named since: the
// day and night balance's times (CustomBuildingRenderer.h)

CCustomBuildingRenderer::CCustomBuildingRenderer() {}

CCustomBuildingRenderer::~CCustomBuildingRenderer() {}

RwBool CCustomBuildingRenderer::Initialise() {
  LoadPrelitOnlyModels();

  if (!CCustomBuildingPipeline::CreatePipe())
    return FALSE;

  if (!CCustomBuildingDNPipeline::CreatePipe())
    return FALSE;

  return TRUE;
}

void CCustomBuildingRenderer::Shutdown() {
  CCustomBuildingPipeline::DestroyPipe();
  CCustomBuildingDNPipeline::DestroyPipe();
}

RwBool CCustomBuildingRenderer::PluginAttach() {
  if (!CCustomBuildingDNPipeline::ExtraVertColourPluginAttach())
    return FALSE;

  return TRUE;
}

RpAtomic *CCustomBuildingRenderer::AtomicSetup(RpAtomic *pAtomic) {
  RpGeometry *pGeom = RpAtomicGetGeometry(pAtomic);

  // Fix from SilentPatch (MIT, by Silent): a skinned atomic keeps its skin
  // pipeline. A clump model whose geometry has night vertex colours, as the
  // parachute's has, was given the day-night building pipeline below in place
  // of the skin one, which draws the mesh unskinned, so the parachute never
  // showed its animations
  RxPipeline *pPipeline;
  RpAtomicGetPipeline(pAtomic, &pPipeline);
  if (pPipeline && pPipeline->pluginId == rwID_SKINPLUGIN &&
      CCustomBuildingDNPipeline::GetExtraVertColourPtr(pGeom) &&
      pGeom->preLitLum)
    return pAtomic;

  // PC has no test of the geometry's prelit flags here, only the extra vertex
  // colours
  if (CCustomBuildingDNPipeline::GetExtraVertColourPtr(pGeom) &&
      pGeom->preLitLum)
    return CCustomBuildingDNPipeline::CustomPipeAtomicSetup(pAtomic);

  return CCustomBuildingPipeline::CustomPipeAtomicSetup(pAtomic);
}

RwBool CCustomBuildingRenderer::IsCBPCPipelineAttached(RpAtomic *pAtomic) {
  const uint32 pipelineID = GetPipelineID(pAtomic);
  RpGeometry *pGeom = RpAtomicGetGeometry(pAtomic);

  if (pipelineID == CUSTOM_BUILDING_PIPE_ID ||
      pipelineID == CUSTOM_BUILDING_DN_PIPE_ID)
    return TRUE;

  if (CCustomBuildingDNPipeline::GetExtraVertColourPtr(pGeom) &&
      pGeom->preLitLum)
    return TRUE;

  return FALSE;
}

#ifndef PLATFORM_3DS
// #5993: the model keys (CKeyGen::GetUppercaseKey of their names) of
// data\prelit_buildings.dat, read by LoadPrelitOnlyModels. Real name unknown:
// new
static std::unordered_set<uint32> prelitOnlyModels;
#endif

// #5993: data\prelit_buildings.dat (sa_data_files, written by
// tools/prelit-models.py from PC 1.0's and the PS2's images), one model name a
// line, '#' or ';' starting a comment: the models SetupPrelitOnlyAtomic gives
// the building pipeline. Read once, from Initialise, before any model is
// loaded. Without the file nothing is listed, and every model is drawn as PC
// had it. Real name unknown: new
void CCustomBuildingRenderer::LoadPrelitOnlyModels() {
#ifdef PLATFORM_3DS
  return;
#else
  prelitOnlyModels.clear();
  CFileMgr::SetDir("DATA");
  s_native fid = CFileMgr::OpenFile("PRELIT_BUILDINGS.DAT", "rb");
  CFileMgr::SetDir("");
  if (!fid) {
    PortLogWarn("buildings: no data\\prelit_buildings.dat in the game's "
                "folder: the prelit-only models are lit as PC lit them "
                "(#5993)\n");
    return;
  }
  for (char *pLine = CFileLoader::LoadLine(fid); pLine != nullptr;
       pLine = CFileLoader::LoadLine(fid)) {
    pLine[strcspn(pLine, "#;")] = '\0';
    char *pEnd = pLine + strlen(pLine);
    while (pEnd > pLine && isspace((unsigned char)pEnd[-1]))
      *--pEnd = '\0';
    while (isspace((unsigned char)*pLine))
      pLine++;
    if (*pLine != '\0')
      prelitOnlyModels.insert(CKeyGen::GetUppercaseKey(pLine));
  }
  CFileMgr::CloseFile(fid);
  PortLogInfo("buildings: %u prelit-only models get the building pipeline "
              "(data\\prelit_buildings.dat, #5993)\n",
              (unsigned)prelitOnlyModels.size());
#endif
}

// #5993: PC picks a building's pipeline from its DFF (IsCBPCPipelineAttached
// above): night vertex colours, or the pipeline plugin's id. A few hundred of
// PC 1.0's world models have prelight, day colours only, and no pipeline
// plugin, so they got RenderWare's default pipeline, and CEntity's
// CreateRwObject and CObject's constructor lit them as objects (bLightObject):
// in sweet2a, Sweet's fake entrance (sweet_faux_ent, black prelight) showed
// beige where the PS2 shows it black. The PS2's DFFs give those atomics a
// building pipeline (their right-to-render plugin), so an atomic of one of
// those models (data\prelit_buildings.dat, LoadPrelitOnlyModels) that has
// prelight, no night colours and no pipeline id is given the building
// pipeline's id here, before the model info's IsCBPCPipelineAttached: it's
// drawn with its prelight as every other building is, not lit as an object.
// The models the PS2 also lights (a held cigarette, the parachute pack...)
// aren't listed and stay as PC had them. Real name unknown: new
void CCustomBuildingRenderer::SetupPrelitOnlyAtomic(RpAtomic *pAtomic,
                                                    uint32 modelKey) {
#ifdef PLATFORM_3DS
  (void)pAtomic;
  (void)modelKey;
  return;
#else
  RpGeometry *pGeom = RpAtomicGetGeometry(pAtomic);
  if (GetPipelineID(pAtomic) != 0 ||
      !(RpGeometryGetFlags(pGeom) & rpGEOMETRYPRELIT) ||
      CCustomBuildingDNPipeline::GetExtraVertColourPtr(pGeom))
    return;

  if (prelitOnlyModels.count(modelKey) != 0)
    SetPipelineID(pAtomic, CUSTOM_BUILDING_PIPE_ID);
#endif
}

void CCustomBuildingRenderer::UpdateDayNightBalanceParam() {
  float fBDN = 0.0f;
  const float minutes = CClock::GetMinutesSinceMidnight();

  // 1 is night and 0 day: night until 6:00, fading to day by 7:00, day until
  // 20:00, fading to night by 21:00
  if (minutes < BUILDING_DN_DAWN_START)
    fBDN = 1.0f;
  else if (minutes < BUILDING_DN_DAWN_END)
    fBDN = (BUILDING_DN_DAWN_END - minutes) / BUILDING_DN_FADE_MINUTES;
  else if (minutes < BUILDING_DN_DUSK_START)
    fBDN = 0.0f;
  else if (minutes < BUILDING_DN_DUSK_END)
    fBDN = 1.0f - (BUILDING_DN_DUSK_END - minutes) / BUILDING_DN_FADE_MINUTES;
  else
    fBDN = 1.0f;

  SetDayNightBalanceParam(fBDN);
}

void CCustomBuildingRenderer::Update() {
  UpdateDayNightBalanceParam();
  UpdateDNWorkingIndex(0);
}
