// libjpeg's interface, as far as the game's wrapper in jpeg.cpp uses it:
// declarations only. The structs are libjpeg 6b's
// (thirdparty/jpeg-6b/jpeglib.h) with the game's jconfig.h (boolean an unsigned
// char): their members land at the offsets jpeg.cpp's code reads and writes,
// and their sizes are the ones it passes to jpeg_CreateCompress and
// jpeg_CreateDecompress (0x168 and 0x1b0) and its frames give jpeg_error_mgr
// (0x84). The library's own module structs are left incomplete, as jpeg.cpp
// only holds pointers to them; only the functions jpeg.cpp calls are declared.
#pragma once

#if defined(GTASA_PORT_IJG_JPEGLIB)
// The Linux port builds libjpeg 6b from thirdparty/ and compiles jpeg.cpp
// against its real header (port/linux's CMakeLists.txt): the layout below is
// i386's, so on a 64-bit target the sizes passed to jpeg_CreateCompress and
// jpeg_CreateDecompress, and the error manager jpeg_std_error fills, would be
// too small
#include <stdio.h> // FILE, which libjpeg's jpeglib.h uses without including it

// libjpeg's jmorecfg.h defines FAR (empty, as windows.h's is): windows.h's goes
// first, so it isn't a redefinition (#5854: MSVC's C4005)
#undef FAR
#if defined(PLATFORM_3DS) && defined(__cplusplus)
extern "C" {
#include <jpeglib.h>
}
#else
#include <jpeglib.h>
#endif
#else

#include <stddef.h>

// returned in al and tested with test al, al: Windows' unsigned char, not an
// int
typedef unsigned char boolean;
typedef unsigned char JSAMPLE;
typedef JSAMPLE *JSAMPROW;
typedef JSAMPROW *JSAMPARRAY;
typedef unsigned int JDIMENSION;
typedef unsigned char JOCTET;
typedef unsigned char UINT8;
typedef unsigned short UINT16;

#define DCTSIZE2 64
#define NUM_QUANT_TBLS 4
#define NUM_HUFF_TBLS 4
#define NUM_ARITH_TBLS 16
#define MAX_COMPS_IN_SCAN 4
#define C_MAX_BLOCKS_IN_MCU 10
#define D_MAX_BLOCKS_IN_MCU 10

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#define JPEG_LIB_VERSION 62
#define JPEG_HEADER_OK 1

enum J_COLOR_SPACE {
  JCS_UNKNOWN,
  JCS_GRAYSCALE,
  JCS_RGB,
  JCS_YCbCr,
  JCS_CMYK,
  JCS_YCCK,
};

enum J_DCT_METHOD {
  JDCT_ISLOW,
  JDCT_IFAST,
  JDCT_FLOAT,
};

enum J_DITHER_MODE {
  JDITHER_NONE,
  JDITHER_ORDERED,
  JDITHER_FS,
};

// libjpeg's own, which jpeg.cpp only points at
struct JQUANT_TBL;
struct JHUFF_TBL;
struct jpeg_component_info;
struct jpeg_scan_info;
struct jpeg_marker_struct;
typedef jpeg_marker_struct *jpeg_saved_marker_ptr;
struct jpeg_memory_mgr;
struct jpeg_progress_mgr;
struct jpeg_comp_master;
struct jpeg_c_main_controller;
struct jpeg_c_prep_controller;
struct jpeg_c_coef_controller;
struct jpeg_marker_writer;
struct jpeg_color_converter;
struct jpeg_downsampler;
struct jpeg_forward_dct;
struct jpeg_entropy_encoder;
struct jpeg_decomp_master;
struct jpeg_d_main_controller;
struct jpeg_d_coef_controller;
struct jpeg_d_post_controller;
struct jpeg_input_controller;
struct jpeg_marker_reader;
struct jpeg_entropy_decoder;
struct jpeg_inverse_dct;
struct jpeg_upsampler;
struct jpeg_color_deconverter;
struct jpeg_color_quantizer;

struct jpeg_common_struct;
struct jpeg_compress_struct;
struct jpeg_decompress_struct;
typedef jpeg_common_struct *j_common_ptr;
typedef jpeg_compress_struct *j_compress_ptr;
typedef jpeg_decompress_struct *j_decompress_ptr;

// 0x84 bytes, as the frames of JPegCompressScreen and JPegDecompressToRaster
// have it
struct jpeg_error_mgr {
  void (*error_exit)(j_common_ptr cinfo);
  void (*emit_message)(j_common_ptr cinfo, int msg_level);
  void (*output_message)(j_common_ptr cinfo);
  void (*format_message)(j_common_ptr cinfo, char *buffer);
  void (*reset_error_mgr)(j_common_ptr cinfo);
  int msg_code;
  union {
    int i[8];
    char s[80];
  } msg_parm;
  int trace_level;
  long num_warnings;
  const char *const *jpeg_message_table;
  int last_jpeg_message;
  const char *const *addon_message_table;
  int first_addon_message;
  int last_addon_message;
};

