/*
 * jsimddct.h
 *
 * Copyright 2009 Pierre Ossman <ossman@cendio.se> for Cendio AB
 *
 * Based on the x86 SIMD extension for IJG JPEG library,
 * Copyright (C) 1999-2006, MIYASAKA Masaru.
 * For conditions of distribution and use, see copyright notice in jsimdext.inc
 *
 */

JEXTERN(int) jsimd_can_convsamp(void);
JEXTERN(int) jsimd_can_convsamp_float(void);

JEXTERN(void) jsimd_convsamp(JSAMPARRAY sample_data, JDIMENSION start_col,
                            DCTELEM *workspace);
JEXTERN(void) jsimd_convsamp_float(JSAMPARRAY sample_data, JDIMENSION start_col,
                                  FAST_FLOAT *workspace);

JEXTERN(int) jsimd_can_fdct_islow(void);
JEXTERN(int) jsimd_can_fdct_ifast(void);
JEXTERN(int) jsimd_can_fdct_float(void);

JEXTERN(void) jsimd_fdct_islow(DCTELEM *data);
JEXTERN(void) jsimd_fdct_ifast(DCTELEM *data);
JEXTERN(void) jsimd_fdct_float(FAST_FLOAT *data);

JEXTERN(int) jsimd_can_quantize(void);
JEXTERN(int) jsimd_can_quantize_float(void);

JEXTERN(void) jsimd_quantize(JCOEFPTR coef_block, DCTELEM *divisors,
                            DCTELEM *workspace);
JEXTERN(void) jsimd_quantize_float(JCOEFPTR coef_block, FAST_FLOAT *divisors,
                                  FAST_FLOAT *workspace);

JEXTERN(int) jsimd_can_idct_2x2(void);
JEXTERN(int) jsimd_can_idct_4x4(void);
JEXTERN(int) jsimd_can_idct_6x6(void);
JEXTERN(int) jsimd_can_idct_12x12(void);

JEXTERN(void) jsimd_idct_2x2(j_decompress_ptr cinfo,
                            jpeg_component_info *compptr, JCOEFPTR coef_block,
                            JSAMPARRAY output_buf, JDIMENSION output_col);
JEXTERN(void) jsimd_idct_4x4(j_decompress_ptr cinfo,
                            jpeg_component_info *compptr, JCOEFPTR coef_block,
                            JSAMPARRAY output_buf, JDIMENSION output_col);
JEXTERN(void) jsimd_idct_6x6(j_decompress_ptr cinfo,
                            jpeg_component_info *compptr, JCOEFPTR coef_block,
                            JSAMPARRAY output_buf, JDIMENSION output_col);
JEXTERN(void) jsimd_idct_12x12(j_decompress_ptr cinfo,
                              jpeg_component_info *compptr,
                              JCOEFPTR coef_block, JSAMPARRAY output_buf,
                              JDIMENSION output_col);

JEXTERN(int) jsimd_can_idct_islow(void);
JEXTERN(int) jsimd_can_idct_ifast(void);
JEXTERN(int) jsimd_can_idct_float(void);

JEXTERN(void) jsimd_idct_islow(j_decompress_ptr cinfo,
                              jpeg_component_info *compptr,
                              JCOEFPTR coef_block, JSAMPARRAY output_buf,
                              JDIMENSION output_col);
JEXTERN(void) jsimd_idct_ifast(j_decompress_ptr cinfo,
                              jpeg_component_info *compptr,
                              JCOEFPTR coef_block, JSAMPARRAY output_buf,
                              JDIMENSION output_col);
JEXTERN(void) jsimd_idct_float(j_decompress_ptr cinfo,
                              jpeg_component_info *compptr,
                              JCOEFPTR coef_block, JSAMPARRAY output_buf,
                              JDIMENSION output_col);
