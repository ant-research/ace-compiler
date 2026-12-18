#=============================================================================
#
# Copyright (c) Ant Group Co., Ltd
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# ace-cmplr: unified FHE compiler (air-infra + nn-addon + fhe-cmplr)
#
#=============================================================================

cmake_minimum_required(VERSION 3.13)

include_guard(GLOBAL)

project(ace-cmplr C CXX)

set(ACE_VERSION_MAJOR 0)
set(ACE_VERSION_MINOR 0)
set(ACE_VERSION_PATCH 1)
set(ACE_VERSION ${ACE_VERSION_MAJOR}.${ACE_VERSION_MINOR}.${ACE_VERSION_PATCH})

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Policy CMP0148 is not set: The FindPythonInterp and FindPythonLibs modules are removed.
# But the pybind11 package is still useful, suppressing the warning for now.
if(POLICY CMP0148)
  cmake_policy(SET CMP0148 OLD)
endif()

# Add path for custom CMake modules.
list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake/modules")

include(cmake/function_common.cmake)
include(cmake/function_library.cmake)
include(cmake/function_extralib.cmake)
include(cmake/function_option.cmake)
include(cmake/function_app.cmake)
include(cmake/function_rtlibrary.cmake)

# Read package configure information
read_package_config(${PROJECT_SOURCE_DIR})
set(PACKAGE_VERSION
  ${PACKAGE_VERSION_MAJOR}.${PACKAGE_VERSION_MINOR}.${PACKAGE_VERSION_PATCH})
message(STATUS "PACKAGE_NAME                   : ${PACKAGE_NAME}")
message(STATUS "PACKAGE_VERSION                : ${PACKAGE_VERSION}")

set_package_env(${PROJECT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}
    ${PROJECT_SOURCE_DIR}/devtools)

#--------------------------------------------------------------------
# Build options
#--------------------------------------------------------------------
if(NOT PACKAGE_BASE_DIR)
  set(PACKAGE_BASE_DIR ${PROJECT_SOURCE_DIR})
endif()

option(BUILD_STATIC        "Control whether to build the static libraries"  ON)
option(BUILD_SHARED        "Control whether to build the shared libraries" OFF)
option(BUILD_UNITTEST      "Control whether to build the unittest"          ON)
option(BUILD_BENCH         "Control whether to build the benmark"           ON)
option(BUILD_DOC           "Control whether to build API documentation"    OFF)
option(BUILD_TCM           "Control whether to analysis memory"             OFF)

option(AIR_BUILD_TEST      "Control whether to build the tests"             ON)
option(AIR_INSTALL_APP     "Control whether to install the APPs"            ON)

option(NN_BUILD_TEST       "Control whether to build the tests"             ON)
option(NN_INSTALL_APP      "Control whether to install the APPs"            ON)

option(FHE_BUILD_TEST      "Control whether to build the tests"             ON)
option(FHE_INSTALL_APP     "Control whether to install the APPs"            ON)
option(FHE_ENABLE_SEAL     "Control whether to build with SEAL libraries"   ON)
option(FHE_ENABLE_SEAL_BTS "Control whether to build with SEAL_BTS libraries" OFF)
option(FHE_ENABLE_OPENFHE  "Control whether to build with OPENFHE libraries" ON)
option(FHE_ENABLE_PHANTOM  "Control whether to build with PHANTOM libraries" OFF)
option(FHE_ENABLE_ACE      "Control whether to build with ACE libraries"    OFF)
option(BUILD_WITH_OPENMP   "Control whether to build with OpenMP libraries" OFF)

if(NOT DEFINED FHE_SEED_MODE)
  set(FHE_SEED_MODE "prng" CACHE STRING "Default seed mode")
endif()
if(NOT DEFINED FHE_SUPPORT_HPU)
  set(FHE_SUPPORT_HPU OFF CACHE BOOL "Default not supported HPU features")
endif()

# Check commit : BUILD_GIT_COMMIT
string(TIMESTAMP BUILD_TIMESTAMP "%Y-%m-%d %H:%M:%S")
check_code_revision("${PROJECT_NAME}" BUILD_GIT_COMMIT)

# Check option : -DCMAKE_BUILD_TYPE
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE "Debug" CACHE STRING
        "Set the default type of build" FORCE)
else()
  check_build_type(${CMAKE_BUILD_TYPE})
endif()

