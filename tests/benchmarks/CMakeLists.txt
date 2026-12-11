cmake_minimum_required(VERSION 3.20)

add_executable(lxq-bench BenchmarkMain.cpp)
target_link_libraries(lxq-bench PRIVATE lxml2-query)
target_compile_features(lxq-bench PRIVATE cxx_std_17)
