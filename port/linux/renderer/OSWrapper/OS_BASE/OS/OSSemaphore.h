// Partial: declarations are added as decompiled units need them.
#pragma once

using OSSemaphore = void *;

// defined in OS_AND/ANDThread.cpp; this header declaring them is unconfirmed
OSSemaphore OS_SemaphoreCreate();
void OS_SemaphoreDelete(OSSemaphore toDelete);
void OS_SemaphorePost(OSSemaphore onSem);
void OS_SemaphoreWait(OSSemaphore forSem);
