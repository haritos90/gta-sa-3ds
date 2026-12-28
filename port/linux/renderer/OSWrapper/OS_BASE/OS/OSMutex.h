// Partial: declarations are added as decompiled units need them.
#pragma once

using OSMutex = void *;

// defined in OS_AND/ANDThread.cpp; this header declaring them is unconfirmed
OSMutex OS_MutexCreate(const char *name);
void OS_MutexDelete(OSMutex toDelete);
void OS_MutexObtain(OSMutex onMutex);
void OS_MutexRelease(OSMutex fromMutex);
