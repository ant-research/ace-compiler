#=============================================================================
#
# Copyright (c) Ant Group Co., Ltd
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# Application / test helper functions for the unified ace-cmplr tree.
#
# Tests no longer live under each component: unit tests are in
# tests/<layer>/unit/<component>, component tests in
# tests/<layer>/integration/<component> and e2e tests in tests/<layer>/e2e.
# The build_app_* helpers keep their historic signatures so component
# CMakeLists.txt files keep working, and resolve the new test location from
# the current source directory.
#
#=============================================================================

# Resolve the layer/component coordinates of the current source directory.
function(ace_dir_coords out_layer out_comp)
  file(RELATIVE_PATH rel "${PROJECT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}")
  if(rel MATCHES "^src/([^/]+)/([^/]+)")
    set(${out_layer} ${CMAKE_MATCH_1} PARENT_SCOPE)
    set(${out_comp} ${CMAKE_MATCH_2} PARENT_SCOPE)
  elseif(rel MATCHES "^tests/([^/]+)/(unit|integration|e2e)")
    set(${out_layer} ${CMAKE_MATCH_1} PARENT_SCOPE)
    set(${out_comp} "" PARENT_SCOPE)
  else()
    set(${out_layer} "" PARENT_SCOPE)
    set(${out_comp} "" PARENT_SCOPE)
  endif()
endfunction()

# Add one gtest executable built from every *.cxx directly under ROOT.
function(ace_add_unittest)
  cmake_parse_arguments(AU "" "NAME;ROOT;CONDITION" "LIBS;INCLUDE;LABELS" ${ARGN})

  if(NOT AU_NAME OR NOT AU_ROOT)
    message(FATAL_ERROR "ace_add_unittest: NAME and ROOT are required")
  endif()
  if(NOT IS_DIRECTORY "${AU_ROOT}")
    return()
  endif()

  file(GLOB SRC_FILES CONFIGURE_DEPENDS "${AU_ROOT}/*.cxx")
  if(NOT SRC_FILES)
    return()
  endif()

  # Use the shared gtest main unless the directory already provides one.
  set(ACE_HAS_MAIN FALSE)
  foreach(_src ${SRC_FILES})
    file(READ "${_src}" _src_text)
    string(REGEX MATCH "\nint[ \t]+main[ \t]*\\(" _main_match "${_src_text}")
    if(NOT "${_main_match}" STREQUAL "")
      set(ACE_HAS_MAIN TRUE)
      break()
    endif()
  endforeach()
  if(NOT ACE_HAS_MAIN)
    list(APPEND SRC_FILES "${PROJECT_SOURCE_DIR}/tests/ace_gtest_main.cxx")
  endif()

  add_executable(${AU_NAME} ${SRC_FILES})
  set_property(TARGET ${AU_NAME} PROPERTY RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/unittest)
  set_target_properties(${AU_NAME} PROPERTIES COMPILE_FLAGS "-DNDEBUG")
  target_link_libraries(${AU_NAME} ${AU_LIBS})
  target_link_options(${AU_NAME} PRIVATE -Wl,--export-dynamic)
  target_include_directories(${AU_NAME} PRIVATE
      $ENV{UNITTEST_INCLUDE_DIR} "${AU_ROOT}" ${AU_INCLUDE})

  add_test(NAME ${AU_NAME} COMMAND ${CMAKE_BINARY_DIR}/unittest/${AU_NAME})
  if(AU_LABELS)
    set_tests_properties(${AU_NAME} PROPERTIES LABELS "${AU_LABELS}")
  endif()

  if(${AU_CONDITION})
    install(TARGETS ${AU_NAME} RUNTIME DESTINATION unittest)
  endif()
endfunction()

# Add one executable per *.cxx directly under ROOT.
function(ace_add_component_test)
  cmake_parse_arguments(T "" "ROOT;CONDITION" "LIBS;INCLUDE;LABELS" ${ARGN})

  if(NOT T_ROOT)
    message(FATAL_ERROR "ace_add_component_test: ROOT is required")
  endif()
  if(NOT IS_DIRECTORY "${T_ROOT}")
    return()
  endif()

  file(GLOB SRC_FILES CONFIGURE_DEPENDS "${T_ROOT}/*.cxx")
  set(app "")
  foreach(it ${SRC_FILES})
    get_filename_component(exe ${it} NAME_WE)
    add_executable(${exe} ${it})
    set_property(TARGET ${exe} PROPERTY RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/test)
    target_link_libraries(${exe} ${T_LIBS})
    target_include_directories(${exe} PRIVATE "${T_ROOT}" ${T_INCLUDE})

    add_test(NAME ${exe} COMMAND ${CMAKE_BINARY_DIR}/test/${exe})
    if(T_LABELS)
      set_tests_properties(${exe} PROPERTIES LABELS "${T_LABELS}")
    endif()

    set(app ${app} ${exe})
  endforeach()

  if(${T_CONDITION})
    install(TARGETS ${app} RUNTIME DESTINATION test)
  endif()
