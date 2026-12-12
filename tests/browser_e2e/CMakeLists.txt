cmake_minimum_required(VERSION 3.20)
project("lxml2-query-browser-e2e" LANGUAGES C CXX)

set(LXML2_QUERY_BACKEND "BROWSER" CACHE STRING "" FORCE)
set(LXML2_QUERY_BROWSER_EMBIND ON CACHE BOOL "" FORCE)
set(LXML2_QUERY_TESTS OFF CACHE BOOL "" FORCE)
set(LXML2_QUERY_CONFORMANCE_TESTS OFF CACHE BOOL "" FORCE)
set(LXML2_QUERY_XPATH3 ON CACHE BOOL "" FORCE)

add_subdirectory(../.. lxml2-query-build)

add_executable(browser_e2e browser_e2e_main.cpp)
target_link_libraries(browser_e2e PRIVATE lxml2-query)
target_compile_features(browser_e2e PRIVATE cxx_std_17)
target_link_options(browser_e2e PRIVATE
  "-lembind"
  "-sALLOW_MEMORY_GROWTH=1"
  "-sMODULARIZE=1"
  "-sEXPORT_NAME=createLxqE2E"
  "-sEXPORTED_RUNTIME_METHODS=['HEAPU8','HEAPU32']")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/index.html"
               "${CMAKE_CURRENT_BINARY_DIR}/index.html" COPYONLY)
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/bench_browser.html"
               "${CMAKE_CURRENT_BINARY_DIR}/bench_browser.html" COPYONLY)
