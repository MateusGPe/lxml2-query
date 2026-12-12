cmake_minimum_required(VERSION 3.20)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
  message(
    FATAL_ERROR
      "Do not build in-source. Please remove CMakeCache.txt and the CMakeFiles/ directory. Then build out-of-source."
  )
endif()

project(
  "lxml2-query"
  VERSION 0.3.0
  LANGUAGES C CXX)

set(PROJECT_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/include")
set(PROJECT_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/source")

include(CTest)
include(CMakeDependentOption)
include(GNUInstallDirs)
include(InstallRequiredSystemLibraries)
include(CMakePackageConfigHelpers)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/cmake")

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(LTO)
include(Warnings)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

find_lto(CXX)

option(LXML2_QUERY_XPATH3 "Build XPath 3.1 module" ON)
option(LXML2_QUERY_PUBLIC_XPATH_DEPS "Link XPath third-party dependencies publicly" OFF)
option(LXML2_QUERY_CSS_RE2 "Use RE2 instead of std::regex in CSS selectors" OFF)
option(LXML2_QUERY_HTML5 "Use lexbor HTML5 parser backend in Document::parse/parseMemory" OFF)
option(LXML2_QUERY_BROWSER_EMBIND "Build Embind JS bindings when using BROWSER backend" OFF)
set(LXML2_QUERY_BACKEND "LIBXML2" CACHE STRING "DOM parser backend: LIBXML2, LEXBOR, or BROWSER")
set_property(CACHE LXML2_QUERY_BACKEND PROPERTY STRINGS LIBXML2 LEXBOR BROWSER)
string(TOUPPER "${LXML2_QUERY_BACKEND}" LXML2_QUERY_BACKEND)
if(NOT LXML2_QUERY_BACKEND STREQUAL "LIBXML2" AND NOT LXML2_QUERY_BACKEND STREQUAL "LEXBOR" AND NOT LXML2_QUERY_BACKEND STREQUAL "BROWSER")
  message(FATAL_ERROR "Invalid LXML2_QUERY_BACKEND='${LXML2_QUERY_BACKEND}'. Expected LIBXML2, LEXBOR, or BROWSER.")
endif()

set(LXQ_SOURCES
  ${PROJECT_SOURCE_DIR}/Document.cpp
  ${PROJECT_SOURCE_DIR}/Node.cpp
  ${PROJECT_SOURCE_DIR}/QueryResult.cpp
  ${PROJECT_SOURCE_DIR}/css/AttributeSelector.cpp
  ${PROJECT_SOURCE_DIR}/css/BinarySelector.cpp
  ${PROJECT_SOURCE_DIR}/css/Lexer.cpp
  ${PROJECT_SOURCE_DIR}/css/Parser.cpp
  ${PROJECT_SOURCE_DIR}/css/RegexEngine.cpp
  ${PROJECT_SOURCE_DIR}/css/Selector.cpp
  ${PROJECT_SOURCE_DIR}/css/TagSelector.cpp
  ${PROJECT_SOURCE_DIR}/css/TextSelector.cpp
  ${PROJECT_SOURCE_DIR}/css/UnarySelector.cpp)

if(LXML2_QUERY_XPATH3)
  list(APPEND LXQ_SOURCES
    ${PROJECT_SOURCE_DIR}/xpath/XPathNumeric.cpp
    ${PROJECT_SOURCE_DIR}/xpath/XPathTemporal.cpp
    ${PROJECT_SOURCE_DIR}/xpath/XPathAtomicValue.cpp
    ${PROJECT_SOURCE_DIR}/xpath/XPathSequenceType.cpp
    ${PROJECT_SOURCE_DIR}/xpath/XPathNodeHandle.cpp
    ${PROJECT_SOURCE_DIR}/xpath/XPathXdm.cpp
    ${PROJECT_SOURCE_DIR}/xpath/XPathNodeAdapter.cpp
    ${PROJECT_SOURCE_DIR}/xpath/XPathLexer.cpp
    ${PROJECT_SOURCE_DIR}/xpath/XPathParser.cpp
    ${PROJECT_SOURCE_DIR}/xpath/XPathCollation.cpp
    ${PROJECT_SOURCE_DIR}/xpath/XPathContext.cpp
    ${PROJECT_SOURCE_DIR}/xpath/XPathEval.cpp
    ${PROJECT_SOURCE_DIR}/xpath/XPathFunctions.cpp
    ${PROJECT_SOURCE_DIR}/xpath/XPathFunctionsString.cpp
    ${PROJECT_SOURCE_DIR}/xpath/XPathFunctionsJson.cpp
    ${PROJECT_SOURCE_DIR}/xpath/XPathFunctionsCollections.cpp)
endif()

if(LXML2_QUERY_HTML5 AND LXML2_QUERY_BACKEND STREQUAL "LIBXML2")
  list(APPEND LXQ_SOURCES
    ${PROJECT_SOURCE_DIR}/Html5Parser.cpp)
endif()

if(LXML2_QUERY_BACKEND STREQUAL "BROWSER")
  list(APPEND LXQ_SOURCES
    ${PROJECT_SOURCE_DIR}/backend/DomBrowser.cpp)
endif()

add_library(${PROJECT_NAME} ${LXQ_SOURCES})

if(LXML2_QUERY_BACKEND STREQUAL "LEXBOR")
  target_compile_definitions(${PROJECT_NAME} PUBLIC LXQ_BACKEND_LEXBOR)
elseif(LXML2_QUERY_BACKEND STREQUAL "BROWSER")
  target_compile_definitions(${PROJECT_NAME} PUBLIC LXQ_BACKEND_BROWSER)
else()
  target_compile_definitions(${PROJECT_NAME} PUBLIC LXQ_BACKEND_LIBXML2)
endif()
if(LXML2_QUERY_XPATH3)
  target_compile_definitions(${PROJECT_NAME} PUBLIC LXQ_HAS_XPATH3)
endif()
if(LXML2_QUERY_CSS_RE2)
  target_compile_definitions(${PROJECT_NAME} PUBLIC LXQ_CSS_USE_RE2)
endif()
if(LXML2_QUERY_HTML5 AND LXML2_QUERY_BACKEND STREQUAL "LIBXML2")
  target_compile_definitions(${PROJECT_NAME} PUBLIC LXQ_HAS_HTML5)
endif()

target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_17)

target_compile_options(
  ${PROJECT_NAME}
  PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:
            $<$<CONFIG:Debug>:-O0;-g>
            $<$<CONFIG:Release>:-O3;-DNDEBUG>
            $<$<CONFIG:RelWithDebInfo>:-O2;-g;-DNDEBUG>
            $<$<CONFIG:MinSizeRel>:-Os;-DNDEBUG>>
          $<$<CXX_COMPILER_ID:MSVC>:
            /permissive-
            /utf-8
            /Zc:__cplusplus
            /EHsc>)

if(NOT BUILD_SHARED_LIBS)
  target_compile_definitions(${PROJECT_NAME} PUBLIC LXQ_STATIC_DEFINE)
endif()

function(_lxq_mark_target_system tgt)
  if(TARGET "${tgt}")
    get_target_property(_aliased "${tgt}" ALIASED_TARGET)
    if(_aliased)
      set(tgt "${_aliased}")
    endif()
    get_target_property(_inc "${tgt}" INTERFACE_INCLUDE_DIRECTORIES)
    if(_inc)
      set_target_properties("${tgt}" PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${_inc}")
    endif()
  endif()
endfunction()

option(LXML2_QUERY_STRICT "Enable maximum practical compiler warnings with -Werror" OFF)
if(LXML2_QUERY_STRICT)
  target_set_warnings(${PROJECT_NAME} ENABLE STRICT DISABLE Annoying AS_ERROR ALL)
else()
  target_set_warnings(${PROJECT_NAME} ENABLE ALL DISABLE Annoying)
endif()

function(_lxq_apply_test_warnings tgt)
  if(LXML2_QUERY_STRICT AND TARGET "${tgt}")
    target_set_warnings("${tgt}" ENABLE STRICT DISABLE Annoying AS_ERROR ALL)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
      # GoogleTest TEST()/TEST_F() macros expand to global/exit-time registrations,
      # test-only fixtures/mocks defined in .cpp files trigger -Wweak-vtables,
      # and SKIP_IF_LEXBOR() / GTEST_SKIP() early-returns trigger -Wunreachable-code.
      target_compile_options("${tgt}" PRIVATE -Wno-global-constructors -Wno-exit-time-destructors -Wno-weak-vtables -Wno-unreachable-code)
    endif()
  endif()
endfunction()

option(LXML2_QUERY_SANITIZE "Enable Address and Undefined Behavior Sanitizers" OFF)
if(LXML2_QUERY_SANITIZE)
  if(MSVC)
    target_compile_options(${PROJECT_NAME} PUBLIC /fsanitize=address)
  else()
    target_compile_options(${PROJECT_NAME} PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(${PROJECT_NAME} PUBLIC -fsanitize=address,undefined)
  endif()
endif()

option(LXML2_QUERY_COVERAGE "Enable gcov code coverage instrumentation" OFF)
if(LXML2_QUERY_COVERAGE AND NOT MSVC)
  target_compile_options(${PROJECT_NAME} PRIVATE --coverage -O0 -g)
  target_link_options(${PROJECT_NAME} PUBLIC --coverage)
endif()

option(LXML2_QUERY_CLANG_TIDY "Enable Clang-Tidy static analysis" OFF)
if(LXML2_QUERY_CLANG_TIDY)
  find_program(CLANG_TIDY_EXE NAMES clang-tidy)
  if(CLANG_TIDY_EXE)
    set_target_properties(${PROJECT_NAME} PROPERTIES CXX_CLANG_TIDY "${CLANG_TIDY_EXE}")
  else()
    message(WARNING "clang-tidy requested but executable not found.")
  endif()
endif()

target_include_directories(${PROJECT_NAME}
                           PUBLIC $<BUILD_INTERFACE:${PROJECT_INCLUDE_DIR}>)

if(LXML2_QUERY_BACKEND STREQUAL "BROWSER" AND LXML2_QUERY_BROWSER_EMBIND AND EMSCRIPTEN)
  add_library(lxml2-query-embind OBJECT ${PROJECT_SOURCE_DIR}/backend/DomBrowserEmbind.cpp)
  target_compile_features(lxml2-query-embind PRIVATE cxx_std_17)
  target_include_directories(lxml2-query-embind PRIVATE ${PROJECT_INCLUDE_DIR})
  target_compile_definitions(lxml2-query-embind PRIVATE LXQ_BACKEND_BROWSER)
  if(LXML2_QUERY_XPATH3)
    target_compile_definitions(lxml2-query-embind PRIVATE LXQ_HAS_XPATH3)
  endif()
  if(NOT BUILD_SHARED_LIBS)
    target_compile_definitions(lxml2-query-embind PRIVATE LXQ_STATIC_DEFINE)
  endif()
  target_sources(${PROJECT_NAME} INTERFACE $<TARGET_OBJECTS:lxml2-query-embind>)
endif()

set(LXQ_PUBLIC_HEADERS
    "${PROJECT_INCLUDE_DIR}/Platform.h"
    "${PROJECT_INCLUDE_DIR}/DomBackend.h"
    "${PROJECT_INCLUDE_DIR}/backend/DomLibXml2.h"
    "${PROJECT_INCLUDE_DIR}/backend/DomLexbor.h"
    "${PROJECT_INCLUDE_DIR}/backend/DomBrowser.h"
    "${PROJECT_INCLUDE_DIR}/Document.h"
    "${PROJECT_INCLUDE_DIR}/Exceptions.h"
    "${PROJECT_INCLUDE_DIR}/Helpers.h"
    "${PROJECT_INCLUDE_DIR}/lxml2-query.h"
    "${PROJECT_INCLUDE_DIR}/Node.h"
    "${PROJECT_INCLUDE_DIR}/QueryResult.h"
    "${PROJECT_INCLUDE_DIR}/css/AttributeSelector.h"
    "${PROJECT_INCLUDE_DIR}/css/BinarySelector.h"
    "${PROJECT_INCLUDE_DIR}/css/Lexer.h"
    "${PROJECT_INCLUDE_DIR}/css/Parser.h"
    "${PROJECT_INCLUDE_DIR}/css/Selector.h"
    "${PROJECT_INCLUDE_DIR}/css/TagSelector.h"
    "${PROJECT_INCLUDE_DIR}/css/TextSelector.h"
    "${PROJECT_INCLUDE_DIR}/css/UnarySelector.h")

if(LXML2_QUERY_XPATH3)
  list(APPEND LXQ_PUBLIC_HEADERS
    "${PROJECT_INCLUDE_DIR}/xpath/XPathTypes.h"
    "${PROJECT_INCLUDE_DIR}/xpath/XPathNodeAdapter.h"
    "${PROJECT_INCLUDE_DIR}/xpath/XPathLexer.h"
    "${PROJECT_INCLUDE_DIR}/xpath/XPathAst.h"
    "${PROJECT_INCLUDE_DIR}/xpath/XPathParser.h"
    "${PROJECT_INCLUDE_DIR}/xpath/XPathCollation.h"
    "${PROJECT_INCLUDE_DIR}/xpath/XPathContext.h"
    "${PROJECT_INCLUDE_DIR}/xpath/XPathFunctions.h")
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  if(NOT DEFINED CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
  endif()
  if(NOT DEFINED CMAKE_LIBRARY_OUTPUT_DIRECTORY)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
  endif()
  if(NOT DEFINED CMAKE_ARCHIVE_OUTPUT_DIRECTORY)
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
  endif()
endif()

set_target_properties(
  ${PROJECT_NAME} PROPERTIES
  PUBLIC_HEADER "${LXQ_PUBLIC_HEADERS}"
  DEBUG_POSTFIX "d"
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN 1)

if(NOT DEFINED CMAKE_POLICY_VERSION_MINIMUM)
  set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
endif()
include(CPM)

# Build third-party CPM dependencies statically (with PIC) and suppress their warnings
set(_LXQ_SAVED_BUILD_SHARED_LIBS "${BUILD_SHARED_LIBS}")
set(BUILD_SHARED_LIBS OFF)
set(_LXQ_SAVED_C_FLAGS "${CMAKE_C_FLAGS}")
set(_LXQ_SAVED_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
if(MSVC)
  string(APPEND CMAKE_C_FLAGS " /w")
  string(APPEND CMAKE_CXX_FLAGS " /w")
else()
  string(APPEND CMAKE_C_FLAGS " -w")
  string(APPEND CMAKE_CXX_FLAGS " -w")
endif()

if(LXML2_QUERY_BACKEND STREQUAL "LIBXML2")
  set(LXQ_FETCH_LIBXML2 "AUTO" CACHE STRING
    "Whether to fetch libxml2 from source: AUTO (fallback if not found), ON (always fetch), OFF (require system)")
  set_property(CACHE LXQ_FETCH_LIBXML2 PROPERTY STRINGS AUTO ON OFF)

  if(LXQ_FETCH_LIBXML2 STREQUAL "OFF")
    find_package(LibXml2 REQUIRED)
  else()
    if(LXQ_FETCH_LIBXML2 STREQUAL "AUTO" AND NOT CPM_DOWNLOAD_ALL AND NOT CPM_DOWNLOAD_LibXml2)
      find_package(LibXml2 QUIET)
    endif()

    if(NOT LibXml2_FOUND)
      message(STATUS "lxml2-query: LibXml2 not found on system; fetching GNOME/libxml2 via CPM")
      CPMAddPackage(
        NAME LibXml2
        GITHUB_REPOSITORY GNOME/libxml2
        GIT_TAG v2.13.9
        GIT_SHALLOW TRUE
        SYSTEM ON
        OPTIONS
          "BUILD_SHARED_LIBS OFF"
          "LIBXML2_WITH_ICONV OFF"
          "LIBXML2_WITH_ICU OFF"
          "LIBXML2_WITH_LZMA OFF"
          "LIBXML2_WITH_ZLIB OFF"
          "LIBXML2_WITH_MODULES OFF"
          "LIBXML2_WITH_PYTHON OFF"
          "LIBXML2_WITH_PROGRAMS OFF"
          "LIBXML2_WITH_TESTS OFF")
    endif()
  endif()

  if(TARGET LibXml2::LibXml2)
    _lxq_mark_target_system(LibXml2::LibXml2)
    target_link_libraries(${PROJECT_NAME} PUBLIC LibXml2::LibXml2)
  elseif(TARGET LibXml2)
    _lxq_mark_target_system(LibXml2)
    target_link_libraries(${PROJECT_NAME} PUBLIC LibXml2)
  endif()
endif()

set(LXQ_XPATH_DEP_LINK PRIVATE)
if(LXML2_QUERY_PUBLIC_XPATH_DEPS)
  set(LXQ_XPATH_DEP_LINK PUBLIC)
endif()

if(LXML2_QUERY_XPATH3)

  find_package(utf8proc QUIET)
  if(NOT TARGET utf8proc)
    CPMAddPackage(
      NAME utf8proc
      GITHUB_REPOSITORY JuliaStrings/utf8proc
      GIT_TAG v2.9.0
      OPTIONS "UTF8PROC_INSTALL OFF"
    )
  endif()
  if(TARGET utf8proc)
    _lxq_mark_target_system(utf8proc)
    target_link_libraries(${PROJECT_NAME} ${LXQ_XPATH_DEP_LINK} utf8proc)
    target_compile_definitions(${PROJECT_NAME} PRIVATE UTF8PROC_STATIC)
  endif()

  find_package(FastFloat QUIET)
  if(NOT TARGET FastFloat::fast_float AND NOT TARGET fast_float)
    CPMAddPackage(
      NAME fast_float
      GITHUB_REPOSITORY fastfloat/fast_float
      GIT_TAG v6.1.6
      OPTIONS "FASTFLOAT_TEST OFF"
    )
  endif()
  if(TARGET FastFloat::fast_float)
    _lxq_mark_target_system(FastFloat::fast_float)
    target_link_libraries(${PROJECT_NAME} ${LXQ_XPATH_DEP_LINK} FastFloat::fast_float)
  elseif(TARGET fast_float)
    _lxq_mark_target_system(fast_float)
    target_link_libraries(${PROJECT_NAME} ${LXQ_XPATH_DEP_LINK} fast_float)
  endif()

  find_package(jsoncons QUIET)
  if(NOT TARGET jsoncons)
    CPMAddPackage(
      NAME jsoncons
      GITHUB_REPOSITORY danielaparker/jsoncons
      GIT_TAG v0.178.0
      OPTIONS "JSONCONS_BUILD_TESTS OFF"
    )
  endif()
  if(TARGET jsoncons)
    _lxq_mark_target_system(jsoncons)
    target_link_libraries(${PROJECT_NAME} ${LXQ_XPATH_DEP_LINK} jsoncons)
  endif()
endif()

if(LXML2_QUERY_XPATH3 OR LXML2_QUERY_CSS_RE2)
  find_package(re2 QUIET)
  if(NOT TARGET re2::re2 AND NOT TARGET re2)
    CPMAddPackage(
      NAME re2
      GITHUB_REPOSITORY google/re2
      GIT_TAG 2023-03-01
      OPTIONS "RE2_BUILD_TESTING OFF"
    )
  endif()
  if(TARGET re2::re2)
    _lxq_mark_target_system(re2::re2)
    target_link_libraries(${PROJECT_NAME} ${LXQ_XPATH_DEP_LINK} re2::re2)
  elseif(TARGET re2)
    _lxq_mark_target_system(re2)
    target_link_libraries(${PROJECT_NAME} ${LXQ_XPATH_DEP_LINK} re2)
  endif()
endif()

if(LXML2_QUERY_BACKEND STREQUAL "LEXBOR" OR (LXML2_QUERY_HTML5 AND LXML2_QUERY_BACKEND STREQUAL "LIBXML2"))
  set(LXQ_LEXBOR_LINK PRIVATE)
  if(LXML2_QUERY_BACKEND STREQUAL "LEXBOR")
    set(LXQ_LEXBOR_LINK PUBLIC)
  endif()
  set(LXQ_FETCH_LEXBOR "AUTO" CACHE STRING
    "Whether to fetch lexbor from source: AUTO (fallback if not found), ON (always fetch), OFF (require system)")
  set_property(CACHE LXQ_FETCH_LEXBOR PROPERTY STRINGS AUTO ON OFF)

  if(LXQ_FETCH_LEXBOR STREQUAL "OFF")
    find_package(lexbor REQUIRED)
  else()
    if(LXQ_FETCH_LEXBOR STREQUAL "AUTO" AND NOT CPM_DOWNLOAD_ALL AND NOT CPM_DOWNLOAD_lexbor)
      find_package(lexbor QUIET)
    endif()

    if(NOT TARGET lexbor::lexbor_static AND NOT TARGET lexbor_static AND NOT TARGET lexbor)
      message(STATUS "lxml2-query: lexbor not found on system; fetching lexbor/lexbor via CPM")
      CPMAddPackage(
        NAME lexbor
        GITHUB_REPOSITORY lexbor/lexbor
        GIT_TAG v2.4.0
        GIT_SHALLOW TRUE
        OPTIONS
          "LEXBOR_BUILD_SHARED OFF"
          "LEXBOR_BUILD_STATIC ON"
          "LEXBOR_BUILD_TESTS OFF"
          "LEXBOR_BUILD_EXAMPLES OFF"
      )
    endif()
  endif()
  if(TARGET lexbor_static)
    _lxq_mark_target_system(lexbor_static)
    target_link_libraries(${PROJECT_NAME} ${LXQ_LEXBOR_LINK} lexbor_static)
    target_compile_definitions(${PROJECT_NAME} ${LXQ_LEXBOR_LINK} LEXBOR_STATIC)
  elseif(TARGET lexbor::lexbor_static)
    _lxq_mark_target_system(lexbor::lexbor_static)
    target_link_libraries(${PROJECT_NAME} ${LXQ_LEXBOR_LINK} lexbor::lexbor_static)
    target_compile_definitions(${PROJECT_NAME} ${LXQ_LEXBOR_LINK} LEXBOR_STATIC)
  elseif(TARGET lexbor)
    _lxq_mark_target_system(lexbor)
    target_link_libraries(${PROJECT_NAME} ${LXQ_LEXBOR_LINK} lexbor)
  endif()
endif()

set(CMAKE_C_FLAGS "${_LXQ_SAVED_C_FLAGS}")
set(CMAKE_CXX_FLAGS "${_LXQ_SAVED_CXX_FLAGS}")
set(BUILD_SHARED_LIBS "${_LXQ_SAVED_BUILD_SHARED_LIBS}")

add_library(mgp::${PROJECT_NAME} ALIAS ${PROJECT_NAME})

option(LXML2_QUERY_INSTALL "Enable installation" OFF)

if(LXML2_QUERY_INSTALL)
  set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_SOURCE_DIR}/README.md")
  include(CPack)

  set(CPACK_GENERATOR "ZIP")
  set(CPACK_PACKAGE_NAME "lxml2-query")
  set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
  set(CPACK_PACKAGE_DESCRIPTION "lxml2-query library")
  set(CPACK_PACKAGE_INSTALL_DIRECTORY "lxml2-query")
  set(CPACK_SOURCE_IGNORE_FILES "/.git/" "/build/" "/\\.vscode/")

  set(${PROJECT_NAME}_INSTALL_CMAKEDIR
      "${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME}"
      CACHE STRING "Path to install ${PROJECT_NAME} Config*.cmake files to.")
  set(${PROJECT_NAME}_MODULE_INSTALL_DIR
      "${CMAKE_INSTALL_LIBDIR}/cmake"
      CACHE STRING "Path to install ${PROJECT_NAME}'s .cmake module files to.")

  write_basic_package_version_file(
    "${PROJECT_NAME}ConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)

  configure_package_config_file(
    "${CMAKE_MODULE_PATH}/${PROJECT_NAME}Config.cmake.in"
    "${PROJECT_BINARY_DIR}/${PROJECT_NAME}Config.cmake"
    INSTALL_DESTINATION "${${PROJECT_NAME}_INSTALL_CMAKEDIR}"
    PATH_VARS ${PROJECT_NAME}_MODULE_INSTALL_DIR)

  install(
    TARGETS ${PROJECT_NAME}
    EXPORT ${PROJECT_NAME}_Targets
    INCLUDES
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")

  install(
    EXPORT ${PROJECT_NAME}_Targets
    NAMESPACE ${PROJECT_NAME}::
    FILE "${PROJECT_NAME}Targets.cmake"
    DESTINATION "${${PROJECT_NAME}_INSTALL_CMAKEDIR}")

  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}Config.cmake"
                "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}ConfigVersion.cmake"
          DESTINATION "${${PROJECT_NAME}_INSTALL_CMAKEDIR}")
endif()

option(LXML2_QUERY_TESTS "Enable tests" OFF)
cmake_dependent_option(LXML2_QUERY_CONFORMANCE_TESTS "Enable vendored CSS/XPath conformance test runners" ON "LXML2_QUERY_TESTS" OFF)
option(LXML2_QUERY_FUZZING "Build fuzzing target" OFF)
option(LXML2_QUERY_BENCHMARKS "Build microbenchmark suite" OFF)

if(LXML2_QUERY_TESTS OR LXML2_QUERY_CONFORMANCE_TESTS OR LXML2_QUERY_FUZZING)
  add_subdirectory(tests)
endif()
if(LXML2_QUERY_BENCHMARKS)
  add_subdirectory(tests/benchmarks)
endif()
