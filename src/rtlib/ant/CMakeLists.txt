#=============================================================================
#
# Copyright (c) Ant Group Co., Ltd
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
#=============================================================================

set(RT_ANT_SRC_FILES)
file(GLOB_RECURSE RT_ANT_SRC_FILES CONFIGURE_DEPENDS
      context/src/*.c
      ckks/src/*.c
      poly/src/*.c
      lpoly/src/*.c
      hal/src/*.c
      util/src/*.c )

# Because the Bare system does not support file sytem, So let's do that for now
if(RTLIB_ENABLE_LINUX)
  file(GLOB_RECURSE LINUX_SRC_FILES CONFIGURE_DEPENDS porting/pt_mgr.c)
  list(APPEND RT_ANT_SRC_FILES ${LINUX_SRC_FILES})
else()
  file(GLOB_RECURSE BARE_SRC_FILES CONFIGURE_DEPENDS porting/pt_mgr_bare.c)
  list(APPEND RT_ANT_SRC_FILES ${BARE_SRC_FILES})
endif()

file(GLOB_RECURSE RT_ANT_ENCODE_FILES CONFIGURE_DEPENDS
      encode/src/encode_context.c
      context/src/cmplr_context.c
      ckks/src/plain.c
      ckks/src/encoder.c
      ckks/src/param.c
      poly/src/rns_poly_impl.c
      poly/src/rns_poly.c
      util/src/crt.c
      util/src/std_param.c
      util/src/type.c
      util/src/ntt.c
      util/src/number_theory.c
      util/src/random_sample.c
      util/src/prng.c
      hal/src/creg.c)

set(RT_ANT_INCLUDE_DIRS "")
list(APPEND RT_ANT_INCLUDE_DIRS "${PROJECT_SOURCE_DIR}/include")
list(APPEND RT_ANT_INCLUDE_DIRS "${PROJECT_SOURCE_DIR}/rtlib/ant/include")
list(APPEND RT_ANT_INCLUDE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/util/include")
list(APPEND RT_ANT_INCLUDE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/hal/include")
list(APPEND RT_ANT_INCLUDE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/poly/include")
list(APPEND RT_ANT_INCLUDE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/ckks/include")
include_directories(${RT_ANT_INCLUDE_DIRS})
set(RT_ANT_INCLUDE_DIRS "${RT_ANT_INCLUDE_DIRS}" CACHE INTERNAL "")

# for external dependent libraries
include(uthash)
include(blake2)

add_library(fhert_ant_obj OBJECT ${RT_ANT_SRC_FILES} ${BLAKE2_SRC_FILES})
set_property(TARGET fhert_ant_obj PROPERTY POSITION_INDEPENDENT_CODE 1)

if(BUILD_STATIC)
  add_library(FHErt_ant STATIC $<TARGET_OBJECTS:fhert_ant_obj>)
  set_property(TARGET FHErt_ant PROPERTY RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${RTLIB_INSTALL_PATH})
  target_link_libraries(FHErt_ant ${MATH_LIBS})
  add_dependencies(FHErt_ant rtlib_depend)
  install(TARGETS FHErt_ant EXPORT RTLIBTargets LIBRARY DESTINATION ${RTLIB_INSTALL_PATH})

  add_library(FHErt_ant_encode STATIC ${RT_ANT_ENCODE_FILES} ${BLAKE2_SRC_FILES})
  set_target_properties(FHErt_ant_encode PROPERTIES
  POSITION_INDEPENDENT_CODE ON
  RUNTIME_OUTPUT_DIRECTORY  ${CMAKE_BINARY_DIR}/${RTLIB_INSTALL_PATH}
  )
  target_link_libraries(FHErt_ant_encode PUBLIC ${MATH_LIBS})
  add_dependencies(FHErt_ant_encode rtlib_depend)
  install(TARGETS FHErt_ant_encode EXPORT RTLIBTargets LIBRARY DESTINATION ${RTLIB_INSTALL_PATH})
endif()

if(BUILD_SHARED)
  # Build shared library for Python extension support
  add_library(FHErt_ant_shared SHARED $<TARGET_OBJECTS:fhert_ant_obj>)
  target_link_libraries(FHErt_ant_shared ${MATH_LIBS} FHErt_common_shared)
  add_dependencies(FHErt_ant_shared rtlib_depend)
  # Set all target properties at once
  set_target_properties(FHErt_ant_shared PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${RTLIB_INSTALL_PATH}
      LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${RTLIB_INSTALL_PATH}
      OUTPUT_NAME "FHErt_ant"
      INSTALL_RPATH "$ORIGIN"
      BUILD_RPATH "${CMAKE_BINARY_DIR}/common"
  )
  install(TARGETS FHErt_ant_shared EXPORT RTLIBTargets LIBRARY DESTINATION ${RTLIB_INSTALL_PATH})
endif()

install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/ DESTINATION rtlib/include/ant)

add_custom_target(fhert_ant_all)

if(BUILD_STATIC)
  set(FHERT_ANT_LIB ${FHERT_ANT_LIB} PUBLIC FHErt_ant FHErt_common)
  add_dependencies(fhert_ant_all FHErt_ant)
endif()

if(BUILD_UNITTEST AND NOT RTLIB_SEED_MODE STREQUAL "fixed")
  file(GLOB FHERT_ANT_UNITTEST_SRC_FILES CONFIGURE_DEPENDS
       "${RTLIB_TESTS_DIR}/unit/ant/*.cxx")
  if(FHERT_ANT_UNITTEST_SRC_FILES)
    add_executable(ut_fhert_ant ${FHERT_ANT_UNITTEST_SRC_FILES})
    set_property(TARGET ut_fhert_ant PROPERTY RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/unittest)
    target_link_libraries(ut_fhert_ant ${FHERT_ANT_LIB} ${UT_LIBS})
    target_include_directories(ut_fhert_ant PRIVATE
        $ENV{UNITTEST_INCLUDE_DIR} "${RTLIB_TESTS_DIR}/unit/ant")
    add_test(NAME ut_fhert_ant COMMAND ${CMAKE_BINARY_DIR}/unittest/ut_fhert_ant)
    set_tests_properties(ut_fhert_ant PROPERTIES LABELS "unit;rtlib")
    if(RTLIB_INSTALL_APP)
      install(TARGETS ut_fhert_ant RUNTIME DESTINATION unittest)
    endif()
  endif()
endif()

if(RTLIB_BUILD_TEST)
  add_executable(test_ant_encode ${RTLIB_TESTS_DIR}/integration/ant/test_ant_encode.c)
  target_include_directories(test_ant_encode PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/ant/include)
  target_link_libraries(test_ant_encode FHErt_ant_encode FHErt_common)
  set_property(TARGET test_ant_encode PROPERTY RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/test)
  add_test(NAME test_ant_encode COMMAND ${CMAKE_BINARY_DIR}/test/test_ant_encode)
  set_tests_properties(test_ant_encode PROPERTIES LABELS "integration;rtlib")
endif()

if(BUILD_BENCH AND IS_DIRECTORY "${PROJECT_SOURCE_DIR}/../../benchmark/rtlib/ant")
  add_subdirectory("${PROJECT_SOURCE_DIR}/../../benchmark/rtlib/ant"
                   "${CMAKE_CURRENT_BINARY_DIR}/benchmark_rtlib")
endif()

if(RTLIB_INSTALL_APP)
  install(TARGETS ${FHERT_ANT_UTAPP} RUNTIME DESTINATION unittest)
endif()
