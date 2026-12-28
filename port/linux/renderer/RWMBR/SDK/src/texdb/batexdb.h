// PC's RenderWare 3.6 has no texture database (RWMBR's src/texdb): PC's
// textures come from its TXDs, read by texcreate.cpp's D3D9 reader. What the
// driver uses of it: the string hash its shader cache keys on (batexdb.cpp's,
// in glue/rwmbr_os.cpp) and TDBArray (copied from Android's batexdb.h as it
// is), the shaders' list
#pragma once

#include <stdlib.h>
#include <string.h>

#include "../../../../rwmbr_pc.h"

unsigned int HashString(const char *name);

template <typename T> struct TDBArray {
  unsigned int numAlloced; // 0x0
  unsigned int numEntries; // 0x4
  T *dataPtr;              // 0x8

  TDBArray() : numAlloced(0), numEntries(0), dataPtr(nullptr) {}
  TDBArray(int allocate) : numAlloced(0), numEntries(0), dataPtr(NULL) {
    Preallocate(allocate);
  }
  ~TDBArray() { Dealloc(); }

  void Preallocate(unsigned int additionalAmount) {
    Reserve(numEntries + additionalAmount);
  }

  void Reserve(unsigned int numItems) {
    if (numItems > numAlloced)
      Realloc(numItems, false);
  }

  unsigned int Add(const T &Item) {
    if (numAlloced < numEntries + 1)
      Realloc(numEntries + 1, true);

    dataPtr[numEntries] = Item;
    numEntries++;

    return numEntries - 1;
  }

  unsigned int AddZeroed(unsigned int numToAdd) {
    if (numAlloced < numEntries + numToAdd)
      Realloc(numEntries + numToAdd, true);

    memset(&dataPtr[numEntries], 0, numToAdd * sizeof(T));
    numEntries += numToAdd;

    return numEntries - numToAdd;
  }

  void AddArray(const T *Items, unsigned int num) {
    if (!num)
      return;

    if (numAlloced < numEntries + num)
      Realloc(numEntries + num, true);

    memmove(&dataPtr[numEntries], Items, num * sizeof(T));
    numEntries += num;
  }

  unsigned int Insert(const T &Item, unsigned int index) {
    if (numAlloced < numEntries + 1)
      Realloc(numEntries + 1, true);

    memmove(&dataPtr[index + 1], &dataPtr[index],
            (numEntries - index) * sizeof(T));
    numEntries++;
    memset(&dataPtr[index], 0, sizeof(T));
    dataPtr[index] = Item;

    return index;
  }

  void Remove(unsigned int index) {
    memmove(&dataPtr[index], &dataPtr[index] + 1,
            (numEntries - 1 - index) * sizeof(T));
    numEntries--;
  }

  void RemoveItemUnordered(const T &Item) {
    int index = Find(Item);

    if (index != -1)
      RemoveUnordered(index);
  }

  void RemoveUnordered(unsigned int index) {
    dataPtr[index] = *(dataPtr + numEntries - 1);
    numEntries--;
  }

  T &Last() { return dataPtr[numEntries - 1]; }

  void Clear() {
    for (unsigned int i = 0; i < numEntries; i++)
      dataPtr[i].~T();

    numEntries = 0;
  }

  void Dealloc() {
    Clear();

    if (dataPtr) {
      free(dataPtr);
      dataPtr = nullptr;
    }

    numAlloced = 0;
  }

  int Find(const T &Item) {
    for (unsigned int i = 0; i < numEntries; i++) {
      if (dataPtr[i] == Item)
        return i;
    }

    return -1;
  }

  int FindPointer(const T *Item) {
    if (Item < dataPtr || Item >= &dataPtr[numEntries])
      return -1;

    return Item - dataPtr;
  }

  unsigned int n() const { return numEntries; }
  T &operator[](unsigned int index) { return dataPtr[index]; }

  void Shrink() { Realloc(numEntries, false); }

protected:
  void Realloc(unsigned int minSize, bool expand) {
    unsigned int newSize = expand ? minSize * 3 / 2 + 3 : minSize;

    if (newSize != numAlloced) {
      const unsigned int mallocSize = newSize * sizeof(T);
      T *newPtr = (T *)malloc(mallocSize);

      if (dataPtr) {
        memmove(newPtr, dataPtr, numEntries * sizeof(T));
        free(dataPtr);
      }

      numAlloced = newSize;
      dataPtr = newPtr;
    }
  }
};
