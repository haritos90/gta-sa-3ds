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

#include <stdlib.h>
#include <limits.h>
#include <math.h>
#include <string.h>
#include <ogg/ogg.h>
#include "os.h"
#include "misc.h"
#include "vorbis/codec.h"
#include "codebook.h"
#include "scales.h"

/**** pack/unpack helpers ******************************************/

int ov_ilog(ogg_uint32_t v){
  int ret;
  for(ret=0;v;ret++)v>>=1;
  return ret;
}

/* 32 bit float (not IEEE; nonnormalized mantissa +
   biased exponent) : neeeeeee eeemmmmm mmmmmmmm mmmmmmmm
   Why not IEEE?  It's just not that important here. */

#define VQ_FEXP 10
#define VQ_FMAN 21
#define VQ_FEXP_BIAS 768 /* bias toward values smaller than 1. */

/* doesn't currently guard under/overflow */
long _float32_pack(float val){
  int sign=0;
  long exp;
  long mant;
  if(val<0){
    sign=0x80000000;
    val= -val;
  }
  exp= floor(log(val)/log(2.f)+.001); /* +epsilon */
  mant=rint(ldexp(val,(VQ_FMAN-1)-exp));
  exp=(exp+VQ_FEXP_BIAS)<<VQ_FMAN;

  return(sign|exp|mant);
}

float _float32_unpack(long val){
  double mant=val&0x1fffff;
  int    sign=val&0x80000000;
  long   exp =(val&0x7fe00000L)>>VQ_FMAN;
  if(sign)mant= -mant;
  exp=exp-(VQ_FMAN-1)-VQ_FEXP_BIAS;
  /* clamp excessive exponent values */
  if (exp>63){
    exp=63;
  }
  if (exp<-63){
    exp=-63;
  }
  return(ldexp(mant,exp));
}

/* given a list of word lengths, generate a list of codewords.  Works
   for length ordered or unordered, always assigns the lowest valued
   codewords first.  Extended to handle unused entries (length 0) */
ogg_uint32_t *_make_words(char *l,long n,long sparsecount){
  long i,j,count=0;
  ogg_uint32_t marker[33];
  ogg_uint32_t *r=_ogg_malloc((sparsecount?sparsecount:n)*sizeof(*r));
  if(!r)return(NULL);
  memset(marker,0,sizeof(marker));

  for(i=0;i<n;i++){
    long length=l[i];
    if(length>0){
      ogg_uint32_t entry=marker[length];

      /* when we claim a node for an entry, we also claim the nodes
         below it (pruning off the imagined tree that may have dangled
         from it) as well as blocking the use of any nodes directly
         above for leaves */

      /* update ourself */
      if(length<32 && (entry>>length)){
        /* error condition; the lengths must specify an overpopulated tree */
        _ogg_free(r);
        return(NULL);
      }
      r[count++]=entry;

      /* Look to see if the next shorter marker points to the node
         above. if so, update it and repeat.  */
      {
        for(j=length;j>0;j--){

          if(marker[j]&1){
            /* have to jump branches */
            if(j==1)
              marker[1]++;
            else
              marker[j]=marker[j-1]<<1;
            break; /* invariant says next upper marker would already
                      have been moved if it was on the same path */
          }
          marker[j]++;
        }
      }

      /* prune the tree; the implicit invariant says all the longer
         markers were dangling from our just-taken node.  Dangle them
         from our *new* node. */
      for(j=length+1;j<33;j++)
        if((marker[j]>>1) == entry){
          entry=marker[j];
          marker[j]=marker[j-1]<<1;
        }else
          break;
    }else
      if(sparsecount==0)count++;
  }

  /* any underpopulated tree must be rejected. */
  /* Single-entry codebooks are a retconned extension to the spec.
     They have a single codeword '0' of length 1 that results in an
     underpopulated tree.  Shield that case from the underformed tree check. */
  if(!(count==1 && marker[2]==2)){
    for(i=1;i<33;i++)
      if(marker[i] & (0xffffffffUL>>(32-i))){
        _ogg_free(r);
        return(NULL);
      }
  }

  /* bitreverse the words because our bitwise packer/unpacker is LSb
     endian */
  for(i=0,count=0;i<n;i++){
    ogg_uint32_t temp=0;
    for(j=0;j<l[i];j++){
      temp<<=1;
      temp|=(r[count]>>j)&1;
    }

    if(sparsecount){
      if(l[i])
        r[count++]=temp;
    }else
      r[count++]=temp;
  }

  return(r);
}

