#pragma once

#include <stdint.h>

// An integer as wide as a pointer. The DWARF has two definitions: `uint32_t` at
// line 19 in the armv7 build, `unsigned long long` at line 25 in the arm64 one,
// so the original header chose by target, armv7's first. The port chooses by
// pointer width, so x86-64 (#4659) and 64-bit Windows (_WIN64, LLP64: #4835)
// get the 64-bit one as arm64 does
#if !defined(__aarch64__) && !defined(__LP64__) && !defined(_WIN64)
typedef uint32_t u_native;

typedef int32_t s_native;
#else
typedef unsigned long long u_native;

typedef long long s_native;
#endif