### Print options
message(STATUS "PROJECT_SOURCE_DIR             : ${PROJECT_SOURCE_DIR}")
message(STATUS "CMAKE_BUILD_TYPE               : ${CMAKE_BUILD_TYPE}")
message(STATUS "BUILD_STATIC                   : ${BUILD_STATIC}")
message(STATUS "BUILD_SHARED                   : ${BUILD_SHARED}")
message(STATUS "BUILD_UNITTEST                 : ${BUILD_UNITTEST}")
message(STATUS "BUILD_BENCH                    : ${BUILD_BENCH}")
message(STATUS "BUILD_DOC                      : ${BUILD_DOC}")
message(STATUS "BUILD_TCM                      : ${BUILD_TCM}")
message(STATUS "AIR_BUILD_TEST                 : ${AIR_BUILD_TEST}")
message(STATUS "NN_BUILD_TEST                  : ${NN_BUILD_TEST}")
message(STATUS "FHE_BUILD_TEST                 : ${FHE_BUILD_TEST}")
message(STATUS "BUILD_WITH_OPENMP              : ${BUILD_WITH_OPENMP}")
message(STATUS "BUILD_TIMESTAMP                : ${BUILD_TIMESTAMP}")
message(STATUS "BUILD_GIT_COMMIT               : ${BUILD_GIT_COMMIT}")

#--------------------------------------------------------------------
# Logic: Configure
#--------------------------------------------------------------------
# dependency umbrella targets used by components via add_dependencies()
add_custom_target(air_depend)
add_custom_target(nn_depend)
add_custom_target(fhe_depend)
add_custom_target(ace_depend)
add_dependencies(ace_depend air_depend nn_depend fhe_depend)

# external test dependencies
if(BUILD_UNITTEST)
  include(unittest)
  add_dependencies(ace_depend gtest)
endif()
if(BUILD_TCM)
  include(gperftools)
endif()
include(CheckSymbolExists)

# for generate configure
configure_file(
  "${PROJECT_SOURCE_DIR}/config.in"
  "${CMAKE_BINARY_DIR}/include/config.h"
)

# for generate user message
gen_errmsg(${PYTHON_EXECUTABLE})

# generate domain opcodes for NN
gen_domain_od(
  "${PROJECT_SOURCE_DIR}/src/air/irgen/od/odgen.py"
  "${PROJECT_SOURCE_DIR}/src/nn/core/od/opcode_def.yml"
  "${CMAKE_BINARY_DIR}/include/nn/core"
  nn
)
add_dependencies(nn_depend nn_od)

#--------------------------------------------------------------------
# Logic: Target
#--------------------------------------------------------------------
# for glob include list
set(PACKAGE_INC_DIR "${PROJECT_SOURCE_DIR}/include" CACHE STRING "List of glob include")
add_inc_list("${PROJECT_SOURCE_DIR}/include;${PROJECT_SOURCE_DIR}/include/rt;${CMAKE_BINARY_DIR}/include")
include_directories("${PACKAGE_INC_DIR}")

# set global libraries
set_air_lib()
set_nn_lib()
set_fhe_lib()

# add glob depends for allace
add_custom_target(allace DEPENDS ace_depend)

# enable ctest
if(AIR_BUILD_TEST OR NN_BUILD_TEST OR FHE_BUILD_TEST OR BUILD_UNITTEST OR BUILD_BENCH)
  enable_testing()
endif()

# build the three compiler layers in dependency order
add_subdirectory(src/air)
add_subdirectory(src/nn)

# rtlib is a standalone sub-build driven by ExternalProject.
# It must come after nn targets exist because it depends on NN_LIBS targets.
include(fhe_rtlib)

add_subdirectory(src/fhe)

# build unified tests (unit/integration targets are created by components,
# e2e/accuracy/perf are driven here)
if(AIR_BUILD_TEST OR NN_BUILD_TEST OR FHE_BUILD_TEST OR BUILD_UNITTEST)
  add_subdirectory(tests)
endif()

# build doc
if(BUILD_DOC)
  build_app_doc(FHE_INSTALL_APP "ace-cmplr" "${PROJECT_SOURCE_DIR}/doc/fhe")
endif()

#--------------------------------------------------------------------
# Logic: Package
#--------------------------------------------------------------------
install(DIRECTORY include/ DESTINATION include)

install(FILES
    ${PROJECT_SOURCE_DIR}/cmake/function_common.cmake
    ${PROJECT_SOURCE_DIR}/cmake/function_app.cmake
    ${PROJECT_SOURCE_DIR}/cmake/function_library.cmake
    ${PROJECT_SOURCE_DIR}/cmake/function_extralib.cmake
    ${PROJECT_SOURCE_DIR}/cmake/function_option.cmake
    ${PROJECT_SOURCE_DIR}/cmake/function_rtlibrary.cmake
    DESTINATION share/${PACKAGE_NAME}/cmake/${PROJECT_NAME}
)

install(DIRECTORY
    ${PROJECT_SOURCE_DIR}/devtools/
    DESTINATION share/${PACKAGE_NAME}/devtools
)

include(CMakePackageConfigHelpers)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}_Version.cmake"
    VERSION ${ACE_VERSION}
    COMPATIBILITY AnyNewerVersion
)

configure_file(
    "${CMAKE_CURRENT_LIST_DIR}/cmake/ace-config.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/${PACKAGE_NAME}Config.cmake"
    @ONLY
)

install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/${PACKAGE_NAME}Config.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}_Version.cmake"
    DESTINATION share/${PACKAGE_NAME}
)