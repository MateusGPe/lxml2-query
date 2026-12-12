cmake_minimum_required(VERSION 3.20)

include(GoogleTest)

if(NOT TARGET jsoncons)
  find_package(jsoncons QUIET)
  if(NOT TARGET jsoncons)
    CPMAddPackage(
      NAME jsoncons
      GITHUB_REPOSITORY danielaparker/jsoncons
      GIT_TAG v1.3.0
      GIT_SHALLOW TRUE
      SYSTEM ON
      OPTIONS
        "JSONCONS_BUILD_TESTS OFF"
    )
  endif()
endif()

set(CONFORMANCE_SOURCES)
set(DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/data")
set(QT3_JSON "${DATA_DIR}/qt3_conformance.json")
set(QT3_DOCS_DIR "${DATA_DIR}/qt3_docs")
set(CSS_JSON "${DATA_DIR}/css_conformance.json")
set(HTML5_JSON "${DATA_DIR}/html5_conformance.json")

if(LXML2_QUERY_XPATH3 AND EXISTS "${QT3_JSON}")
  list(APPEND CONFORMANCE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/Qt3ConformanceTest.cpp")
endif()

if(EXISTS "${CSS_JSON}")
  list(APPEND CONFORMANCE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/CssConformanceTest.cpp")
endif()

if(EXISTS "${HTML5_JSON}")
  list(APPEND CONFORMANCE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/Html5ConformanceTest.cpp")
endif()

if(NOT CONFORMANCE_SOURCES)
  return()
endif()

add_executable(lxml2-query-conformance ${CONFORMANCE_SOURCES})

if(TARGET GTest::gtest_main)
  _lxq_mark_target_system(GTest::gtest_main)
  _lxq_mark_target_system(GTest::gtest)
  target_link_libraries(lxml2-query-conformance PRIVATE GTest::gtest_main lxml2-query jsoncons)
else()
  _lxq_mark_target_system(gtest_main)
  _lxq_mark_target_system(gtest)
  target_link_libraries(lxml2-query-conformance PRIVATE gtest_main lxml2-query jsoncons)
endif()
_lxq_mark_target_system(jsoncons)
_lxq_apply_test_warnings(lxml2-query-conformance)
if(LXML2_QUERY_STRICT AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # jsoncons::basic_bigint triggers a GCC -O2 -Wnull-dereference false positive on template instantiation.
  target_compile_options(lxml2-query-conformance PRIVATE -Wno-null-dereference)
endif()

target_compile_features(lxml2-query-conformance PRIVATE cxx_std_17)

target_compile_definitions(lxml2-query-conformance PRIVATE
  LXQ_QT3_CONFORMANCE_JSON="${QT3_JSON}"
  LXQ_QT3_DOCS_DIR="${QT3_DOCS_DIR}"
  LXQ_QT3_MANIFEST_PATH="${CMAKE_CURRENT_SOURCE_DIR}/qt3_manifest.json"
  LXQ_CSS_CONFORMANCE_JSON="${CSS_JSON}"
  LXQ_CSS_MANIFEST_PATH="${CMAKE_CURRENT_SOURCE_DIR}/css_manifest.json"
  LXQ_HTML5_CONFORMANCE_JSON="${HTML5_JSON}"
)

if(LXML2_QUERY_SANITIZE)
  if(MSVC)
    target_compile_options(lxml2-query-conformance PUBLIC /fsanitize=address)
  else()
    target_compile_options(lxml2-query-conformance PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(lxml2-query-conformance PUBLIC -fsanitize=address,undefined)
  endif()
endif()

gtest_discover_tests(lxml2-query-conformance DISCOVERY_MODE PRE_TEST)
