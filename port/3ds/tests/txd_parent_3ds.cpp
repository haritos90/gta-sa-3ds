// Host test of the texture dictionary store:
// - a parent's reference count over loads that end, fail or are cancelled
// - a dictionary opened by name while the game is closing
#include "Core/KeyGen.h"
#include "Renderer/MissingAssets.h"
#include "Renderer/Streaming.h"
#include "RwStuff/TxdLoad.h"
#include "RwStuff/TxdStore.h"

#include "lookup_3ds.h"
#include "texcache_3ds.h"

#include <stdio.h>
#include <stdlib.h>

namespace {

int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL line %d: %s\n", __LINE__, #condition); failures++; } } while (0)

// The parent pointer that the store registers follows the dictionary itself
const int PLUGIN_OFFSET = sizeof(RwTexDictionary);

int dictionaries;
bool readFails;
int partsLeft;
int removedModels;
int lastRemoved;
bool exiting;
// Tries to open a file by name, and how many of them fail first
int opens;
int failingOpens;
int fatalMessages;

RwTexDictionary *NewDictionary()
{
    dictionaries++;
    return (RwTexDictionary *)calloc(1, sizeof(RwTexDictionary) + sizeof(void *));
}

}  // namespace

extern "C" {
RwBool RwStreamClose(RwStream *, void *) { return TRUE; }
RwBool RwStreamFindChunk(RwStream *, RwUInt32, RwUInt32 *, RwUInt32 *) { return TRUE; }
RwTexDictionary *RwTexDictionaryCreate(void) { return NewDictionary(); }
RwBool RwTexDictionaryDestroy(RwTexDictionary *dictionary)
{
    dictionaries--;
    free(dictionary);
    return TRUE;
}
RwTexture *RwTexDictionaryFindNamedTexture(RwTexDictionary *, const RwChar *) { return NULL; }
const RwTexDictionary *RwTexDictionaryForAllTextures(const RwTexDictionary *dictionary, RwTextureCallBack, void *)
{
    return dictionary;
}
RwTexDictionary *RwTexDictionaryGetCurrent(void) { return NULL; }
RwInt32 RwTexDictionaryRegisterPlugin(RwInt32, RwUInt32, RwPluginObjectConstructor, RwPluginObjectDestructor,
                                      RwPluginObjectCopy)
{
    return PLUGIN_OFFSET;
}
RwTexture *RwTexDictionaryRemoveTexture(RwTexture *texture) { return texture; }
RwTexDictionary *RwTexDictionarySetCurrent(RwTexDictionary *dictionary) { return dictionary; }
RwBool RwTextureDestroy(RwTexture *) { return TRUE; }
RwBool RwTextureSetFindCallBack(RwTextureCallBackFind) { return TRUE; }
RwBool RwTextureSetReadCallBack(RwTextureCallBackRead) { return TRUE; }
}

RwTexDictionary *RwTexDictionaryGtaStreamRead(RwStream *) { return readFails ? NULL : NewDictionary(); }
RwTexDictionary *RwTexDictionaryGtaStreamRead1(RwStream *) { return readFails ? NULL : NewDictionary(); }
RwTexDictionary *RwTexDictionaryGtaStreamRead2(RwStream *, RwTexDictionary *dictionary)
{
    if (!readFails)
        return dictionary;
    RwTexDictionaryDestroy(dictionary);
    return NULL;
}
RwTexDictionary *RwTexDictionaryGtaStreamReadBegin(RwStream *) { return readFails ? NULL : NewDictionary(); }
RwTexDictionary *RwTexDictionaryGtaStreamReadSome(RwStream *stream, RwTexDictionary *dictionary, RwUInt32,
                                                  RwInt32 *remaining)
{
    *remaining = --partsLeft;
    return RwTexDictionaryGtaStreamRead2(stream, dictionary);
}

