#pragma once

#include <new>
#include <stdlib.h>
#include <string.h>

template <typename Type> struct OSArray {
  unsigned int numAlloced;
  unsigned int numEntries;
  Type *dataPtr;
  OSArray();
  OSArray(const OSArray<Type> &);
  OSArray(unsigned int);
  OSArray<Type> &operator=(const OSArray<Type> &);
  ~OSArray();
  void Preallocate(unsigned int);
  void Reserve(unsigned int numItems);
  unsigned int Add(const Type &Item);
  unsigned int AddZeroed(unsigned int numToAdd);
  unsigned int AddNeg(unsigned int);
  unsigned int AddUninit(unsigned int numToAdd);
  unsigned int AddArray(const Type *Items, unsigned int count);
  void Remove(unsigned int index);
  void Remove(unsigned int index, unsigned int count);
  void RemoveUnordered(unsigned int index);
  Type Pop();
  void Clear();
  void Dealloc();
  int Find(const Type &Item);
  unsigned int n() const { return numEntries; }
  const Type &operator[](unsigned int index) const;
  Type &operator[](unsigned int index);
  const Type &Last() const;
  Type &Last();
  void Shrink();

protected:
  void CheckSize(unsigned int neededSize);
  void Realloc(unsigned int newSize);
};

// The bodies below are from their inlined copies (OALManagement); the rest are
// added as decompiled units need them.
template <typename Type> OSArray<Type>::OSArray() {
  numAlloced = 0;
  numEntries = 0;
  dataPtr = nullptr;
}

template <typename Type> OSArray<Type>::OSArray(const OSArray<Type> &other) {
  numAlloced = 0;
  numEntries = 0;
  dataPtr = NULL;
  Reserve(other.numEntries);
  // other[i]: the DWARF has operator[] const inlined here (line 30); it gives
  // arm64's loop (MobileMenu's OSArray<int> copy)
  for (unsigned int i = 0; i < other.numEntries; i++)
    Add(other[i]);
}

template <typename Type> OSArray<Type>::~OSArray() { Dealloc(); }

template <typename Type> unsigned int OSArray<Type>::Add(const Type &Item) {
  CheckSize(numEntries + 1);
  new (&dataPtr[numEntries]) Type(Item);
  numEntries++;
  return numEntries - 1;
}

template <typename Type> void OSArray<Type>::Reserve(unsigned int numItems) {
  if (numItems > numAlloced)
    Realloc(numItems);
}

template <typename Type>
unsigned int OSArray<Type>::AddArray(const Type *Items, unsigned int count) {
  CheckSize(numEntries + count);
  for (unsigned int i = 0; i < count; i++)
    (dataPtr + numEntries)[i] = Items[i];
  numEntries += count;
  return numEntries - count;
}

// from its inlined copies in ZIPFile::Initialize (LIBZipFile.cpp)
template <typename Type>
unsigned int OSArray<Type>::AddUninit(unsigned int numToAdd) {
  CheckSize(numEntries + numToAdd);
  numEntries += numToAdd;
  return numEntries - numToAdd;
}

template <typename Type>
unsigned int OSArray<Type>::AddZeroed(unsigned int numToAdd) {
  CheckSize(numEntries + numToAdd);
  memset(&dataPtr[numEntries], 0, numToAdd * sizeof(Type));
  numEntries += numToAdd;
  return numEntries - numToAdd;
}

template <typename Type> void OSArray<Type>::Remove(unsigned int index) {
  // The source as `dataPtr + index + 1` (unconfirmed spelling): arm64's
  // OALSource::UnqueueBuffers adds 8 to the first address rather than indexing
  // with a 32-bit `index + 1`
  memmove(&dataPtr[index], dataPtr + index + 1,
          (numEntries - 1 - index) * sizeof(Type));
  numEntries--;
}

// from its inlined copy in ButtonContainer<N>::Update (LIBInput.cpp)
template <typename Type>
void OSArray<Type>::Remove(unsigned int index, unsigned int count) {
  // the loop is the original's (its counter is in the DWARF, LIBArray.h:114);
  // its body is unconfirmed: the removed elements' destructors, which are
  // trivial for every OSArray here, so it leaves no code
  for (unsigned int i = 0; i < count; i++)
    dataPtr[index + i].~Type();
  memmove(&dataPtr[index], &dataPtr[index + count],
          (numEntries - index - count) * sizeof(Type));
  numEntries -= count;
}

template <typename Type>
void OSArray<Type>::RemoveUnordered(unsigned int index) {
  dataPtr[index] = *(dataPtr + numEntries - 1);
  numEntries--;
}

template <typename Type> Type OSArray<Type>::Pop() {
  Type ret = dataPtr[numEntries - 1];
  numEntries--;
  return ret;
}

template <typename Type> void OSArray<Type>::Clear() {
  for (unsigned int i = 0; i < numEntries; i++)
    dataPtr[i].~Type();
  numEntries = 0;
}

template <typename Type> void OSArray<Type>::Dealloc() {
  Clear();
  if (dataPtr) {
    free(dataPtr);
    dataPtr = nullptr;
  }
  numAlloced = 0;
}

template <typename Type> int OSArray<Type>::Find(const Type &Item) {
  for (unsigned int i = 0; i < numEntries; i++) {
    if (dataPtr[i] == Item)
      return i;
  }
  return -1;
}

template <typename Type>
const Type &OSArray<Type>::operator[](unsigned int index) const {
  return dataPtr[index];
}

template <typename Type> Type &OSArray<Type>::operator[](unsigned int index) {
  return dataPtr[index];
}

template <typename Type> Type &OSArray<Type>::Last() {
  return dataPtr[numEntries - 1];
}

template <typename Type> void OSArray<Type>::Shrink() {
  if (numAlloced != numEntries)
    Realloc(numEntries);
}

template <typename Type>
void OSArray<Type>::CheckSize(unsigned int neededSize) {
  if (neededSize > numAlloced)
    Realloc(neededSize * 4 / 3 + 3);
}

template <typename Type> void OSArray<Type>::Realloc(unsigned int newSize) {
  Type *newPtr = (Type *)malloc(newSize * sizeof(Type));

  if (dataPtr) {
    // an array of pointers copied, not a cast
    // NOLINTNEXTLINE(bugprone-bitwise-pointer-cast)
    memcpy(newPtr, dataPtr, numEntries * sizeof(Type));
    free(dataPtr);
  }

  numAlloced = newSize;
  dataPtr = newPtr;
}
