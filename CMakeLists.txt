cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

project(TouchMask_API VERSION 1.0.0)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)
add_library(${PROJECT_NAME} SHARED ${SOURCES})

#Fun little experiment that makes (almost) every button in the game have an accurate hitbox
#cmake -DTOUCHMASK_EXPERIMENTAL=ON build
option(TOUCHMASK_EXPERIMENTAL "Build with experiments/" OFF)
if (TOUCHMASK_EXPERIMENTAL)
    file(GLOB_RECURSE EXP_SOURCES CONFIGURE_DEPENDS experiments/*.cpp)
    target_sources(${PROJECT_NAME} PRIVATE ${EXP_SOURCES})
endif()

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find Geode SDK! Please define GEODE_SDK environment variable to point to Geode")
else()
    message(STATUS "Found Geode: $ENV{GEODE_SDK}")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

setup_geode_mod(${PROJECT_NAME})