/* there might be a straightforward one-line way to do the below
   that's portable and totally safe against roundoff, but I haven't
   thought of it.  Therefore, we opt on the side of caution */
long _book_maptype1_quantvals(const static_codebook *b){
  long vals;
  if(b->entries<1){
    return(0);
  }
  vals=floor(pow((float)b->entries,1.f/b->dim));

  /* the above *should* be reliable, but we'll not assume that FP is
     ever reliable when bitstream sync is at stake; verify via integer
     means that vals really is the greatest value of dim for which
     vals^b->bim <= b->entries */
  /* treat the above as an initial guess */
  if(vals<1){
    vals=1;
  }
  while(1){
    long acc=1;
    long acc1=1;
    int i;
    for(i=0;i<b->dim;i++){
      if(b->entries/vals<acc)break;
      acc*=vals;
      if(LONG_MAX/(vals+1)<acc1)acc1=LONG_MAX;
      else acc1*=vals+1;
    }
    if(i>=b->dim && acc<=b->entries && acc1>b->entries){
      return(vals);
    }else{
      if(i<b->dim || acc>b->entries){
        vals--;
      }else{
        vals++;
      }
    }
  }
}

/* unpack the quantized list of values for encode/decode ***********/
/* we need to deal with two map types: in map type 1, the values are
   generated algorithmically (each column of the vector counts through
   the values in the quant vector). in map type 2, all the values came
   in in an explicit list.  Both value lists must be unpacked */
float *_book_unquantize(const static_codebook *b,int n,int *sparsemap){
  long j,k,count=0;
  if(b->maptype==1 || b->maptype==2){
    int quantvals;
    float mindel=_float32_unpack(b->q_min);
    float delta=_float32_unpack(b->q_delta);
    float *r=_ogg_calloc(n*b->dim,sizeof(*r));
    if(!r)return(NULL);

    /* maptype 1 and 2 both use a quantized value vector, but
       different sizes */
    switch(b->maptype){
    case 1:
      /* most of the time, entries%dimensions == 0, but we need to be
         well defined.  We define that the possible vales at each
         scalar is values == entries/dim.  If entries%dim != 0, we'll
         have 'too few' values (values*dim<entries), which means that
         we'll have 'left over' entries; left over entries use zeroed
         values (and are wasted).  So don't generate codebooks like
         that */
      quantvals=_book_maptype1_quantvals(b);
      for(j=0;j<b->entries;j++){
        if((sparsemap && b->lengthlist[j]) || !sparsemap){
          float last=0.f;
          int indexdiv=1;
          for(k=0;k<b->dim;k++){
            int index= (j/indexdiv)%quantvals;
            float val=b->quantlist[index];
            val=fabs(val)*delta+mindel+last;
            if(b->q_sequencep)last=val;
            if(sparsemap)
              r[sparsemap[count]*b->dim+k]=val;
            else
              r[count*b->dim+k]=val;
            indexdiv*=quantvals;
          }
          count++;
        }

      }
      break;
    case 2:
      for(j=0;j<b->entries;j++){
        if((sparsemap && b->lengthlist[j]) || !sparsemap){
          float last=0.f;

          for(k=0;k<b->dim;k++){
            float val=b->quantlist[j*b->dim+k];
            val=fabs(val)*delta+mindel+last;
            if(b->q_sequencep)last=val;
            if(sparsemap)
              r[sparsemap[count]*b->dim+k]=val;
            else
              r[count*b->dim+k]=val;
          }
          count++;
        }
      }
      break;
    }

    return(r);
  }
  return(NULL);
}

void vorbis_staticbook_destroy(static_codebook *b){
  if(b->allocedp){
    if(b->quantlist)_ogg_free(b->quantlist);
    if(b->lengthlist)_ogg_free(b->lengthlist);
    memset(b,0,sizeof(*b));
    _ogg_free(b);
  } /* otherwise, it is in static memory */
}

