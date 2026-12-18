#=============================================================================
#
# Copyright (c) Ant Group Co., Ltd
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# nn layer: NN front-end (ONNX, onnx2air, vector lowering, llama)
#
#=============================================================================

# python / pybind11 / protobuf used by the NN front-end
find_nn_extralib(EXTRA_LIBS)

add_subdirectory(util)
add_subdirectory(core)
add_subdirectory(onnx)
add_subdirectory(onnx2air)
add_subdirectory(llama)
add_subdirectory(vector)
add_subdirectory(opt)
add_subdirectory(driver)