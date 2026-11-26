cmake_minimum_required(VERSION 3.20)

if(NOT TARGET lxml2-query)
  project("lxml2-query-e2e" LANGUAGES C CXX)
  include(CTest)

  # Ensure the root project only builds the library target in standalone E2E mode
  # (prevents compiling unit tests or recursing once tests/CMakeLists.txt adds e2e).
  set(LXML2_QUERY_TESTS OFF)
  set(LXML2_QUERY_FUZZING OFF)
  option(LXML2_QUERY_XPATH3 "Build XPath 3.1 module" ON)

  add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../.." "${CMAKE_CURRENT_BINARY_DIR}/lxml2_query_build")
endif()

if(NOT LXML2_QUERY_XPATH3)
  return()
endif()

include(GoogleTest)

if(NOT TARGET GTest::gtest_main AND NOT TARGET gtest_main)
  set(_lxq_cached_gtest "${CMAKE_CURRENT_SOURCE_DIR}/../../build/tests/googletest-src")
  if(EXISTS "${_lxq_cached_gtest}/CMakeLists.txt")
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    add_subdirectory("${_lxq_cached_gtest}" "${CMAKE_CURRENT_BINARY_DIR}/googletest-build" EXCLUDE_FROM_ALL)
  else()
    find_package(GTest QUIET)
    if(NOT TARGET GTest::gtest_main)
      set(GTEST_DOWNLOAD_DIR "${CMAKE_CURRENT_BINARY_DIR}/googletest-download")
      configure_file("${CMAKE_CURRENT_SOURCE_DIR}/../cmake/gtest.cmake.in"
                     "${GTEST_DOWNLOAD_DIR}/CMakeLists.txt")
      execute_process(
        COMMAND ${CMAKE_COMMAND} -G "${CMAKE_GENERATOR}" .
        RESULT_VARIABLE _gtest_cfg_res
        WORKING_DIRECTORY "${GTEST_DOWNLOAD_DIR}")
      if(_gtest_cfg_res)
        message(FATAL_ERROR "CMake step for googletest failed: ${_gtest_cfg_res}")
      endif()
      execute_process(
        COMMAND ${CMAKE_COMMAND} --build .
        RESULT_VARIABLE _gtest_bld_res
        WORKING_DIRECTORY "${GTEST_DOWNLOAD_DIR}")
      if(_gtest_bld_res)
        message(FATAL_ERROR "Build step for googletest failed: ${_gtest_bld_res}")
      endif()
      set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
      set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
      add_subdirectory("${CMAKE_CURRENT_BINARY_DIR}/googletest-src"
                       "${CMAKE_CURRENT_BINARY_DIR}/googletest-build" EXCLUDE_FROM_ALL)
    endif()
  endif()
endif()

set(E2E_TEST_SOURCES
  "${CMAKE_CURRENT_SOURCE_DIR}/XPathE2ETier1Test.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/XPathE2ETier2Test.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/XPathE2ETier3Test.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/XPathE2ETier4Test.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/XPathE2ETier5Test.cpp"
)

add_executable(lxml2-query-e2e ${E2E_TEST_SOURCES})

if(TARGET GTest::gtest_main)
  target_link_libraries(lxml2-query-e2e PRIVATE lxml2-query GTest::gtest_main)
else()
  target_link_libraries(lxml2-query-e2e PRIVATE lxml2-query gtest_main)
endif()

target_compile_features(lxml2-query-e2e PRIVATE cxx_std_17)

if(MSVC)
  target_compile_options(lxml2-query-e2e PRIVATE /W4)
else()
  target_compile_options(lxml2-query-e2e PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(LXML2_QUERY_SANITIZE)
  if(MSVC)
    target_compile_options(lxml2-query-e2e PUBLIC /fsanitize=address)
  else()
    target_compile_options(lxml2-query-e2e PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(lxml2-query-e2e PUBLIC -fsanitize=address,undefined)
  endif()
endif()

gtest_discover_tests(lxml2-query-e2e)
