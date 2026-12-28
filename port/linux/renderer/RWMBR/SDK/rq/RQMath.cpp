#include "RQMatrix.h"
#include <string.h>

RQMatrix RQMatrix::Identity(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                            0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);

bool operator==(const RQMatrix &oneway, const RQMatrix &oranother) {
  // a state cache: the bytes compared on purpose
  // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
  return memcmp(oneway.arr, oranother.arr, sizeof(oneway.arr)) == 0;
}

bool operator!=(const RQMatrix &oneway, const RQMatrix &oranother) {
  // a state cache: the bytes compared on purpose
  // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
  return memcmp(oneway.arr, oranother.arr, sizeof(oneway.arr)) != 0;
}