endfunction()

# Component-level tests: tests/<layer>/integration/<component>/*.cxx.
# Also used by tests/<layer>/e2e/CMakeLists.txt to build its own *.cxx.
function(build_app_test condition lib)
  assert("${lib}" "lib can't be empty")

  ace_dir_coords(layer comp)
  file(RELATIVE_PATH rel "${PROJECT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}")

  if(rel MATCHES "^tests/([^/]+)/e2e")
    ace_add_component_test(
        ROOT "${CMAKE_CURRENT_SOURCE_DIR}"
        LIBS "${lib}"
        LABELS "e2e;${layer}"
        CONDITION ${condition})
  elseif(rel MATCHES "^src/([^/]+)/([^/]+)")
    ace_add_component_test(
        ROOT "${PROJECT_SOURCE_DIR}/tests/${layer}/integration/${comp}"
        LIBS "${lib}"
        LABELS "integration;${layer}"
        CONDITION ${condition})
  else()
    message(WARNING "build_app_test: unsupported location ${CMAKE_CURRENT_SOURCE_DIR}")
  endif()
endfunction()

# Unit tests: tests/<layer>/unit/<component>/*.cxx.
function(build_app_unittest condition lib name)
  assert("${lib}" "lib can't be empty")

  ace_dir_coords(layer comp)
  if(layer STREQUAL "" OR comp STREQUAL "")
    message(WARNING "build_app_unittest: unsupported location ${CMAKE_CURRENT_SOURCE_DIR}")
    return()
  endif()

  ace_add_unittest(
      NAME ${name}
      ROOT "${PROJECT_SOURCE_DIR}/tests/${layer}/unit/${comp}"
      LIBS "${lib}"
      LABELS "unit;${layer}"
      CONDITION ${condition})
endfunction()


# Benchmark APP correlation function
function(build_app_bench condition lib)
  assert("${lib}" "lib can't be empty")

  file(GLOB SRC_FILES CONFIGURE_DEPENDS src/*.cxx)
  set(app "")
  foreach(it ${SRC_FILES})
    get_filename_component(exe ${it} NAME_WE)
    add_executable(${exe} ${it})
    set_property(TARGET ${exe} PROPERTY RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bench)
    set_target_properties(${exe} PROPERTIES COMPILE_FLAGS
        "${REGEX_FLAG} -DHAVE_STEADY_CLOCK -DNDEBUG ${WARNING_FLAG}")
    target_link_libraries(${exe} ${lib})
    target_include_directories(${exe} PRIVATE $ENV{BENCHMARK_INCLUDE_DIR})

    set(app ${app} ${exe})
  endforeach()

  if(${condition})
    install(TARGETS ${app} RUNTIME DESTINATION bench)
  endif()
endfunction()

# API Document correlation function
# https://vicrucann.github.io/tutorials/quick-cmake-doxygen/
function(build_app_doc condition project doc_dir)
  assert("${project}" "project name can't be empty")

  if("${doc_dir}" STREQUAL "")
    set(doc_dir "${CMAKE_CURRENT_SOURCE_DIR}/doc")
  endif()

  find_package(Doxygen)
   if(DOXYGEN_FOUND)
      set(DOXYGEN_IN ${doc_dir}/Doxyfile.in)
      set(DOXYGEN_OUT ${CMAKE_CURRENT_BINARY_DIR}/doc/Doxyfile)

      configure_file(${DOXYGEN_IN} ${DOXYGEN_OUT} @ONLY)
      message("Doxygen build started")

      get_filename_component(last_dir ${project} NAME)
      set(target_name "doc_doxygen_${last_dir}")

      add_custom_target(${target_name} ALL
                  COMMAND ${DOXYGEN_EXECUTABLE} ${DOXYGEN_OUT}
                  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
                  COMMENT "Generating API documentation with Doxygen"
                  VERBATIM )

  else(DOXYGEN_FOUND)
    message(FATAL_ERROR "** ERROR ** Doxygen need to be installed to generate the doxygen documentation")
  endif(DOXYGEN_FOUND)

  if(${condition})
    install(DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/doc/html/  DESTINATION   share/${PACKAGE_NAME}/html/${project})
  endif()
endfunction()