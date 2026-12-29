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

 function: basic codebook pack/unpack/code/decode operations

 ********************************************************************/

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ogg/ogg.h>
#include "vorbis/codec.h"
#include "codebook.h"
#include "scales.h"
#include "misc.h"
#include "os.h"

/* packs the given codebook into the bitstream **************************/

int vorbis_staticbook_pack(const static_codebook *c,oggpack_buffer *opb){
  long i,j;
  int ordered=0;

  /* first the basic parameters */
  oggpack_write(opb,0x564342,24);
  oggpack_write(opb,c->dim,16);
  oggpack_write(opb,c->entries,24);

  /* pack the codewords.  There are two packings; length ordered and
     length random.  Decide between the two now. */

  for(i=1;i<c->entries;i++)
    if(c->lengthlist[i-1]==0 || c->lengthlist[i]<c->lengthlist[i-1])break;
  if(i==c->entries)ordered=1;

  if(ordered){
    /* length ordered.  We only need to say how many codewords of
       each length.  The actual codewords are generated
       deterministically */

    long count=0;
    oggpack_write(opb,1,1);  /* ordered */
    oggpack_write(opb,c->lengthlist[0]-1,5); /* 1 to 32 */

    for(i=1;i<c->entries;i++){
      char this=c->lengthlist[i];
      char last=c->lengthlist[i-1];
      if(this>last){
        for(j=last;j<this;j++){
          oggpack_write(opb,i-count,ov_ilog(c->entries-count));
          count=i;
        }
      }
    }
    oggpack_write(opb,i-count,ov_ilog(c->entries-count));

  }else{
    /* length random.  Again, we don't code the codeword itself, just
       the length.  This time, though, we have to encode each length */
    oggpack_write(opb,0,1);   /* unordered */

    /* algortihmic mapping has use for 'unused entries', which we tag
       here.  The algorithmic mapping happens as usual, but the unused
       entry has no codeword. */
    for(i=0;i<c->entries;i++)
      if(c->lengthlist[i]==0)break;

    if(i==c->entries){
      oggpack_write(opb,0,1); /* no unused entries */
      for(i=0;i<c->entries;i++)
        oggpack_write(opb,c->lengthlist[i]-1,5);
    }else{
      oggpack_write(opb,1,1); /* we have unused entries; thus we tag */
      for(i=0;i<c->entries;i++){
        if(c->lengthlist[i]==0){
          oggpack_write(opb,0,1);
        }else{
          oggpack_write(opb,1,1);
          oggpack_write(opb,c->lengthlist[i]-1,5);
        }
      }
    }
  }

  /* is the entry number the desired return value, or do we have a
     mapping? If we have a mapping, what type? */
  oggpack_write(opb,c->maptype,4);
  switch(c->maptype){
  case 0:
    /* no mapping */
    break;
  case 1:case 2:
    /* implicitly populated value mapping */
    /* explicitly populated value mapping */

    if(!c->quantlist){
      /* no quantlist?  error */
      return(-1);
    }

    /* values that define the dequantization */
    oggpack_write(opb,c->q_min,32);
    oggpack_write(opb,c->q_delta,32);
    oggpack_write(opb,c->q_quant-1,4);
    oggpack_write(opb,c->q_sequencep,1);

    {
      int quantvals;
      switch(c->maptype){
      case 1:
        /* a single column of (c->entries/c->dim) quantized values for
           building a full value list algorithmically (square lattice) */
        quantvals=_book_maptype1_quantvals(c);
        break;
      case 2:
        /* every value (c->entries*c->dim total) specified explicitly */
        quantvals=c->entries*c->dim;
        break;
      default: /* NOT_REACHABLE */
        quantvals=-1;
      }

      /* quantized values */
      for(i=0;i<quantvals;i++)
        oggpack_write(opb,labs(c->quantlist[i]),c->q_quant);

    }
    break;
  default:
    /* error case; we don't have any other map types now */
    return(-1);
  }

  return(0);
}

/* unpacks a codebook from the packet buffer into the codebook struct,
   readies the codebook auxiliary structures for decode *************/
