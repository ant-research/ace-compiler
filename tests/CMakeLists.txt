#=============================================================================
#
# Copyright (c) Ant Group Co., Ltd
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# Unified test entry.
#
# Unit and integration targets are registered from the component
# CMakeLists.txt files through build_app_unittest() / build_app_test(), which
# resolve to tests/<layer>/{unit,integration}/<component>. This file drives
# the layer-level e2e suites and the optional fhe accuracy/perf suites.
#
# ctest labels: air|nn|fhe|rtlib x unit|integration|e2e|accuracy|perf
#
#=============================================================================

option(ACE_ENABLE_ACCURACY_TESTS "Register fhe accuracy/perf scripts with ctest" OFF)

if(AIR_BUILD_TEST AND IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/air/e2e")
  add_subdirectory(air/e2e)
endif()

if(NN_BUILD_TEST AND IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/nn/e2e")
  add_subdirectory(nn/e2e)
endif()

if(FHE_BUILD_TEST AND IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/fhe/e2e")
  add_subdirectory(fhe/e2e)
endif()

if(ACE_ENABLE_ACCURACY_TESTS AND FHE_BUILD_TEST)
  set(FHE_ACCURACY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/fhe/accuracy")
  set(FHE_PERF_DIR "${CMAKE_CURRENT_SOURCE_DIR}/fhe/perf")
  if(EXISTS "${FHE_ACCURACY_DIR}/run_accuracy.py")
    add_test(NAME fhe_accuracy
             COMMAND ${PYTHON_EXECUTABLE} ${FHE_ACCURACY_DIR}/run_accuracy.py
             WORKING_DIRECTORY ${FHE_ACCURACY_DIR})
    set_tests_properties(fhe_accuracy PROPERTIES LABELS "accuracy;fhe")
  endif()
  if(EXISTS "${FHE_PERF_DIR}/run_perf.py")
    add_test(NAME fhe_perf
             COMMAND ${PYTHON_EXECUTABLE} ${FHE_PERF_DIR}/run_perf.py
             WORKING_DIRECTORY ${FHE_PERF_DIR})
    set_tests_properties(fhe_perf PROPERTIES LABELS "perf;fhe")
  endif()
endif()