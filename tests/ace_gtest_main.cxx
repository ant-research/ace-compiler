//-*-c++-*-
//=============================================================================
//
// Copyright (c) Ant Group Co., Ltd
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//=============================================================================

#include "gtest/gtest.h"

/**
Shared main entry point for Google Test unit tests.

Every tests/<layer>/unit/<component> directory that does not provide its own
main() uses this file (see ace_add_unittest()).
*/
int main(int argc, char** argv) {
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
