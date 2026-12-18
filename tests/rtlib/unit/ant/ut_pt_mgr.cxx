//-*-c++-*-
//=============================================================================
//
// Copyright (c) Ant Group Co., Ltd
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//=============================================================================

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ckks/encoder.h"
#include "ckks/param.h"
#include "ckks/plain.h"
#include "ckks/plaintext.h"
#include "common/pt_mgr.h"
#include "common/rt_api.h"
#include "common/rt_env.h"
#include "context/ckks_context.h"
#include "fhe/core/rt_data_def.h"
#include "fhe/core/rt_encode_api.h"
#include "fhe/core/rt_version.h"
#include "gtest/gtest.h"
#include "poly/rns_poly.h"

namespace {

using fhe::core::DATA_FILE_HDR;
using fhe::core::DATA_LUT_ENTRY;

class TEST_PT_MGR : public ::testing::Test {
protected:
  void SetUp() override {
    _params = Alloc_ckks_parameter();
    Set_global_params((PTR_TY)_params);
    Init_ckks_parameters_with_prime_size(_params, _degree, HE_STD_NOT_SET, 4, 4,
                                         60, 54, 0);
    _encoder = Alloc_ckks_encoder(_params);
    Set_global_encoder((PTR_TY)_encoder);
  }

  void TearDown() override {
    // keep Pt_mgr_init's environment deterministic for other tests
    unsetenv(ENV_PT_ENTRY_COUNT);
    unsetenv(ENV_PT_PREFETCH_COUNT);
    unsetenv(ENV_RT_DATA_ASYNC_READ);
    Finalize_context();
  }

  //! @brief Serialize two plaintext buffers as a DE_PLAINTEXT rt-data file,
  //! mirroring RT_DATA_WRITER's layout: header page, page-aligned entries,
  //! LUT directly after the last entry.
  static void Write_data_file(const char* path, struct PLAINTEXT_BUFFER* buf0,
                              struct PLAINTEXT_BUFFER* buf1) {
    const uint64_t align   = DATA_FILE_PAGE_SIZE;  // 1 << _ent_align (12)
    const uint64_t size0   = Plain_buffer_length(buf0);
    const uint64_t size1   = Plain_buffer_length(buf1);
    const uint64_t ofst0   = align;
    const uint64_t ofst1   = ofst0 + (size0 + align - 1) / align * align;
    const uint64_t lut_ofst = ofst1 + size1;

    DATA_FILE_HDR hdr;
    memset(&hdr, 0, sizeof(hdr));
    memcpy(hdr._magic, DATA_FILE_MAGIC, sizeof(hdr._magic));
    hdr._rt_ver    = RT_VERSION_FULL;
    hdr._ent_type  = (uint8_t)fhe::core::DE_PLAINTEXT;
    hdr._ent_align = 12;
    hdr._ent_count = 2;
    hdr._lut_ofst  = lut_ofst;

    DATA_LUT_ENTRY lut[2];
    memset(lut, 0, sizeof(lut));
    lut[0]._index    = 0;
    lut[0]._size     = (uint32_t)size0;
    lut[0]._scale    = 1;
    lut[0]._level    = 0;
    lut[0]._ent_ofst = ofst0;
    lut[1]._index    = 1;
    lut[1]._size     = (uint32_t)size1;
    lut[1]._scale    = 1;
    lut[1]._level    = 0;
    lut[1]._ent_ofst = ofst1;

    FILE* fp = fopen(path, "w");
    ASSERT_NE(fp, nullptr);
    ASSERT_EQ(fwrite(&hdr, sizeof(hdr), 1, fp), 1u);
    ASSERT_EQ(fseek(fp, ofst0, SEEK_SET), 0);
    ASSERT_EQ(fwrite(buf0, size0, 1, fp), 1u);
    ASSERT_EQ(fseek(fp, ofst1, SEEK_SET), 0);
    ASSERT_EQ(fwrite(buf1, size1, 1, fp), 1u);
    ASSERT_EQ(fseek(fp, lut_ofst, SEEK_SET), 0);
    ASSERT_EQ(fwrite(lut, sizeof(lut), 1, fp), 1u);
    ASSERT_EQ(fclose(fp), 0);
  }

