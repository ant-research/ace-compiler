#=============================================================================
#
# Copyright (c) Ant Group Co., Ltd
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# fhe layer: FHE compiler (ckks / poly / sihe lowering and driver)
#
#=============================================================================

add_subdirectory(util)
add_subdirectory(core)
add_subdirectory(opt)
add_subdirectory(cg)
add_subdirectory(sihe)
add_subdirectory(ckks)
add_subdirectory(poly)
add_subdirectory(driver)