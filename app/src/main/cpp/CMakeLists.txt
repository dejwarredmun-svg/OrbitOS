cmake_minimum_required(VERSION 3.22.1)
project(orbit_native LANGUAGES CXX)

add_library(orbit_native SHARED native_renderer.cpp)

target_compile_features(orbit_native PRIVATE cxx_std_17)
target_compile_options(orbit_native PRIVATE
    -Wall
    -Wextra
    -Wno-unused-parameter
    -fno-exceptions
    -fno-rtti
)

find_library(android-lib android)
find_library(log-lib log)
find_library(vulkan-lib vulkan)

target_link_libraries(orbit_native
    ${android-lib}
    ${log-lib}
    ${vulkan-lib}
)