static_codebook *vorbis_staticbook_unpack(oggpack_buffer *opb){
  long i,j;
  static_codebook *s=_ogg_calloc(1,sizeof(*s));
  if(!s)return(NULL);
  s->allocedp=1;

  /* make sure alignment is correct */
  if(oggpack_read(opb,24)!=0x564342)goto _eofout;

  /* first the basic parameters */
  s->dim=oggpack_read(opb,16);
  s->entries=oggpack_read(opb,24);
  if(s->entries==-1)goto _eofout;

  if(ov_ilog(s->dim)+ov_ilog(s->entries)>24)goto _eofout;

  /* codeword ordering.... length ordered or unordered? */
  switch((int)oggpack_read(opb,1)){
  case 0:{
    long unused;
    /* allocated but unused entries? */
    unused=oggpack_read(opb,1);
    if((s->entries*(unused?1:5)+7)>>3>opb->storage-oggpack_bytes(opb))
      goto _eofout;
    /* unordered */
    s->lengthlist=_ogg_malloc(sizeof(*s->lengthlist)*s->entries);
    if(!s->lengthlist && s->entries>0)goto _errout;

    /* allocated but unused entries? */
    if(unused){
      /* yes, unused entries */

      for(i=0;i<s->entries;i++){
        if(oggpack_read(opb,1)){
          long num=oggpack_read(opb,5);
          if(num==-1)goto _eofout;
          s->lengthlist[i]=num+1;
        }else
          s->lengthlist[i]=0;
      }
    }else{
      /* all entries used; no tagging */
      for(i=0;i<s->entries;i++){
        long num=oggpack_read(opb,5);
        if(num==-1)goto _eofout;
        s->lengthlist[i]=num+1;
      }
    }

    break;
  }
  case 1:
    /* ordered */
    {
      long length=oggpack_read(opb,5)+1;
      if(length==0)goto _eofout;
      s->lengthlist=_ogg_malloc(sizeof(*s->lengthlist)*s->entries);
      if(!s->lengthlist && s->entries>0)goto _errout;

      for(i=0;i<s->entries;){
        long num=oggpack_read(opb,ov_ilog(s->entries-i));
        if(num==-1)goto _eofout;
        if(length>32 || num>s->entries-i ||
           (num>0 && (num-1)>>(length-1)>1)){
          goto _errout;
        }
        if(length>32)goto _errout;
        for(j=0;j<num;j++,i++)
          s->lengthlist[i]=length;
        length++;
      }
    }
    break;
  default:
    /* EOF */
    goto _eofout;
  }

  /* Do we have a mapping to unpack? */
  switch((s->maptype=oggpack_read(opb,4))){
  case 0:
    /* no mapping */
    break;
  case 1: case 2:
    /* implicitly populated value mapping */
    /* explicitly populated value mapping */

    s->q_min=oggpack_read(opb,32);
    s->q_delta=oggpack_read(opb,32);
    s->q_quant=oggpack_read(opb,4)+1;
    s->q_sequencep=oggpack_read(opb,1);
    if(s->q_sequencep==-1)goto _eofout;

    {
      int quantvals=0;
      switch(s->maptype){
      case 1:
        quantvals=(s->dim==0?0:_book_maptype1_quantvals(s));
        break;
      case 2:
        quantvals=s->entries*s->dim;
        break;
      }

      /* quantized values */
      if(((quantvals*s->q_quant+7)>>3)>opb->storage-oggpack_bytes(opb))
        goto _eofout;
      s->quantlist=_ogg_malloc(sizeof(*s->quantlist)*quantvals);
      if(!s->quantlist && quantvals>0)goto _errout;
      for(i=0;i<quantvals;i++)
        s->quantlist[i]=oggpack_read(opb,s->q_quant);

      if(quantvals&&s->quantlist[quantvals-1]==-1)goto _eofout;
    }
    break;
  default:
    goto _errout;
  }

  /* all set */
  return(s);

 _errout:
 _eofout:
  vorbis_staticbook_destroy(s);
  return(NULL);
}

/* returns the number of bits ************************************************/
int vorbis_book_encode(codebook *book, int a, oggpack_buffer *b){
  if(a<0 || a>=book->c->entries)return(0);
  oggpack_write(b,book->codelist[a],book->c->lengthlist[a]);
  return(book->c->lengthlist[a]);
}

/* returns the [original, not compacted] entry number or -1 on eof *********/
long vorbis_book_decode(codebook *book, oggpack_buffer *b){
  if(book->used_entries>0){
    vorbis_fast_br br;
    long entry;
    vorbis_br_init(&br,b);
    entry=vorbis_book_decode_br(book,&br);
    vorbis_br_sync(&br,b);
    return(entry);
  }
  return(-1);
}