void vorbis_book_clear(codebook *b){
  /* static book is not cleared; we're likely called on the lookup and
     the static codebook belongs to the info struct */
  if(b->valuelist)_ogg_free(b->valuelist);
  if(b->codelist)_ogg_free(b->codelist);

  if(b->dec_index)_ogg_free(b->dec_index);
  if(b->dec_lut)_ogg_free(b->dec_lut);
  if(b->dec_tree)_ogg_free(b->dec_tree);
  if(b->dec_tree32)_ogg_free(b->dec_tree32);

  memset(b,0,sizeof(*b));
}

int vorbis_book_init_encode(codebook *c,const static_codebook *s){

  memset(c,0,sizeof(*c));
  c->c=s;
  c->entries=s->entries;
  c->used_entries=s->entries;
  c->dim=s->dim;
  c->codelist=_make_words(s->lengthlist,s->entries,0);
  /* c->valuelist=_book_unquantize(s,s->entries,NULL); */
  c->quantvals=_book_maptype1_quantvals(s);
  c->minval=(int)rint(_float32_unpack(s->q_min));
  c->delta=(int)rint(_float32_unpack(s->q_delta));

  return(0);
}

static int vector_is_zero(const float *v, long dim){
  long k;
  for(k=0;k<dim;k++)
    if(v[k]!=0.0f)return 0;
  return 1;
}

