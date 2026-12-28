#pragma once

#define AE_STREAM_KEY_SIZE                                                     \
  16 // real name unknown: the XOR key of the audio streams' bytes, used round
     // by offset

class CAEStreamTransformer {
  unsigned char key[AE_STREAM_KEY_SIZE];

public:
  CAEStreamTransformer() { Initialise(); }
  ~CAEStreamTransformer() {}
  void TransformBuffer(void *buffer, unsigned long bufferSize,
                       unsigned long virtualOffset);

private:
  void Initialise();
};
