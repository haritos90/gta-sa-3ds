#pragma once

#include "../Core/dma.h"

template <typename T, int SIZE> class CStack {
public:
  CStack() : m_posn(0) {}

  void push(const T &item) {
    m_array[m_posn] = item;
    m_posn++;
  }

  int32 size() { return SIZE; }
  int32 used() { return m_posn; }

  const T &pop() {
    m_posn--;
    return m_array[m_posn];
  }

private:
  T m_array[SIZE]; // 0x0
  int32 m_posn;    // 0x40
};