/* decode codebook arrangement is more heavily optimized than encode */
int vorbis_book_init_decode(codebook *c,const static_codebook *s){
  long i,j,n=0;
  int lut_bits,tabn;
  ogg_uint32_t *codes=NULL;
  int *order=NULL;
  int stack_order[512];

  memset(c,0,sizeof(*c));

  /* count actually used entries and find max length */
  for(i=0;i<s->entries;i++){
    if(s->lengthlist[i]>0){
      n++;
      if(s->lengthlist[i]>c->dec_maxlength)
        c->dec_maxlength=s->lengthlist[i];
    }
  }

  c->entries=s->entries;
  c->used_entries=n;
  c->dim=s->dim;

  if(n>0){
    long used_idx=0,short_pos=0,long_pos=0,n_short=0;

    codes=_make_words(s->lengthlist,s->entries,n);
    if(codes==NULL)goto err_out;

    if(n==1 && c->dec_maxlength==1){
      lut_bits=1;
    }else{
      lut_bits=c->dec_maxlength<VORBIS_DEC_LUT_MAX_BITS
               ? c->dec_maxlength : VORBIS_DEC_LUT_MAX_BITS;
    }
    c->dec_lut_bits=lut_bits;
    c->dec_lut_mask=(1u<<lut_bits)-1u;
    tabn=1<<lut_bits;

    /* Pack short codewords (<= lut_bits) first so every LUT hit index stays < 512. */
    for(i=0;i<s->entries;i++)
      if(s->lengthlist[i]>0 && s->lengthlist[i]<=lut_bits)
        n_short++;

    if(n<=512){
      order=stack_order;
    }else{
      order=_ogg_malloc((size_t)n*sizeof(*order));
      if(!order)goto err_out;
    }

    short_pos=0;
    long_pos=n_short;
    for(i=0,used_idx=0;i<s->entries;i++){
      int len=s->lengthlist[i];
      if(len>0){
        if(len<=lut_bits)
          order[used_idx++]=(int)(short_pos++);
        else
          order[used_idx++]=(int)(long_pos++);
      }
    }

    c->valuelist=_book_unquantize(s,(int)n,order);
    if(!c->valuelist && s->maptype && s->dim>0)goto err_out;

    c->dec_index=_ogg_malloc((size_t)n*sizeof(*c->dec_index));
    if(!c->dec_index)goto err_out;
    for(i=0,used_idx=0;i<s->entries;i++)
      if(s->lengthlist[i]>0)
        c->dec_index[order[used_idx++]]=(int)i;

    c->dec_lut=_ogg_calloc((size_t)tabn,sizeof(*c->dec_lut));
    if(!c->dec_lut)goto err_out;

    if(n==1 && c->dec_maxlength==1){
      unsigned int zflag=(c->valuelist && vector_is_zero(c->valuelist,c->dim))
                         ? VORBIS_DEC_LUT_ZERO_BIT : 0u;
      c->dec_lut[0]=c->dec_lut[1]=(ogg_uint16_t)(zflag | 1u);
    }else{
      long n_long=n-n_short;

      for(i=0,used_idx=0;i<s->entries;i++){
        int len=s->lengthlist[i];
        if(len>0){
          int packed=order[used_idx];
          ogg_uint32_t code=codes[used_idx];
          used_idx++;
          if(len<=lut_bits){
            unsigned int zflag=(c->valuelist &&
                                vector_is_zero(c->valuelist+(size_t)packed*c->dim,c->dim))
                               ? VORBIS_DEC_LUT_ZERO_BIT : 0u;
            ogg_uint16_t entry=(ogg_uint16_t)(((unsigned int)packed<<VORBIS_DEC_LUT_ENTRY_SHIFT)
                                              | zflag | (unsigned int)len);
            int step=1<<len;
            for(j=(long)code;j<tabn;j+=step)
              c->dec_lut[j]=entry;
          }
        }
      }

      if(n_long>0){
        int roots=0;
        long max_nodes;
        int use_tree32;
        long next_node;

        for(i=0;i<tabn;i++){
          if(c->dec_lut[i]==0){
            c->dec_lut[i]=(ogg_uint16_t)((unsigned int)roots<<4);
            roots++;
          }
        }

        max_nodes=n_long>roots ? n_long : roots;
        use_tree32=(n>32767 || max_nodes>32767);
        if(use_tree32){
          c->dec_tree32=_ogg_calloc((size_t)max_nodes*2,sizeof(*c->dec_tree32));
          if(!c->dec_tree32)goto err_out;
        }else{
          c->dec_tree=_ogg_calloc((size_t)max_nodes*2,sizeof(*c->dec_tree));
          if(!c->dec_tree)goto err_out;
        }

        next_node=roots;
        for(i=0,used_idx=0;i<s->entries;i++){
          int len=s->lengthlist[i];
          if(len>0){
            int packed=order[used_idx];
            ogg_uint32_t code=codes[used_idx];
            used_idx++;
            if(len>lut_bits){
              ogg_uint32_t prefix=code & c->dec_lut_mask;
              ogg_uint32_t rem=code >> lut_bits;
              int rem_bits=len - lut_bits;
              int node,b;
              if((c->dec_lut[prefix] & VORBIS_DEC_LUT_LEN_MASK)!=0)goto err_out;
              node=(int)(c->dec_lut[prefix]>>4);
              if(use_tree32){
                for(b=0;b<rem_bits-1;b++){
                  int slot=(node<<1) | (int)((rem>>b)&1u);
                  if(c->dec_tree32[slot]==0){
                    if(next_node>=max_nodes)goto err_out;
                    c->dec_tree32[slot]=(ogg_int32_t)(next_node++);
                  }
                  node=c->dec_tree32[slot];
                }
                c->dec_tree32[(node<<1) | (int)((rem>>(rem_bits-1))&1u)]=(ogg_int32_t)(~packed);
              }else{
                for(b=0;b<rem_bits-1;b++){
                  int slot=(node<<1) | (int)((rem>>b)&1u);
                  if(c->dec_tree[slot]==0){
                    if(next_node>=max_nodes)goto err_out;
                    c->dec_tree[slot]=(ogg_int16_t)(next_node++);
                  }
                  node=c->dec_tree[slot];
                }
                c->dec_tree[(node<<1) | (int)((rem>>(rem_bits-1))&1u)]=(ogg_int16_t)(~packed);
              }
            }
          }
        }
      }
    }

    if(order!=stack_order)_ogg_free(order);
    _ogg_free(codes);
  }

  return(0);
 err_out:
  if(order && order!=stack_order)_ogg_free(order);
  if(codes)_ogg_free(codes);
  vorbis_book_clear(c);
  return(-1);
}

long vorbis_book_codeword(codebook *book,int entry){
  if(book->c) /* only use with encode; decode optimizations are
                 allowed to break this */
    return book->codelist[entry];
  return -1;
}

long vorbis_book_codelen(codebook *book,int entry){
  if(book->c) /* only use with encode; decode optimizations are
                 allowed to break this */
    return book->c->lengthlist[entry];
  return -1;
}

#ifdef _V_SELFTEST

/* Unit tests of the dequantizer; this stuff will be OK
   cross-platform, I simply want to be sure that special mapping cases
   actually work properly; a bug could go unnoticed for a while */