struct jpeg_destination_mgr {
  JOCTET *next_output_byte;
  size_t free_in_buffer;
  void (*init_destination)(j_compress_ptr cinfo);
  boolean (*empty_output_buffer)(j_compress_ptr cinfo);
  void (*term_destination)(j_compress_ptr cinfo);
};

struct jpeg_source_mgr {
  const JOCTET *next_input_byte;
  size_t bytes_in_buffer;
  void (*init_source)(j_decompress_ptr cinfo);
  boolean (*fill_input_buffer)(j_decompress_ptr cinfo);
  void (*skip_input_data)(j_decompress_ptr cinfo, long num_bytes);
  boolean (*resync_to_restart)(j_decompress_ptr cinfo, int desired);
  void (*term_source)(j_decompress_ptr cinfo);
};

// the fields both master structs start with (libjpeg's jpeg_common_fields)
struct jpeg_common_struct {
  jpeg_error_mgr *err;
  jpeg_memory_mgr *mem;
  jpeg_progress_mgr *progress;
  void *client_data;
  boolean is_decompressor;
  int global_state;
};

// 0x168 bytes
struct jpeg_compress_struct {
  jpeg_error_mgr *err; // 0x0
  jpeg_memory_mgr *mem;
  jpeg_progress_mgr *progress;
  void *client_data;
  boolean is_decompressor;
  int global_state;
  jpeg_destination_mgr *dest; // 0x18
  JDIMENSION image_width;     // 0x1c
  JDIMENSION image_height;
  int input_components;
  J_COLOR_SPACE in_color_space; // 0x28
  double input_gamma;
  int data_precision;
  int num_components;
  J_COLOR_SPACE jpeg_color_space;
  jpeg_component_info *comp_info;
  JQUANT_TBL *quant_tbl_ptrs[NUM_QUANT_TBLS];
  JHUFF_TBL *dc_huff_tbl_ptrs[NUM_HUFF_TBLS];
  JHUFF_TBL *ac_huff_tbl_ptrs[NUM_HUFF_TBLS];
  UINT8 arith_dc_L[NUM_ARITH_TBLS];
  UINT8 arith_dc_U[NUM_ARITH_TBLS];
  UINT8 arith_ac_K[NUM_ARITH_TBLS];
  int num_scans;
  const jpeg_scan_info *scan_info;
  boolean raw_data_in;
  boolean arith_code;
  boolean optimize_coding;
  boolean CCIR601_sampling;
  int smoothing_factor;
  J_DCT_METHOD dct_method; // 0xb8
  unsigned int restart_interval;
  int restart_in_rows;
  boolean write_JFIF_header;
  UINT8 JFIF_major_version;
  UINT8 JFIF_minor_version;
  UINT8 density_unit;
  UINT16 X_density;
  UINT16 Y_density;
  boolean write_Adobe_marker;
  JDIMENSION next_scanline; // 0xd0
  boolean progressive_mode;
  int max_h_samp_factor;
  int max_v_samp_factor;
  JDIMENSION total_iMCU_rows;
  int comps_in_scan;
  jpeg_component_info *cur_comp_info[MAX_COMPS_IN_SCAN];
  JDIMENSION MCUs_per_row;
  JDIMENSION MCU_rows_in_scan;
  int blocks_in_MCU;
  int MCU_membership[C_MAX_BLOCKS_IN_MCU];
  int Ss, Se, Ah, Al;
  jpeg_comp_master *master;
  jpeg_c_main_controller *main;
  jpeg_c_prep_controller *prep;
  jpeg_c_coef_controller *coef;
  jpeg_marker_writer *marker;
  jpeg_color_converter *cconvert;
  jpeg_downsampler *downsample;
  jpeg_forward_dct *fdct;
  jpeg_entropy_encoder *entropy;
  jpeg_scan_info *script_space;
  int script_space_size;
};

