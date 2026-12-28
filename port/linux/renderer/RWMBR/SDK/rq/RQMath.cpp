#include "RQMatrix.h"
#include <string.h>

RQMatrix RQMatrix::Identity(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                            0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);

bool operator==(const RQMatrix &oneway, const RQMatrix &oranother) {
  return memcmp(oneway.arr, oranother.arr, sizeof(oneway.arr)) == 0;
}

bool operator!=(const RQMatrix &oneway, const RQMatrix &oranother) {
  return memcmp(oneway.arr, oranother.arr, sizeof(oneway.arr)) != 0;
}
