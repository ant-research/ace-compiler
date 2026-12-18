#=============================================================================
#
# Copyright (c) Ant Group Co., Ltd
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# Union of the per-repository library helpers. The three projects now live in
# one build tree, so only the in-tree target lists are kept: the installed
# package lookup paths (find_air_lib / find_nn_lib / find_fhe_lib and
# find_package(ant-ace)) were removed on purpose.
#
#=============================================================================

# Set the list of libraries to build component air
function(set_air_lib)
  set(AIR_LIBS ${AIR_LIBS} AIRplugin AIRdriver AIRopt AIRcg AIRcore AIRbase AIRutil)
  set(AIR_UTLIBS ${AIR_LIBS} ${UT_LIBS} PARENT_SCOPE)
  set(AIR_BMLIBS ${AIR_LIBS} ${BM_LIBS} PARENT_SCOPE)

  set(AIR_LIBS ${AIR_LIBS} CACHE STRING "Global common libs of air")
endfunction()

# Set the list of libraries to build component nn
function(set_nn_lib)
  set(NN_LIBS ${NN_LIBS} NNllama NNdriver NNvector NNonnx2air NNopt NNonnx NNcore NNutil)
  set(NN_LIBS ${NN_LIBS} ${AIR_LIBS})
  set(NN_UTLIBS ${NN_LIBS} ${UT_LIBS} PARENT_SCOPE)
  set(NN_BMLIBS ${NN_LIBS} ${BM_LIBS} PARENT_SCOPE)

  set(NN_LIBS ${NN_LIBS} CACHE STRING "Global common libs of nn")
endfunction()

# Set the list of libraries to build component fhe
function(set_fhe_lib)
  set(FHE_LIBS ${FHE_LIBS} FHEdriver FHEpoly FHEckks FHEsihe FHEcg FHEopt FHEcore FHEutil)
  set(FHE_LIBS ${FHE_LIBS} ${NN_LIBS})
  set(FHE_UTLIBS ${FHE_LIBS} ${UT_LIBS} PARENT_SCOPE)
  set(FHE_BMLIBS ${FHE_LIBS} ${BM_LIBS} PARENT_SCOPE)

  set(FHE_LIBS ${FHE_LIBS} CACHE STRING "Global libs of fhe")
endfunction()