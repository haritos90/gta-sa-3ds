/********************************************************************
 *                                                                  *
 * THIS FILE IS PART OF THE OggVorbis SOFTWARE CODEC SOURCE CODE.   *
 * USE, DISTRIBUTION AND REPRODUCTION OF THIS LIBRARY SOURCE IS     *
 * GOVERNED BY A BSD-STYLE SOURCE LICENSE INCLUDED WITH THIS SOURCE *
 * IN 'COPYING'. PLEASE READ THESE TERMS BEFORE DISTRIBUTING.       *
 *                                                                  *
 * THE OggVorbis SOURCE CODE IS (C) COPYRIGHT 1994-2015             *
 * by the Xiph.Org Foundation https://xiph.org/                     *
 *                                                                  *
 ********************************************************************

 function: basic shared codebook operations

 ********************************************************************/

#ifndef _V_CODEBOOK_H_
#define _V_CODEBOOK_H_

#include <string.h>
#include <ogg/ogg.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Packed uint16_t primary LSB LUT entry layout (up to 9-bit prefix):
 * - bits [3..0]: codeword length 1..9 on direct hit, or 0 on tree miss
 * - bit  [4]:    zero-vector flag when valuelist vector is all zeros
 * - bits [15..5]: packed entry index (0..511, length-ordered) on hit
 * - bits [15..4]: subtree root node index in dec_tree on miss */
#define VORBIS_DEC_LUT_MAX_BITS 9
#define VORBIS_DEC_LUT_LEN_MASK 0x000fu
#define VORBIS_DEC_LUT_ZERO_BIT 0x0010u
#define VORBIS_DEC_LUT_ENTRY_SHIFT 5

/* This structure encapsulates huffman and VQ style encoding books; it
   doesn't do anything specific to either.

   valuelist/quantlist are nonNULL (and q_* significant) only if
   there's entry->value mapping to be done.

   If encode-side mapping must be done (and thus the entry needs to be
   hunted), the auxiliary encode pointer will point to a decision
   tree.  This is true of both VQ and huffman, but is mostly useful
   with VQ.

*/

typedef struct static_codebook{
  long   dim;           /* codebook dimensions (elements per vector) */
  long   entries;       /* codebook entries */
  char  *lengthlist;    /* codeword lengths in bits */

  /* mapping ***************************************************************/
  int    maptype;       /* 0=none
                           1=implicitly populated values from map column
                           2=listed arbitrary values */

  /* The below does a linear, single monotonic sequence mapping. */
  long     q_min;       /* packed 32 bit float; quant value 0 maps to minval */
  long     q_delta;     /* packed 32 bit float; val 1 - val 0 == delta */
  int      q_quant;     /* bits: 0 < quant <= 16 */
  int      q_sequencep; /* bitflag */

  long     *quantlist;  /* map == 1: (int)(entries^(1/dim)) element column map
                           map == 2: list of dim*entries quantized entry vals
                        */
  int allocedp;
} static_codebook;

typedef struct codebook{
  long dim;           /* codebook dimensions (elements per vector) */
  long entries;       /* codebook entries */
  long used_entries;  /* populated codebook entries */
  const static_codebook *c;

  /* for encode, the below are entry-ordered, fully populated */
  /* for decode, short codewords (<=9 bits) are packed first */
  float        *valuelist;  /* list of dim*entries actual entry values */
  ogg_uint32_t *codelist;   /* encode-only list of bitstream codewords */

  int          *dec_index;  /* packed entry to original entry index */
  ogg_uint16_t *dec_lut;    /* primary LSB lookup table (<= 512 entries) */
  ogg_int16_t  *dec_tree;   /* compact LSB-ordered binary tree for >9-bit misses */
  ogg_int32_t  *dec_tree32; /* overflow tree when >32767 entries or nodes */
  int           dec_lut_bits;
  ogg_uint32_t  dec_lut_mask;
  int           dec_maxlength;

  /* The current encoder uses only centered, integer-only lattice books. */
  int           quantvals;
  int           minval;
  int           delta;
} codebook;

/* Register-friendly LSB-first bit reader synced to oggpack_buffer at boundaries. */
typedef struct vorbis_fast_br{
  const unsigned char *ptr;
  const unsigned char *end;
  ogg_uint32_t         bitbuf;
  int                  bits;
  int                  pad;
  int                  eof;
} vorbis_fast_br;

#if defined(__GNUC__)
#define VORBIS_BR_INLINE static __inline__
#elif defined(_MSC_VER)
#define VORBIS_BR_INLINE static __inline
#else
#define VORBIS_BR_INLINE static
#endif