/* returns 0 on OK or -1 on eof *************************************/
/* decode vector / dim granularity gaurding is done in the upper layer */
long vorbis_book_decodevs_add_br(const codebook *book,float *a,vorbis_fast_br *br,int n){
  if(book->used_entries>0){
    int dim=(int)book->dim;
    int step=n/dim;
    long *entry=alloca(sizeof(*entry)*step);
    const float **t=alloca(sizeof(*t)*step);
    const float *valuelist=book->valuelist;
    int i,j,o;

    for(i=0;i<step;i++){
      entry[i]=vorbis_book_decode_packed_br(book,br);
      if(entry[i]==-1)return(-1);
      t[i]=valuelist+entry[i]*dim;
    }
    for(i=0,o=0;i<dim;i++,o+=step)
      for(j=0;o+j<n && j<step;j++)
        a[o+j]+=t[j][i];
  }
  return(0);
}

long vorbis_book_decodevs_add(codebook *book,float *a,oggpack_buffer *b,int n){
  vorbis_fast_br br;
  long ret;
  vorbis_br_init(&br,b);
  ret=vorbis_book_decodevs_add_br(book,a,&br,n);
  vorbis_br_sync(&br,b);
  return(ret);
}

/* decode vector / dim granularity gaurding is done in the upper layer */
long vorbis_book_decodev_add_br(const codebook *book,float *a,vorbis_fast_br *br,int n){
  if(book->used_entries>0){
    int dim=(int)book->dim;
    const ogg_uint16_t *lut=book->dec_lut;
    const float *valuelist=book->valuelist;
    int lut_bits=book->dec_lut_bits;
    ogg_uint32_t lut_mask=book->dec_lut_mask;
    ogg_uint32_t bb=br->bitbuf;
    int bits=br->bits;
    int i=0,j;

    while(i<n){
      unsigned int lut_val;
      int len;
      long entry;

      if(bits<lut_bits){
        br->bitbuf=bb;
        br->bits=bits;
        vorbis_br_refill(br);
        bb=br->bitbuf;
        bits=br->bits;
      }
      lut_val=lut[bb & lut_mask];
      len=(int)(lut_val & VORBIS_DEC_LUT_LEN_MASK);
      if(len){
        if(bits<len){
          br->bitbuf=bb;
          br->bits=bits;
          br->eof=1;
          return(-1);
        }
        bb>>=len;
        bits-=len;
        if(lut_val & VORBIS_DEC_LUT_ZERO_BIT){
          i+=dim;
          continue;
        }
        entry=(long)(lut_val>>VORBIS_DEC_LUT_ENTRY_SHIFT);
      }else{
        br->bitbuf=bb;
        br->bits=bits;
        entry=vorbis_book_decode_tree_br(book,br,(int)(lut_val>>4));
        if(entry<0)return(-1);
        bb=br->bitbuf;
        bits=br->bits;
      }
      {
        const float *t=valuelist+entry*dim;
        for(j=0;i<n && j<dim;j++)
          a[i++]+=t[j];
      }
    }
    br->bitbuf=bb;
    br->bits=bits;
  }
  return(0);
}

long vorbis_book_decodev_add(codebook *book,float *a,oggpack_buffer *b,int n){
  vorbis_fast_br br;
  long ret;
  vorbis_br_init(&br,b);
  ret=vorbis_book_decodev_add_br(book,a,&br,n);
  vorbis_br_sync(&br,b);
  return(ret);
}

/* unlike the others, we guard against n not being an integer number
   of <dim> internally rather than in the upper layer (called only by
   floor0) */
long vorbis_book_decodev_set(codebook *book,float *a,oggpack_buffer *b,int n){
  if(book->used_entries>0){
    vorbis_fast_br br;
    int i,j;
    long entry;
    const float *t;
    int dim=(int)book->dim;

    vorbis_br_init(&br,b);
    for(i=0;i<n;){
      entry=vorbis_book_decode_packed_br(book,&br);
      if(entry==-1){
        vorbis_br_sync(&br,b);
        return(-1);
      }
      t=book->valuelist+entry*dim;
      for(j=0;i<n && j<dim;)
        a[i++]=t[j++];
    }
    vorbis_br_sync(&br,b);
  }else{
    int i;
    for(i=0;i<n;)
      a[i++]=0.f;
  }
  return(0);
}

