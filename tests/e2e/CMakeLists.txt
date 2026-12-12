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

if(COMMAND _lxq_apply_test_warnings)
  _lxq_apply_test_warnings(lxml2-query-e2e)
elseif(MSVC)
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

if(WIN32 AND CMAKE_VERSION VERSION_GREATER_EQUAL "3.21")
  add_custom_command(TARGET lxml2-query-e2e POST_BUILD
    COMMAND $<$<BOOL:$<TARGET_RUNTIME_DLLS:lxml2-query-e2e>>:${CMAKE_COMMAND}>
            $<$<BOOL:$<TARGET_RUNTIME_DLLS:lxml2-query-e2e>>:-E>
            $<$<BOOL:$<TARGET_RUNTIME_DLLS:lxml2-query-e2e>>:copy_if_different>
            $<TARGET_RUNTIME_DLLS:lxml2-query-e2e>
            $<$<BOOL:$<TARGET_RUNTIME_DLLS:lxml2-query-e2e>>:$<TARGET_FILE_DIR:lxml2-query-e2e>>
    COMMAND_EXPAND_LISTS)
endif()

gtest_discover_tests(lxml2-query-e2e DISCOVERY_MODE PRE_TEST)
