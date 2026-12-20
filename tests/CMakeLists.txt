cmake_minimum_required(VERSION 3.20)

include(GoogleTest)

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/content.html" "${CMAKE_CURRENT_BINARY_DIR}/content.html" COPYONLY)

if(NOT TARGET GTest::gtest_main AND NOT TARGET gtest_main)
  find_package(GTest QUIET)
  if(NOT TARGET GTest::gtest_main)
    CPMAddPackage(
      NAME googletest
      GITHUB_REPOSITORY google/googletest
      GIT_TAG v1.15.2
      GIT_SHALLOW TRUE
      SYSTEM ON
      OPTIONS
        "INSTALL_GTEST OFF"
        "gtest_force_shared_crt ON"
    )
  endif()
endif()

if(LXML2_QUERY_TESTS)
  if(LXML2_QUERY_BACKEND STREQUAL "BROWSER")
    file(GLOB BROWSER_TEST_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/Browser*Test.cpp)
    add_executable(lxml2-query-browser-test ${BROWSER_TEST_SOURCES})
    if(TARGET GTest::gtest_main)
      _lxq_mark_target_system(GTest::gtest_main)
      _lxq_mark_target_system(GTest::gtest)
      target_link_libraries(lxml2-query-browser-test PRIVATE GTest::gtest_main lxml2-query)
    else()
      _lxq_mark_target_system(gtest_main)
      _lxq_mark_target_system(gtest)
      target_link_libraries(lxml2-query-browser-test PRIVATE gtest_main lxml2-query)
    endif()
    _lxq_apply_test_warnings(lxml2-query-browser-test)

    if(LXML2_QUERY_SANITIZE)
      if(MSVC)
        target_compile_options(lxml2-query-browser-test PUBLIC /fsanitize=address)
      else()
        target_compile_options(lxml2-query-browser-test PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(lxml2-query-browser-test PUBLIC -fsanitize=address,undefined)
      endif()
    endif()

    if(LXML2_QUERY_COVERAGE AND NOT MSVC)
      target_compile_options(lxml2-query-browser-test PRIVATE --coverage -O0 -g)
      target_link_options(lxml2-query-browser-test PRIVATE --coverage)
    endif()

    gtest_discover_tests(lxml2-query-browser-test DISCOVERY_MODE PRE_TEST)
  else()
  file(GLOB TEST_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/*Test.cpp)
  list(FILTER TEST_SOURCES EXCLUDE REGEX ".*/Browser.*Test\\.cpp$")
  if(NOT LXML2_QUERY_XPATH3)
    list(FILTER TEST_SOURCES EXCLUDE REGEX ".*/XPath.*Test\\.cpp$")
  endif()

  add_executable(lxml2-query-test ${TEST_SOURCES})
  if(TARGET GTest::gtest_main)
    _lxq_mark_target_system(GTest::gtest_main)
    _lxq_mark_target_system(GTest::gtest)
    target_link_libraries(lxml2-query-test PRIVATE GTest::gtest_main lxml2-query)
  else()
    _lxq_mark_target_system(gtest_main)
    _lxq_mark_target_system(gtest)
    target_link_libraries(lxml2-query-test PRIVATE gtest_main lxml2-query)
  endif()
  _lxq_apply_test_warnings(lxml2-query-test)

  if(WIN32 AND CMAKE_VERSION VERSION_GREATER_EQUAL "3.21")
    add_custom_command(TARGET lxml2-query-test POST_BUILD
      COMMAND $<$<BOOL:$<TARGET_RUNTIME_DLLS:lxml2-query-test>>:${CMAKE_COMMAND}>
              $<$<BOOL:$<TARGET_RUNTIME_DLLS:lxml2-query-test>>:-E>
              $<$<BOOL:$<TARGET_RUNTIME_DLLS:lxml2-query-test>>:copy_if_different>
              $<TARGET_RUNTIME_DLLS:lxml2-query-test>
              $<$<BOOL:$<TARGET_RUNTIME_DLLS:lxml2-query-test>>:$<TARGET_FILE_DIR:lxml2-query-test>>
      COMMAND_EXPAND_LISTS)
  endif()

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

  gtest_discover_tests(lxml2-query-test DISCOVERY_MODE PRE_TEST)

  if(LXML2_QUERY_XPATH3)
    add_subdirectory(e2e)
  endif()
  endif()
endif()

if(LXML2_QUERY_CONFORMANCE_TESTS)
  add_subdirectory(conformance)
endif()

if(LXML2_QUERY_FUZZING)
  add_executable(fuzz-parser FuzzParser.cpp)
  target_link_libraries(fuzz-parser lxml2-query)
  _lxq_apply_test_warnings(fuzz-parser)
  if(LXML2_QUERY_SANITIZE)
    if(MSVC)
      target_compile_options(fuzz-parser PUBLIC /fsanitize=address)
    else()
      target_compile_options(fuzz-parser PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(fuzz-parser PUBLIC -fsanitize=address,undefined)
    endif()
  endif()

  option(LXML2_QUERY_LIBFUZZER "Build Clang libFuzzer structure-aware fuzz targets" OFF)
  if(LXML2_QUERY_LIBFUZZER AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(_LXQ_FUZZ_TARGETS fuzz-css fuzz-dom-stateful)
    set(_LXQ_FUZZ_SRC_fuzz-css fuzz/FuzzCss.cpp)
    set(_LXQ_FUZZ_SRC_fuzz-dom-stateful fuzz/FuzzDomStateful.cpp)
    if(LXML2_QUERY_XPATH3)
      list(APPEND _LXQ_FUZZ_TARGETS fuzz-xpath)
      set(_LXQ_FUZZ_SRC_fuzz-xpath fuzz/FuzzXPath.cpp)
    endif()

    foreach(_ftgt IN LISTS _LXQ_FUZZ_TARGETS)
      add_executable(${_ftgt} "${_LXQ_FUZZ_SRC_${_ftgt}}")
      target_link_libraries(${_ftgt} PRIVATE lxml2-query)
      target_compile_definitions(${_ftgt} PRIVATE LIBFUZZER_ACTIVE)
      target_compile_options(${_ftgt} PRIVATE -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer -O1 -g)
      target_link_options(${_ftgt} PRIVATE -fsanitize=fuzzer,address,undefined)
    endforeach()
  endif()
endif()