/* Stereo-specialized residue 2 decoder with register-hoisted pointers and VFP interleave. */
long vorbis_book_decodevv_add_stereo_br(const codebook *book,
                                        float *p0, float *p1,
                                        vorbis_fast_br *br, int pairs){
  if(book->used_entries<=0 || pairs<=0)return(0);
  {
    const int dim=(int)book->dim;
    const ogg_uint16_t *lut=book->dec_lut;
    const float *valuelist=book->valuelist;
    const int lut_bits=book->dec_lut_bits;
    const ogg_uint32_t lut_mask=book->dec_lut_mask;
    float *p0_end=p0+pairs;
    ogg_uint32_t bb=br->bitbuf;
    int bits=br->bits;

    if(dim==4){
      float *p0_main=p0+(pairs & ~1);
      while(p0<p0_main){
        unsigned int lut_val;
        int len;
        long entry;
        if(bits<lut_bits){
          br->bitbuf=bb;
          br->bits=bits;
          vorbis_br_refill(br);
          bb=br->bitbuf;
          bits=br->bits;
        }
        lut_val=lut[bb & lut_mask];
        len=(int)(lut_val & VORBIS_DEC_LUT_LEN_MASK);
        if(len){
          if(bits<len){
            br->bitbuf=bb;
            br->bits=bits;
            br->eof=1;
            return(-1);
          }
          bb>>=len;
          bits-=len;
          if(lut_val & VORBIS_DEC_LUT_ZERO_BIT){
            p0+=2;
            p1+=2;
            continue;
          }
          entry=(long)(lut_val>>VORBIS_DEC_LUT_ENTRY_SHIFT);
        }else{
          br->bitbuf=bb;
          br->bits=bits;
          entry=vorbis_book_decode_tree_br(book,br,(int)(lut_val>>4));
          if(entry<0)return(-1);
          bb=br->bitbuf;
          bits=br->bits;
        }
        {
          const float *t=valuelist+(entry<<2);
          float a0=p0[0],b0=p1[0],a1=p0[1],b1=p1[1];
          float t0=t[0],t1=t[1],t2=t[2],t3=t[3];
          p0[0]=a0+t0;
          p1[0]=b0+t1;
          p0[1]=a1+t2;
          p1[1]=b1+t3;
          p0+=2;
          p1+=2;
        }
      }
      if(p0<p0_end){
        long entry;
        br->bitbuf=bb;
        br->bits=bits;
        entry=vorbis_book_decode_packed_br(book,br);
        if(entry<0)return(-1);
        {
          const float *t=valuelist+(entry<<2);
          p0[0]+=t[0];
          p1[0]+=t[1];
        }
        return(0);
      }
      br->bitbuf=bb;
      br->bits=bits;
      return(0);
    }

    if(dim==2){
      while(p0<p0_end){
        unsigned int lut_val;
        int len;
        long entry;
        if(bits<lut_bits){
          br->bitbuf=bb;
          br->bits=bits;
          vorbis_br_refill(br);
          bb=br->bitbuf;
          bits=br->bits;
        }
        lut_val=lut[bb & lut_mask];
        len=(int)(lut_val & VORBIS_DEC_LUT_LEN_MASK);
        if(len){
          if(bits<len){
            br->bitbuf=bb;
            br->bits=bits;
            br->eof=1;
            return(-1);
          }
          bb>>=len;
          bits-=len;
          if(lut_val & VORBIS_DEC_LUT_ZERO_BIT){
            p0++;
            p1++;
            continue;
          }
          entry=(long)(lut_val>>VORBIS_DEC_LUT_ENTRY_SHIFT);
        }else{
          br->bitbuf=bb;
          br->bits=bits;
          entry=vorbis_book_decode_tree_br(book,br,(int)(lut_val>>4));
          if(entry<0)return(-1);
          bb=br->bitbuf;
          bits=br->bits;
        }
        {
          const float *t=valuelist+(entry<<1);
          float a0=p0[0],b0=p1[0];
          p0[0]=a0+t[0];
          p1[0]=b0+t[1];
          p0++;
          p1++;
        }
      }
      br->bitbuf=bb;
      br->bits=bits;
      return(0);
    }

    if(dim==8){
      float *p0_main=p0+(pairs & ~3);
      while(p0<p0_main){
        unsigned int lut_val;
        int len;
        long entry;
        if(bits<lut_bits){
          br->bitbuf=bb;
          br->bits=bits;
          vorbis_br_refill(br);
          bb=br->bitbuf;
          bits=br->bits;
        }
        lut_val=lut[bb & lut_mask];
        len=(int)(lut_val & VORBIS_DEC_LUT_LEN_MASK);
        if(len){
          if(bits<len){
            br->bitbuf=bb;
            br->bits=bits;
            br->eof=1;
            return(-1);
          }
          bb>>=len;
          bits-=len;
          if(lut_val & VORBIS_DEC_LUT_ZERO_BIT){
            p0+=4;
            p1+=4;
            continue;
          }
          entry=(long)(lut_val>>VORBIS_DEC_LUT_ENTRY_SHIFT);
        }else{
          br->bitbuf=bb;
          br->bits=bits;
          entry=vorbis_book_decode_tree_br(book,br,(int)(lut_val>>4));
          if(entry<0)return(-1);
          bb=br->bitbuf;
          bits=br->bits;
        }
        {
          const float *t=valuelist+(entry<<3);
          float a0=p0[0],b0=p1[0],a1=p0[1],b1=p1[1];
          float t0=t[0],t1=t[1],t2=t[2],t3=t[3];
          p0[0]=a0+t0;
          p1[0]=b0+t1;
          p0[1]=a1+t2;
          p1[1]=b1+t3;
          {
            float a2=p0[2],b2=p1[2],a3=p0[3],b3=p1[3];
            float t4=t[4],t5=t[5],t6=t[6],t7=t[7];
            p0[2]=a2+t4;
            p1[2]=b2+t5;
            p0[3]=a3+t6;
            p1[3]=b3+t7;
          }
          p0+=4;
          p1+=4;
        }
      }
      if(p0<p0_end){
        long entry;
        br->bitbuf=bb;
        br->bits=bits;
        entry=vorbis_book_decode_packed_br(book,br);
        if(entry<0)return(-1);
        {
          const float *t=valuelist+(entry<<3);
          int j;
          for(j=0;p0<p0_end;j+=2){
            *p0++ += t[j];
            *p1++ += t[j+1];
          }
        }
        return(0);
      }
      br->bitbuf=bb;
      br->bits=bits;
      return(0);
    }

    if((dim & 1)==0){
      int half=dim>>1;
      while(p0<p0_end){
        unsigned int lut_val;
        int len;
        long entry;
        if(bits<lut_bits){
          br->bitbuf=bb;
          br->bits=bits;
          vorbis_br_refill(br);
          bb=br->bitbuf;
          bits=br->bits;
        }
        lut_val=lut[bb & lut_mask];
        len=(int)(lut_val & VORBIS_DEC_LUT_LEN_MASK);
        if(len){
          if(bits<len){
            br->bitbuf=bb;
            br->bits=bits;
            br->eof=1;
            return(-1);
          }
          bb>>=len;
          bits-=len;
          if(lut_val & VORBIS_DEC_LUT_ZERO_BIT){
            p0+=half;
            p1+=half;
            continue;
          }
          entry=(long)(lut_val>>VORBIS_DEC_LUT_ENTRY_SHIFT);
        }else{
          br->bitbuf=bb;
          br->bits=bits;
          entry=vorbis_book_decode_tree_br(book,br,(int)(lut_val>>4));
          if(entry<0)return(-1);
          bb=br->bitbuf;
          bits=br->bits;
        }
        {
          const float *t=valuelist+entry*dim;
          int j;
          for(j=0;j<dim && p0<p0_end;j+=2){
            *p0++ += t[j];
            *p1++ += t[j+1];
          }
        }
      }
      br->bitbuf=bb;
      br->bits=bits;
      return(0);
    }

    /* Odd dim stereo fallback */
    {
      int chptr=0;
      br->bitbuf=bb;
      br->bits=bits;
      while(p0<p0_end){
        long entry=vorbis_book_decode_packed_br(book,br);
        const float *t;
        int j;
        if(entry<0)return(-1);
        t=valuelist+entry*dim;
        for(j=0;j<dim && p0<p0_end;j++){
          if(chptr==0){
            *p0 += t[j];
            chptr=1;
          }else{
            *p1++ += t[j];
            p0++;
            chptr=0;
          }
        }
      }
    }
  }
  return(0);
}

