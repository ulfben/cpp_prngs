# A separate project that finds cpp_prngs as an installed package. The test
# suite installs cpp_prngs to a staging folder and builds this against it.
cmake_minimum_required(VERSION 3.21)
project(cpp_prngs_install_consumer LANGUAGES CXX)

find_package(cpp_prngs 0.9 REQUIRED CONFIG)

add_executable(install_consumer main.cpp)
target_link_libraries(install_consumer PRIVATE cpp_prngs::cpp_prngs)
