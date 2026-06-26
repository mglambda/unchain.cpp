cmake_minimum_required(VERSION 3.12) # Imported targets need at least 3.12
project(wayland-unchained VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Treat warnings as errors because your code is definitely sloppy
add_compile_options(-Wall -Wextra -Wpedantic -Werror)

find_package(PkgConfig REQUIRED)


# The MAGIC WORD is IMPORTED_TARGET
pkg_check_modules(EI REQUIRED IMPORTED_TARGET libei-1.0)
pkg_check_modules(SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)

find_package(spdlog REQUIRED)


file(GLOB_RECURSE SOURCES "src/*.cpp")

add_executable(${PROJECT_NAME} ${SOURCES})

# Tell the target where its own internal headers live
target_include_directories(${PROJECT_NAME} PRIVATE src)

# The Paradigmatic Flex: Link the PkgConfig targets directly.
# This AUTOMATICALLY applies the /usr/include/libei-1.0/ path. No manual variables needed.
target_link_libraries(${PROJECT_NAME} PRIVATE
    PkgConfig::EI
    PkgConfig::SYSTEMD
spdlog::spdlog    
)