#include <stdio.h>

/* cases:

   no mapping
   full, explicit mapping
   algorithmic mapping

   nonsequential
   sequential
*/

static long full_quantlist1[]={0,1,2,3,    4,5,6,7, 8,3,6,1};
static long partial_quantlist1[]={0,7,2};

/* no mapping */
static_codebook test1={
  4,16,
  NULL,
  0,
  0,0,0,0,
  NULL,
  0
};
static float *test1_result=NULL;

/* linear, full mapping, nonsequential */
static_codebook test2={
  4,3,
  NULL,
  2,
  -533200896,1611661312,4,0,
  full_quantlist1,
  0
};
static float test2_result[]={-3,-2,-1,0, 1,2,3,4, 5,0,3,-2};

/* linear, full mapping, sequential */
static_codebook test3={
  4,3,
  NULL,
  2,
  -533200896,1611661312,4,1,
  full_quantlist1,
  0
};
static float test3_result[]={-3,-5,-6,-6, 1,3,6,10, 5,5,8,6};

/* linear, algorithmic mapping, nonsequential */
static_codebook test4={
  3,27,
  NULL,
  1,
  -533200896,1611661312,4,0,
  partial_quantlist1,
  0
};
static float test4_result[]={-3,-3,-3, 4,-3,-3, -1,-3,-3,
                              -3, 4,-3, 4, 4,-3, -1, 4,-3,
                              -3,-1,-3, 4,-1,-3, -1,-1,-3,
                              -3,-3, 4, 4,-3, 4, -1,-3, 4,
                              -3, 4, 4, 4, 4, 4, -1, 4, 4,
                              -3,-1, 4, 4,-1, 4, -1,-1, 4,
                              -3,-3,-1, 4,-3,-1, -1,-3,-1,
                              -3, 4,-1, 4, 4,-1, -1, 4,-1,
                              -3,-1,-1, 4,-1,-1, -1,-1,-1};

/* linear, algorithmic mapping, sequential */
static_codebook test5={
  3,27,
  NULL,
  1,
  -533200896,1611661312,4,1,
  partial_quantlist1,
  0
};
static float test5_result[]={-3,-6,-9, 4, 1,-2, -1,-4,-7,
                              -3, 1,-2, 4, 8, 5, -1, 3, 0,
                              -3,-4,-7, 4, 3, 0, -1,-2,-5,
                              -3,-6,-2, 4, 1, 5, -1,-4, 0,
                              -3, 1, 5, 4, 8,12, -1, 3, 7,
                              -3,-4, 0, 4, 3, 7, -1,-2, 2,
                              -3,-6,-7, 4, 1, 0, -1,-4,-5,
                              -3, 1, 0, 4, 8, 7, -1, 3, 2,
                              -3,-4,-5, 4, 3, 2, -1,-2,-3};

void run_test(static_codebook *b,float *comp){
  float *out=_book_unquantize(b,b->entries,NULL);
  int i;

  if(comp){
    if(!out){
      fprintf(stderr,"_book_unquantize incorrectly returned NULL\n");
      exit(1);
    }

    for(i=0;i<b->entries*b->dim;i++)
      if(fabs(out[i]-comp[i])>.0001){
        fprintf(stderr,"disagreement in unquantized and reference data:\n"
                "position %d, %g != %g\n",i,out[i],comp[i]);
        exit(1);
      }

  }else{
    if(out){
      fprintf(stderr,"_book_unquantize returned a value array: \n"
              " correct result should have been NULL\n");
      exit(1);
    }
  }
  free(out);
}

int main(){
  /* run the nine dequant tests, and compare to the hand-rolled results */
  fprintf(stderr,"Dequant test 1... ");
  run_test(&test1,test1_result);
  fprintf(stderr,"OK\nDequant test 2... ");
  run_test(&test2,test2_result);
  fprintf(stderr,"OK\nDequant test 3... ");
  run_test(&test3,test3_result);
  fprintf(stderr,"OK\nDequant test 4... ");
  run_test(&test4,test4_result);
  fprintf(stderr,"OK\nDequant test 5... ");
  run_test(&test5,test5_result);
  fprintf(stderr,"OK\n\n");

  return(0);
}

#endif
