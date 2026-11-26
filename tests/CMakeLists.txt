cmake_minimum_required(VERSION 3.10)

include(GoogleTest)

set(GTEST_DOWNLOAD_DIR "${CMAKE_CURRENT_BINARY_DIR}/googletest-download")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/gtest.cmake.in" "${GTEST_DOWNLOAD_DIR}/CMakeLists.txt")
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/content.html" "${CMAKE_CURRENT_BINARY_DIR}/content.html" COPYONLY)

execute_process(
  COMMAND ${CMAKE_COMMAND} -G "${CMAKE_GENERATOR}" .
  RESULT_VARIABLE result
  WORKING_DIRECTORY "${GTEST_DOWNLOAD_DIR}")

if(result)
  message(FATAL_ERROR "CMake step for googletest failed: ${result}")
endif()

execute_process(
  COMMAND ${CMAKE_COMMAND} --build .
  RESULT_VARIABLE result
  WORKING_DIRECTORY "${GTEST_DOWNLOAD_DIR}")

if(result)
  message(FATAL_ERROR "Build step for googletest failed: ${result}")
endif()

# Prevent overriding the parent project's compiler/linker settings on Windows
set(gtest_force_shared_crt
    ON
    CACHE BOOL "" FORCE)

set(INSTALL_GTEST
    OFF
    CACHE BOOL "" FORCE)

add_subdirectory(${CMAKE_CURRENT_BINARY_DIR}/googletest-src
                 ${CMAKE_CURRENT_BINARY_DIR}/googletest-build EXCLUDE_FROM_ALL)

if(LXML2_QUERY_TESTS)
  file(GLOB TEST_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/*Test.cpp)
  if(NOT LXML2_QUERY_XPATH3)
    list(FILTER TEST_SOURCES EXCLUDE REGEX ".*/XPath.*Test\\.cpp$")
  endif()

  add_executable(lxml2-query-test ${TEST_SOURCES})
  target_link_libraries(lxml2-query-test gtest_main lxml2-query)

  if(LXML2_QUERY_SANITIZE)
    if(MSVC)
      target_compile_options(lxml2-query-test PUBLIC /fsanitize=address)
    else()
      target_compile_options(lxml2-query-test PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(lxml2-query-test PUBLIC -fsanitize=address,undefined)
    endif()
  endif()

  if(LXML2_QUERY_COVERAGE AND NOT MSVC)
    target_compile_options(lxml2-query-test PRIVATE --coverage -O0 -g)
    target_link_options(lxml2-query-test PRIVATE --coverage)
  endif()

  gtest_discover_tests(lxml2-query-test)

  if(LXML2_QUERY_XPATH3)
    add_subdirectory(e2e)
  endif()
endif()

if(LXML2_QUERY_FUZZING)
  add_executable(fuzz-parser FuzzParser.cpp)
  target_link_libraries(fuzz-parser lxml2-query)
  if(LXML2_QUERY_SANITIZE)
    if(MSVC)
      target_compile_options(fuzz-parser PUBLIC /fsanitize=address)
    else()
      target_compile_options(fuzz-parser PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(fuzz-parser PUBLIC -fsanitize=address,undefined)
    endif()
  endif()
endif()