VORBIS_BR_INLINE ogg_uint32_t vorbis_br_load32_le(const unsigned char *p){
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
  return (ogg_uint32_t)p[0] | ((ogg_uint32_t)p[1] << 8) |
         ((ogg_uint32_t)p[2] << 16) | ((ogg_uint32_t)p[3] << 24);
#else
  ogg_uint32_t w;
  memcpy(&w, p, 4);
  return w;
#endif
}

VORBIS_BR_INLINE void vorbis_br_refill_tail(vorbis_fast_br *br, int bitoff){
  long rem = (long)(br->end - br->ptr);
  if(rem <= 0){
    br->ptr = br->end;
    br->bitbuf = 0;
    br->bits = 0;
    br->pad = 32;
    if(rem < 0 || bitoff > 0) br->eof = 1;
    return;
  }
  {
    ogg_uint32_t w = (ogg_uint32_t)br->ptr[0];
    if(rem > 1) w |= (ogg_uint32_t)br->ptr[1] << 8;
    if(rem > 2) w |= (ogg_uint32_t)br->ptr[2] << 16;
    if(bitoff >= rem * 8){
      br->bitbuf = 0;
      br->bits = 0;
      br->pad = 32;
      br->ptr = br->end;
      if(bitoff > rem * 8) br->eof = 1;
      return;
    }
    br->bitbuf = w >> bitoff;
    br->bits = (int)(rem * 8) - bitoff;
    br->pad = (int)((4 - rem) * 8);
  }
}

VORBIS_BR_INLINE void vorbis_br_init(vorbis_fast_br *br, const oggpack_buffer *b){
  br->end = b->buffer + b->storage;
  br->eof = 0;
  if(!b->ptr || b->endbyte > b->storage ||
     (b->endbyte == b->storage && b->endbit > 0)){
    br->ptr = br->end;
    br->bitbuf = 0;
    br->bits = 0;
    br->pad = 32;
    br->eof = 1;
    return;
  }
  br->ptr = b->ptr;
  if(br->ptr + 4 <= br->end){
    int bitoff = b->endbit;
    br->bitbuf = vorbis_br_load32_le(br->ptr) >> bitoff;
    br->bits = 32 - bitoff;
    br->pad = 0;
  }else{
    vorbis_br_refill_tail(br, b->endbit);
  }
}

VORBIS_BR_INLINE void vorbis_br_sync(const vorbis_fast_br *br, oggpack_buffer *b){
  if(br->eof){
    b->ptr = NULL;
    b->endbyte = b->storage;
    b->endbit = 1;
    return;
  }
  {
    int skip = (32 - br->pad) - br->bits;
    const unsigned char *cur = br->ptr + (skip >> 3);
    b->ptr = (unsigned char *)cur;
    b->endbyte = (long)(cur - b->buffer);
    b->endbit = skip & 7;
  }
}

VORBIS_BR_INLINE void vorbis_br_refill(vorbis_fast_br *br){
  if(!br->pad){
    int skip = 32 - br->bits;
    const unsigned char *p = br->ptr + (skip >> 3);
    int bitoff = skip & 7;
    br->ptr = p;
    if(p + 4 <= br->end){
      br->bitbuf = vorbis_br_load32_le(p) >> bitoff;
      br->bits = 32 - bitoff;
      return;
    }
    vorbis_br_refill_tail(br, bitoff);
  }
}

VORBIS_BR_INLINE long vorbis_br_read(vorbis_fast_br *br, int n){
  if(n <= 0) return n == 0 ? 0L : -1L;
  if(br->eof) return -1L;
  if(n <= 24){
    if(br->bits < n) vorbis_br_refill(br);
    if(br->bits < n){
      br->eof = 1;
      return -1L;
    }
    {
      ogg_uint32_t ret = br->bitbuf & ((1u << n) - 1u);
      br->bitbuf >>= n;
      br->bits -= n;
      return (long)ret;
    }
  }
  if(n <= 32){
    long lo = vorbis_br_read(br, 16);
    long hi;
    if(lo < 0) return -1L;
    hi = vorbis_br_read(br, n - 16);
    if(hi < 0) return -1L;
    return (long)((ogg_uint32_t)lo | ((ogg_uint32_t)hi << 16));
  }
  br->eof = 1;
  return -1L;
}

