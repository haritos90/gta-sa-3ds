// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include <stddef.h>

class CMemoryHeap;

// CMemoryHeap's layout. Real names unknown: Android has the literals
#define HEAP_BLOCK_ALIGNMENT                                                   \
  16 // real name unknown: every block's size is rounded up to this
#define HEAP_BLOCK_ALIGNMENT_SHIFT                                             \
  4 // real name unknown: log2 of HEAP_BLOCK_ALIGNMENT, a size's common size
    // list
#define NUM_COMMON_SIZES                                                       \
  64 // real name unknown: m_pCommonSizes' free lists, one per multiple of 16
     // bytes
#define MAX_COMMON_SIZE                                                        \
  (NUM_COMMON_SIZES *                                                          \
   HEAP_BLOCK_ALIGNMENT) // real name unknown: 1024, the largest one
#define HEAP_END_FREE_BLOCK_SIZE                                               \
  0x7fffffff // real name unknown: the free list's end marker, larger than any
             // block
#define HEAP_NUM_MEM_IDS                                                       \
  20 // real name unknown: the ids IntegrityCheck totals the blocks of
     // (HeapBlockDesc::refId)
#define HEAP_MAP_LINE_LENGTH                                                   \
  64 // real name unknown: ParseHeap's blocks per line of heap.txt (1K of the
     // heap)
#define HEAP_RESTRICTED_MOVE_MAX_GROWTH                                        \
  1.25f // real name unknown: WhereShouldMemoryMove's largest new block, in
        // sizes

struct HeapBlockDesc {
  size_t blockSize;            // 0x0
  uint8 isAllocated;           // 0x4
  uint8 pad;                   // 0x5
  int16 refId;                 // 0x6
  uint32 m_debugInfo;          // 0x8
  HeapBlockDesc *m_pPrevBlock; // 0xc
};

struct HeapFreeBlockDesc {
  HeapBlockDesc hb;                    // 0x0
  HeapFreeBlockDesc *m_pNextFreeBlock; // 0x10
  HeapFreeBlockDesc *m_pPrevFreeBlock; // 0x14
  HeapFreeBlockDesc *FindSmallestFreeBlock(int32 size);
  void InsertHeapFreeBlock(HeapFreeBlockDesc *pBlock);
  void InsertOrderedHeapFreeBlock(HeapFreeBlockDesc *pBlock);
  void RemoveHeapFreeBlock();
  void ReplaceHeapFreeBlock(HeapFreeBlockDesc *pBlock);
};

struct CommonSize {
  HeapFreeBlockDesc m_startBlock; // 0x0
  HeapFreeBlockDesc m_endBlock;   // 0x18
  int32 m_size;                   // 0x30
  int32 m_count;                  // 0x34
  int32 m_free;                   // 0x38
  void Init(int32 size);
  HeapBlockDesc *Malloc();
  void Free(HeapFreeBlockDesc *pData);
  // libGTASA's DWARF declares this (MemoryHeap.h:68); no libGTASA unit defines
  // it
  void PreAlloc(CMemoryHeap &, int32);
};

class CMemoryHeap {
  uint8 *m_pHeap;                     // 0x0
  HeapBlockDesc *m_pHeapEnd;          // 0x4
  HeapFreeBlockDesc m_startFreeBlock; // 0x8
  HeapFreeBlockDesc m_endFreeBlock;   // 0x20
  CommonSize *m_pCommonSizes;         // 0x38
  bool m_restrictMemoryMove;          // 0x3c
  int32 m_memUsed;                    // 0x40
  int32 m_id;                         // 0x44

public:
  CMemoryHeap();
  void Init(void *pBuffer, size_t size, bool bIncludeCommonSizes);
  void Shutdown();
  void PrintMemoryLeaks();
  void *Malloc(size_t size);
  void Free(void *pMem);
  void *Realloc(void *pMem, size_t size);
  void *GetHeapBase() const { return m_pHeap; }
  void *GetHeapEnd() const { return m_pHeapEnd; }
  void *MoveMemory(void *pMem);
  void *MoveMemory(void *pMem, void **ppMemAlign, int32 align);
  void SetRestrictMemoryMove(bool bRestrict) {
    m_restrictMemoryMove = bRestrict;
  }
  // libGTASA's DWARF declares this (MemoryHeap.h:100); no libGTASA unit defines
  // it
  int32 GetMemoryUsed();
  void SetMemId(int32 id) { m_id = id; }
  void IntegrityCheck() const;
  void ParseHeap() const;
  int32 GetSizeOfHoles() const;
  int32 GetLargestFreeBlock() const {
    return (int32)m_endFreeBlock.m_pPrevFreeBlock->hb.blockSize;
  }

private:
  HeapFreeBlockDesc *AppendFreeBlocks(HeapFreeBlockDesc *pBlock);
  void FillInBlockData(HeapBlockDesc *pBlock, HeapBlockDesc *pNextBlock,
                       const size_t size);
  void RegisterMalloc(HeapBlockDesc *pBlock);
  void RegisterFree(HeapFreeBlockDesc *pBlock);
  static void SetDebugInfo(void *pMem, uint32 info);
  static uint32 GetDebugInfo(void *pMem);
  char *MoveHeapBlock(HeapFreeBlockDesc *pNewBlock, HeapBlockDesc *pOldBlock);
  HeapFreeBlockDesc *WhereShouldMemoryMove(void *pMem);

public:
  // In the class, as libGTASA's DWARF has them (MemoryHeap.h:126-129). They
  // read the block through GetHeapBlockFromMemPtr, which is defined after them
  // (:131): libGTASA's line table has GetBlockId's code at :129 columns 53 and
  // 83, 30 apart, the length of "GetHeapBlockFromMemPtr(pMem)->". The helper
  // has no line row or inline record of its own anywhere in libGTASA, though
  // PC's MemoryHeap.obj has its copy. GetMemorySize, which libGTASA never uses,
  // is written the same way. Inlining that later body makes cl 13 hold the
  // three a pass, so their copies come after CStack<int, 16>'s and ahead of
  // InternalRealloc (72f610-72f630), as the original's do
  static int32 GetMemorySize(void *pMem) {
    return (int32)GetHeapBlockFromMemPtr(pMem)->blockSize;
  }
  static int32 GetBlockSize(void *pMem) {
    return (int32)(GetHeapBlockFromMemPtr(pMem)->blockSize +
                   sizeof(HeapBlockDesc));
  }
  static int32 GetBlockId(void *pMem) {
    return GetHeapBlockFromMemPtr(pMem)->refId;
  }

private:
  // the DWARF's (Android's header has neither): their copies are
  // MemoryHeap.cpp's 72e730 and 72e750
  static HeapBlockDesc *GetHeapBlockFromMemPtr(void *pMem) {
    return (HeapBlockDesc *)pMem - 1;
  }
  static void *GetMemPtrFromHeapBlock(HeapBlockDesc *p) { return p + 1; }
  static HeapFreeBlockDesc *GetHeapFreeBlockFromMemPtr(void *pMem) {
    return (HeapFreeBlockDesc *)((HeapBlockDesc *)pMem - 1);
  }
  static HeapBlockDesc *GetNextHeapBlock(HeapBlockDesc *pB) {
    return (HeapBlockDesc *)((uint8 *)pB + pB->blockSize +
                             sizeof(HeapBlockDesc));
  }
};
