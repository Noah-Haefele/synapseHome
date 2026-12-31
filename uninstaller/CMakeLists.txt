cmake_minimum_required(VERSION 3.20)
project(synapseHomeUninstaller LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(BUILD_STATIC_RUNTIME "Link libstdc++ and libgcc statically" ON)
option(BUILD_FULL_STATIC  "Link everything statically (requires musl/static libc)" OFF)

add_executable(synapseHomeUninstaller uninstaller.cpp)
target_include_directories(synapseHomeUninstaller PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(synapseHomeUninstaller PRIVATE -Wall -Wextra -Wpedantic)

if(BUILD_FULL_STATIC)
    target_link_options(synapseHomeUninstaller PRIVATE -static)
elseif(BUILD_STATIC_RUNTIME)
    target_link_options(synapseHomeUninstaller PRIVATE -static-libgcc -static-libstdc++)
endif()