/* Walk compact LSB-ordered binary tree after a primary LUT miss. */
VORBIS_BR_INLINE long vorbis_book_decode_tree_br(const codebook *book,
                                                 vorbis_fast_br *br,
                                                 int node){
  if(br->bits < book->dec_lut_bits){
    br->eof = 1;
    return -1;
  }
  br->bitbuf >>= book->dec_lut_bits;
  br->bits -= book->dec_lut_bits;
  if(br->bits < 23) vorbis_br_refill(br);
  {
    ogg_uint32_t bb = br->bitbuf;
    int avail = br->bits;
    if(book->dec_tree){
      const ogg_int16_t *tree = book->dec_tree;
      do{
        if(avail == 0){
          br->bitbuf = 0;
          br->bits = 0;
          br->eof = 1;
          return -1;
        }
        node = tree[(node << 1) | (int)(bb & 1u)];
        bb >>= 1;
        avail--;
      }while(node >= 0);
    }else if(book->dec_tree32){
      const ogg_int32_t *tree = book->dec_tree32;
      do{
        if(avail == 0){
          br->bitbuf = 0;
          br->bits = 0;
          br->eof = 1;
          return -1;
        }
        node = tree[(node << 1) | (int)(bb & 1u)];
        bb >>= 1;
        avail--;
      }while(node >= 0);
    }else{
      br->eof = 1;
      return -1;
    }
    br->bitbuf = bb;
    br->bits = avail;
    return ~node;
  }
}

/* Decode packed entry index using primary 9-bit LSB LUT plus tree fallback. */
VORBIS_BR_INLINE long vorbis_book_decode_packed_br(const codebook *book,
                                                   vorbis_fast_br *br){
  int lut_bits = book->dec_lut_bits;
  unsigned int lut_val;
  int len;
  if(br->bits < lut_bits) vorbis_br_refill(br);
  lut_val = book->dec_lut[br->bitbuf & book->dec_lut_mask];
  len = (int)(lut_val & VORBIS_DEC_LUT_LEN_MASK);
  if(len){
    if(br->bits < len){
      br->eof = 1;
      return -1;
    }
    br->bitbuf >>= len;
    br->bits -= len;
    return (long)(lut_val >> VORBIS_DEC_LUT_ENTRY_SHIFT);
  }
  return vorbis_book_decode_tree_br(book, br, (int)(lut_val >> 4));
}

/* Decode original (uncollapsed) entry index from a fast bit reader. */
VORBIS_BR_INLINE long vorbis_book_decode_br(const codebook *book,
                                            vorbis_fast_br *br){
  if(book->used_entries > 0){
    long packed = vorbis_book_decode_packed_br(book, br);
    if(packed >= 0)
      return book->dec_index[packed];
  }
  return -1;
}

extern void vorbis_staticbook_destroy(static_codebook *b);
extern int vorbis_book_init_encode(codebook *dest,const static_codebook *source);
extern int vorbis_book_init_decode(codebook *dest,const static_codebook *source);
extern void vorbis_book_clear(codebook *b);

extern float *_book_unquantize(const static_codebook *b,int n,int *map);
extern float *_book_logdist(const static_codebook *b,float *vals);
extern float _float32_unpack(long val);
extern long   _float32_pack(float val);
extern int  _best(codebook *book, float *a, int step);
extern long _book_maptype1_quantvals(const static_codebook *b);

extern int vorbis_book_besterror(codebook *book,float *a,int step,int addmul);
extern long vorbis_book_codeword(codebook *book,int entry);
extern long vorbis_book_codelen(codebook *book,int entry);

extern int vorbis_staticbook_pack(const static_codebook *c,oggpack_buffer *b);
extern static_codebook *vorbis_staticbook_unpack(oggpack_buffer *b);

extern int vorbis_book_encode(codebook *book, int a, oggpack_buffer *b);

extern long vorbis_book_decode(codebook *book, oggpack_buffer *b);
extern long vorbis_book_decodevs_add(codebook *book, float *a,
                                     oggpack_buffer *b,int n);
extern long vorbis_book_decodev_set(codebook *book, float *a,
                                    oggpack_buffer *b,int n);
extern long vorbis_book_decodev_add(codebook *book, float *a,
                                    oggpack_buffer *b,int n);
extern long vorbis_book_decodevv_add(codebook *book, float **a,
                                     long off,int ch,
                                     oggpack_buffer *b,int n);

extern long vorbis_book_decodevs_add_br(const codebook *book, float *a,
                                        vorbis_fast_br *br, int n);
extern long vorbis_book_decodev_add_br(const codebook *book, float *a,
                                       vorbis_fast_br *br, int n);
extern long vorbis_book_decodevv_add_br(const codebook *book, float **a,
                                        long off, int ch,
                                        vorbis_fast_br *br, int n);
extern long vorbis_book_decodevv_add_stereo_br(const codebook *book,
                                               float *p0, float *p1,
                                               vorbis_fast_br *br, int pairs);

#ifdef __cplusplus
}
#endif

#endif