long vorbis_book_decodevv_add_br(const codebook *book,float **a,long offset,int ch,
                                 vorbis_fast_br *br,int n){
  if(ch==2 && ((offset&1)==0) && ((n&1)==0)){
    long start=offset>>1;
    long end=(offset+n)>>1;
    return vorbis_book_decodevv_add_stereo_br(book,a[0]+start,a[1]+start,br,(int)(end-start));
  }
  if(book->used_entries>0){
    long i,j,entry;
    int chptr=0;
    int dim=(int)book->dim;
    int m=(offset+n)/ch;
    for(i=offset/ch;i<m;){
      entry=vorbis_book_decode_packed_br(book,br);
      if(entry==-1)return(-1);
      {
        const float *t=book->valuelist+entry*dim;
        for(j=0;i<m && j<dim;j++){
          a[chptr++][i]+=t[j];
          if(chptr==ch){
            chptr=0;
            i++;
          }
        }
      }
    }
  }
  return(0);
}

long vorbis_book_decodevv_add(codebook *book,float **a,long offset,int ch,
                              oggpack_buffer *b,int n){
  vorbis_fast_br br;
  long ret;
  vorbis_br_init(&br,b);
  ret=vorbis_book_decodevv_add_br(book,a,offset,ch,&br,n);
  vorbis_br_sync(&br,b);
  return(ret);
}