// 0x1b0 bytes
struct jpeg_decompress_struct {
  jpeg_error_mgr *err; // 0x0
  jpeg_memory_mgr *mem;
  jpeg_progress_mgr *progress;
  void *client_data;
  boolean is_decompressor;
  int global_state;
  jpeg_source_mgr *src; // 0x18
  JDIMENSION image_width;
  JDIMENSION image_height;
  int num_components;
  J_COLOR_SPACE jpeg_color_space;
  J_COLOR_SPACE out_color_space;
  unsigned int scale_num, scale_denom;
  double output_gamma;
  boolean buffered_image;
  boolean raw_data_out;
  J_DCT_METHOD dct_method; // 0x44
  boolean do_fancy_upsampling;
  boolean do_block_smoothing;
  boolean quantize_colors;
  J_DITHER_MODE dither_mode;
  boolean two_pass_quantize;
  int desired_number_of_colors;
  boolean enable_1pass_quant;
  boolean enable_external_quant;
  boolean enable_2pass_quant;
  JDIMENSION output_width;
  JDIMENSION output_height; // 0x60
  int out_color_components;
  int output_components;
  int rec_outbuf_height;
  int actual_number_of_colors;
  JSAMPARRAY colormap;
  JDIMENSION output_scanline; // 0x78
  int input_scan_number;
  JDIMENSION input_iMCU_row;
  int output_scan_number;
  JDIMENSION output_iMCU_row;
  int (*coef_bits)[DCTSIZE2];
  JQUANT_TBL *quant_tbl_ptrs[NUM_QUANT_TBLS];
  JHUFF_TBL *dc_huff_tbl_ptrs[NUM_HUFF_TBLS];
  JHUFF_TBL *ac_huff_tbl_ptrs[NUM_HUFF_TBLS];
  int data_precision;
  jpeg_component_info *comp_info;
  boolean progressive_mode;
  boolean arith_code;
  UINT8 arith_dc_L[NUM_ARITH_TBLS];
  UINT8 arith_dc_U[NUM_ARITH_TBLS];
  UINT8 arith_ac_K[NUM_ARITH_TBLS];
  unsigned int restart_interval;
  boolean saw_JFIF_marker;
  UINT8 JFIF_major_version;
  UINT8 JFIF_minor_version;
  UINT8 density_unit;
  UINT16 X_density;
  UINT16 Y_density;
  boolean saw_Adobe_marker;
  UINT8 Adobe_transform;
  boolean CCIR601_sampling;
  jpeg_saved_marker_ptr marker_list;
  int max_h_samp_factor;
  int max_v_samp_factor;
  int min_DCT_scaled_size;
  JDIMENSION total_iMCU_rows;
  JSAMPLE *sample_range_limit;
  int comps_in_scan;
  jpeg_component_info *cur_comp_info[MAX_COMPS_IN_SCAN];
  JDIMENSION MCUs_per_row;
  JDIMENSION MCU_rows_in_scan;
  int blocks_in_MCU;
  int MCU_membership[D_MAX_BLOCKS_IN_MCU];
  int Ss, Se, Ah, Al;
  int unread_marker;
  jpeg_decomp_master *master;
  jpeg_d_main_controller *main;
  jpeg_d_coef_controller *coef;
  jpeg_d_post_controller *post;
  jpeg_input_controller *inputctl;
  jpeg_marker_reader *marker;
  jpeg_entropy_decoder *entropy;
  jpeg_inverse_dct *idct;
  jpeg_upsampler *upsample;
  jpeg_color_deconverter *cconvert;
  jpeg_color_quantizer *cquantize;
};

jpeg_error_mgr *jpeg_std_error(jpeg_error_mgr *err);
void jpeg_CreateCompress(j_compress_ptr cinfo, int version, size_t structsize);
void jpeg_CreateDecompress(j_decompress_ptr cinfo, int version,
                           size_t structsize);
void jpeg_destroy_compress(j_compress_ptr cinfo);
void jpeg_destroy_decompress(j_decompress_ptr cinfo);
void jpeg_set_defaults(j_compress_ptr cinfo);
void jpeg_start_compress(j_compress_ptr cinfo, boolean write_all_tables);
JDIMENSION jpeg_write_scanlines(j_compress_ptr cinfo, JSAMPARRAY scanlines,
                                JDIMENSION num_lines);
void jpeg_finish_compress(j_compress_ptr cinfo);
int jpeg_read_header(j_decompress_ptr cinfo, boolean require_image);
boolean jpeg_start_decompress(j_decompress_ptr cinfo);
JDIMENSION jpeg_read_scanlines(j_decompress_ptr cinfo, JSAMPARRAY scanlines,
                               JDIMENSION max_lines);
boolean jpeg_finish_decompress(j_decompress_ptr cinfo);
boolean jpeg_resync_to_restart(j_decompress_ptr cinfo, int desired);

#define jpeg_create_compress(cinfo)                                            \
  jpeg_CreateCompress((cinfo), JPEG_LIB_VERSION, sizeof(jpeg_compress_struct))
#define jpeg_create_decompress(cinfo)                                          \
  jpeg_CreateDecompress((cinfo), JPEG_LIB_VERSION,                             \
                        sizeof(jpeg_decompress_struct))

#endif