  size_t          _degree = 32;
  CKKS_PARAMETER* _params = nullptr;
  CKKS_ENCODER*   _encoder = nullptr;
};

//! With no data file loaded every poly is program-owned and freed.
TEST_F(TEST_PT_MGR, Free_without_data_file_frees_owned_poly) {
  POLYNOMIAL poly;
  Alloc_poly_data(&poly, _degree, 2, 0);
  ASSERT_NE(poly._data, nullptr);
  Free_data(&poly);
  EXPECT_EQ(poly._data, nullptr);
  EXPECT_EQ(poly._num_alloc_primes, 0u);
}

//! NULL handle and NULL coefficient buffer are no-ops.
TEST_F(TEST_PT_MGR, Free_null_and_uninitialized_poly_is_noop) {
  Free_data(nullptr);
  POLYNOMIAL poly;
  memset(&poly, 0, sizeof(poly));
  Free_data(&poly);
  EXPECT_EQ(poly._data, nullptr);
}

//! With a DE_PLAINTEXT file loaded, Free_data skips the cache-borrowed
//! polys and frees owned ones.
TEST_F(TEST_PT_MGR, Plaintext_file_skips_cache_borrowed_frees_owned) {
  float                 input0[4] = {1, 2, 3, 4};
  float                 input1[4] = {5, 6, 7, 8};
  struct PLAINTEXT_BUFFER* buf0 = Encode_plain_buffer(input0, 4, 1, 0);
  struct PLAINTEXT_BUFFER* buf1 = Encode_plain_buffer(input1, 4, 1, 0);
  ASSERT_NE(buf0, nullptr);
  ASSERT_NE(buf1, nullptr);
  // every entry must fit the fixed-size cache slot Pt_mgr_init allocates
  ASSERT_LE(Plain_buffer_length(buf0), Max_plain_buffer_length());

  const char* path = "ut_pt_mgr_data.bin";
  Write_data_file(path, buf0, buf1);

  // 2 cache slots (one per entry), no lookahead prefetch, synchronous read
  setenv(ENV_PT_ENTRY_COUNT, "2", 1);
  setenv(ENV_PT_PREFETCH_COUNT, "0", 1);
  setenv(ENV_RT_DATA_ASYNC_READ, "0", 1);
  ASSERT_TRUE(Pt_mgr_init(path));

  // a poly served by Pt_get borrows its coefficients from the cache:
  // Free_data must leave it untouched
  PLAIN pt0 = (PLAIN)Pt_get(0, 4, 1, 0);
  ASSERT_NE(pt0, nullptr);
  int64_t* data0 = Get_poly_coeffs(Get_plain_poly(pt0));
  ASSERT_NE(data0, nullptr);
  Free_data(Get_plain_poly(pt0));
  EXPECT_EQ(Get_poly_coeffs(Get_plain_poly(pt0)), data0);

  // generated code copies the PLAIN from Pt_from_msg (whose plaintext
  // branch is Pt_get above) by value; the ownership test must key on
  // the coefficient pointer, not the struct
  PLAINTEXT copy = *pt0;
  Free_data(&copy._poly);
  EXPECT_EQ(copy._poly._data, data0);

  // a second entry lands in the other cache slot and is likewise protected
  PLAIN pt1 = (PLAIN)Pt_get(1, 4, 1, 0);
  ASSERT_NE(pt1, nullptr);
  int64_t* data1 = Get_poly_coeffs(Get_plain_poly(pt1));
  ASSERT_NE(data1, nullptr);
  EXPECT_NE(data0, data1);
  Free_data(Get_plain_poly(pt1));
  EXPECT_EQ(Get_poly_coeffs(Get_plain_poly(pt1)), data1);

  // a program-owned poly is still freed while the file is loaded
  POLYNOMIAL owned;
  Alloc_poly_data(&owned, _degree, 2, 0);
  ASSERT_NE(owned._data, nullptr);
  Free_data(&owned);
  EXPECT_EQ(owned._data, nullptr);

  Pt_mgr_fini();

  // after fini the manager is back to "no data file": owned frees still work
  POLYNOMIAL late;
  Alloc_poly_data(&late, _degree, 2, 0);
  ASSERT_NE(late._data, nullptr);
  Free_data(&late);
  EXPECT_EQ(late._data, nullptr);

  Free_plain_buffer(buf0);
  Free_plain_buffer(buf1);
  remove(path);
}

}  // namespace