void PortLookupAdd(int, uint32_t, int) {}
void PortLookupDrop(int) {}
void PortLookupFind(int, uint32_t, int, int *, int *) {}
bool PortLookupReady(int) { return false; }
bool PortLookupStart(int, int) { return false; }
bool PortLookupWanted(int) { return false; }
RwStream *PortTexCacheOpenTxd(const char *)
{
    static RwStream stream;
    return opens++ < failingOpens ? NULL : &stream;
}
bool PortSuspendExiting() { return exiting; }
void psFatalErrorMessage(const char *) { fatalMessages++; }
RwTexDictionary *MissingAssetsParentTxd() { return NULL; }
RwTexture *MissingAssetsCheckerTexture() { return NULL; }
uint32 CKeyGen::GetUppercaseKey(const char *) { return 1; }
bool CStreaming::IsTxdUsedByRequestedModels(int32) { return false; }
void CStreaming::RemoveModel(int32 index)
{
    removedModels++;
    lastRemoved = index - RESOURCE_ID_TXD;
}

namespace {

// Loads as streaming does, part by part; returns false after a failed part
bool LoadInParts(int32 txd, int parts, int failingPart)
{
    partsLeft = parts;
    readFails = failingPart == 0;
    if (!CTxdStore::StartLoadTxdParts(txd, NULL))
        return false;
    for (int part = 1;; part++) {
        readFails = part == failingPart;
        int32 done = CTxdStore::ContinueLoadTxdParts(txd, NULL, 1);
        if (done < 0)
            return false;
        if (done > 0)
            break;
    }
    readFails = failingPart > parts;
    return CTxdStore::FinishLoadTxd(txd, NULL);
}

void TestParts(int32 parent, int32 child)
{
    // A finished load takes one reference, and the removal gives it back
    CHECK(LoadInParts(child, 3, -1) && CTxdStore::GetNumRefs(parent) == 2);
    CTxdStore::RemoveTxd(child);
    CHECK(CTxdStore::GetNumRefs(parent) == 1);

    // Streaming removes the dictionary after every failure, whatever the part
    for (int failingPart = 0; failingPart <= 4; failingPart++) {
        CHECK(!LoadInParts(child, 3, failingPart));
        CHECK(CTxdStore::GetTxd(child) == NULL && CTxdStore::GetNumRefs(parent) == 1);
        CTxdStore::RemoveTxd(child);
        CHECK(CTxdStore::GetNumRefs(parent) == 1);
    }

    // A load that is cancelled before its last part
    readFails = false;
    partsLeft = 3;
    CHECK(CTxdStore::StartLoadTxdParts(child, NULL) && CTxdStore::ContinueLoadTxdParts(child, NULL, 1) == 0);
    CTxdStore::RemoveTxd(child);
    CHECK(CTxdStore::GetTxd(child) == NULL && CTxdStore::GetNumRefs(parent) == 1);
}

void TestWholeAndLargeFiles(int32 parent, int32 child)
{
    readFails = false;
    CHECK(CTxdStore::LoadTxd(child, (RwStream *)NULL) && CTxdStore::GetNumRefs(parent) == 2);
    CTxdStore::RemoveTxd(child);
    CHECK(CTxdStore::GetNumRefs(parent) == 1);
    readFails = true;
    CHECK(!CTxdStore::LoadTxd(child, (RwStream *)NULL));
    CTxdStore::RemoveTxd(child);
    CHECK(CTxdStore::GetNumRefs(parent) == 1);

    // The second half of a large file fails, or never comes
    for (int cancelled = 0; cancelled < 2; cancelled++) {
        readFails = false;
        CHECK(CTxdStore::StartLoadTxd(child, NULL));
        readFails = true;
        CHECK(cancelled || !CTxdStore::FinishLoadTxd(child, NULL));
        CTxdStore::RemoveTxd(child);
        CHECK(CTxdStore::GetNumRefs(parent) == 1);
    }
}

void TestStandIn(int32 parent, int32 child)
{
    // The stand-in of a file that failed holds the parent as the file would
    readFails = true;
    CHECK(!CTxdStore::LoadTxd(child, (RwStream *)NULL));
    CTxdStore::RemoveTxd(child);
    CTxdStore::CreateStandIn(child);
    CHECK(CTxdStore::GetNumRefs(parent) == 2);
    CTxdStore::RemoveTxd(child);
    CHECK(CTxdStore::GetNumRefs(parent) == 1);
}

void TestOtherSlots(int32 parent, int32 child)
{
    // Failures of one dictionary leave the reference of its neighbours alone
    int32 others[20];
    readFails = false;
    for (int i = 0; i < 20; i++) {
        others[i] = CTxdStore::AddTxdSlot("other");
        CTxdStore::SetParentTxdSlot(others[i], parent);
        CHECK(CTxdStore::LoadTxd(others[i], (RwStream *)NULL));
    }
    CHECK(CTxdStore::GetNumRefs(parent) == 21);
    for (int i = 0; i < 40; i++) {
        CHECK(!LoadInParts(child, 2, 1));
        CTxdStore::RemoveTxd(child);
    }
    CHECK(CTxdStore::GetNumRefs(parent) == 21);
    for (int i = 0; i < 20; i++) {
        CTxdStore::RemoveTxd(others[i]);
        CHECK(CTxdStore::GetNumRefs(parent) == 20 - i);
    }

    // A slot used again starts without the reference of its last owner
    readFails = false;
    CHECK(CTxdStore::LoadTxd(others[7], (RwStream *)NULL) && CTxdStore::GetNumRefs(parent) == 2);
    CTxdStore::RemoveTxdSlot(others[7]);
    int32 again = -1;
    for (int i = 0; i < TXDSTORE_SIZE && again != others[7]; i++)
        again = CTxdStore::AddTxdSlot("again");
    CHECK(again == others[7]);
    CTxdStore::SetParentTxdSlot(again, parent);
    int32 before = CTxdStore::GetNumRefs(parent);
    CHECK(!LoadInParts(again, 2, 1));
    CTxdStore::RemoveTxd(again);
    CHECK(CTxdStore::GetNumRefs(parent) == before);
    while (CTxdStore::GetNumRefs(parent) > 1)
        CTxdStore::RemoveRefWithoutDelete(parent);
}

bool LoadByName(int32 txd, int failing)
{
    opens = 0;
    failingOpens = failing;
    readFails = false;
    return CTxdStore::LoadTxd(txd, "name.txd");
}

void TestCloseDuringLoadByName(int32 txd)
{
    // The rest of the frame that finds the close draws with this dictionary
    exiting = true;
    CHECK(LoadByName(txd, 0) && opens == 1 && CTxdStore::GetTxd(txd) != NULL);
    CTxdStore::RemoveTxd(txd);
    // A file that does not open is not tried again, and stops nothing with a message
    CHECK(!LoadByName(txd, 1) && opens == 1 && CTxdStore::GetTxd(txd) == NULL);
    CTxdStore::RemoveTxd(txd);

    exiting = false;
    CHECK(LoadByName(txd, 3) && opens == 4);
    CTxdStore::RemoveTxd(txd);
    CHECK(fatalMessages == 0 && !LoadByName(txd, 1000) && opens == 16 && fatalMessages == 1);
    CTxdStore::RemoveTxd(txd);
}

}  // namespace

int main()
{
    CTxdStore::PluginAttach();
    CTxdStore::Initialise();
    int32 parent = CTxdStore::AddTxdSlot("parent");
    int32 child = CTxdStore::AddTxdSlot("child");
    CTxdStore::SetParentTxdSlot(child, parent);
    CHECK(CTxdStore::LoadTxd(parent, (RwStream *)NULL));
    // Another user of the parent, so a reference lost by the child would unload it from under that user
    CTxdStore::AddRef(parent);

    TestParts(parent, child);
    TestWholeAndLargeFiles(parent, child);
    TestStandIn(parent, child);
    TestOtherSlots(parent, child);
    TestCloseDuringLoadByName(child);
    CHECK(removedModels == 0 && dictionaries == 1);

    // Without that user, the last child to leave lets the parent go
    CTxdStore::RemoveRefWithoutDelete(parent);
    readFails = false;
    CHECK(CTxdStore::LoadTxd(child, (RwStream *)NULL));
    CTxdStore::RemoveTxd(child);
    CHECK(removedModels == 1 && lastRemoved == parent);

    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("all dictionary parent checks passed\n");
    return 0;
}
