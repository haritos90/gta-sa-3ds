// Partial: declarations are added as decompiled units need them.
#pragma once

#include "RQVector.h"
#include <string.h>

class RQMatrix;
bool operator==(const RQMatrix &a, const RQMatrix &b);

class RQMatrix {
public:
  union {
    float arr[16];
    struct {
      float f11;
      float f21;
      float f31;
      float f41;
      float f12;
      float f22;
      float f32;
      float f42;
      float f13;
      float f23;
      float f33;
      float f43;
      float f14;
      float f24;
      float f34;
      float f44;
    };
  };
  bool dirty;
  static RQMatrix Identity;
  RQMatrix() {
    f11 = 1.0f;
    f21 = 0.0f;
    f31 = 0.0f;
    f41 = 0.0f;
    f12 = 0.0f;
    f22 = 1.0f;
    f32 = 0.0f;
    f42 = 0.0f;
    f13 = 0.0f;
    f23 = 0.0f;
    f33 = 1.0f;
    f43 = 0.0f;
    f14 = 0.0f;
    f24 = 0.0f;
    f34 = 0.0f;
    f44 = 1.0f;
    dirty = true;
  }
  RQMatrix(float with11, float with21, float with31, float with41, float with12,
           float with22, float with32, float with42, float with13, float with23,
           float with33, float with43, float with14, float with24, float with34,
           float with44) {
    f11 = with11;
    f21 = with21;
    f31 = with31;
    f41 = with41;
    f12 = with12;
    f22 = with22;
    f32 = with32;
    f42 = with42;
    f13 = with13;
    f23 = with23;
    f33 = with33;
    f43 = with43;
    f14 = with14;
    f24 = with24;
    f34 = with34;
    f44 = with44;
    dirty = true;
  }
  RQMatrix(double with11, double with21, double with31, double with41,
           double with12, double with22, double with32, double with42,
           double with13, double with23, double with33, double with43,
           double with14, double with24, double with34, double with44) {
    f11 = with11;
    f21 = with21;
    f31 = with31;
    f41 = with41;
    f12 = with12;
    f22 = with22;
    f32 = with32;
    f42 = with42;
    f13 = with13;
    f23 = with23;
    f33 = with33;
    f43 = with43;
    f14 = with14;
    f24 = with24;
    f34 = with34;
    f44 = with44;
    dirty = true;
  }
  RQVector Apply(RQVector with) {
    RQVector ret;
    ret.x = with.x * f11 + with.y * f12 + with.z * f13 + with.w * f14;
    ret.y = with.x * f21 + with.y * f22 + with.z * f23 + with.w * f24;
    ret.z = with.x * f31 + with.y * f32 + with.z * f33 + with.w * f34;
    ret.w = with.x * f41 + with.y * f42 + with.z * f43 + with.w * f44;
    return ret;
  }
  RQMatrix &operator=(const RQMatrix &other) {
    memcpy(arr, other.arr, sizeof(arr));
    dirty = true;
    return *this;
  }
  RQMatrix &operator*=(const RQMatrix &other) {
    if (*this == Identity)
      memcpy(arr, other.arr, sizeof(arr));
    else {
      Set(other.f11 * f11 + other.f21 * f12 + other.f31 * f13 + other.f41 * f14,
          other.f11 * f21 + other.f21 * f22 + other.f31 * f23 + other.f41 * f24,
          other.f11 * f31 + other.f21 * f32 + other.f31 * f33 + other.f41 * f34,
          other.f11 * f41 + other.f21 * f42 + other.f31 * f43 + other.f41 * f44,
          other.f12 * f11 + other.f22 * f12 + other.f32 * f13 + other.f42 * f14,
          other.f12 * f21 + other.f22 * f22 + other.f32 * f23 + other.f42 * f24,
          other.f12 * f31 + other.f22 * f32 + other.f32 * f33 + other.f42 * f34,
          other.f12 * f41 + other.f22 * f42 + other.f32 * f43 + other.f42 * f44,
          other.f13 * f11 + other.f23 * f12 + other.f33 * f13 + other.f43 * f14,
          other.f13 * f21 + other.f23 * f22 + other.f33 * f23 + other.f43 * f24,
          other.f13 * f31 + other.f23 * f32 + other.f33 * f33 + other.f43 * f34,
          other.f13 * f41 + other.f23 * f42 + other.f33 * f43 + other.f43 * f44,
          other.f14 * f11 + other.f24 * f12 + other.f34 * f13 + other.f44 * f14,
          other.f14 * f21 + other.f24 * f22 + other.f34 * f23 + other.f44 * f24,
          other.f14 * f31 + other.f24 * f32 + other.f34 * f33 + other.f44 * f34,
          other.f14 * f41 + other.f24 * f42 + other.f34 * f43 +
              other.f44 * f44);
    }
    dirty = true;
    return *this;
  }
  void Set(float with11, float with21, float with31, float with41, float with12,
           float with22, float with32, float with42, float with13, float with23,
           float with33, float with43, float with14, float with24, float with34,
           float with44) {
    f11 = with11;
    f21 = with21;
    f31 = with31;
    f41 = with41;
    f12 = with12;
    f22 = with22;
    f32 = with32;
    f42 = with42;
    f13 = with13;
    f23 = with23;
    f33 = with33;
    f43 = with43;
    f14 = with14;
    f24 = with24;
    f34 = with34;
    f44 = with44;
    dirty = true;
  }
  void Scale3D(float x, float y, float z) {
    Set(f11 * x, f21 * y, f31 * z, f41, f12 * x, f22 * y, f32 * z, f42, f13 * x,
        f23 * y, f33 * z, f43, f14 * x, f24 * y, f34 * z, f44);
    dirty = true;
  }
  void Translate3D(float x, float y, float z) {
    f14 = f11 * x + f12 * y + f13 * z + f14;
    f24 = f21 * x + f22 * y + f23 * z + f24;
    f34 = f31 * x + f32 * y + f33 * z + f34;
    f44 = f41 * x + f42 * y + f43 * z + f44;
    dirty = true;
  }
};

// defined in RQMath.cpp
bool operator!=(const RQMatrix &a, const RQMatrix &b);
