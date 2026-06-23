cmake_minimum_required(VERSION 3.10)
project(orca2ei VERSION 1.0.0 LANGUAGES CXX)

# If you aren't using at least C++17 in 2026, you deserve to fail.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Begging the system for our cursed dependencies
find_package(PkgConfig REQUIRED)
pkg_check_modules(EI REQUIRED libei-1.0)
pkg_check_modules(SYSTEMD REQUIRED libsystemd)

# Grabbing all your messy source files so you don't have to list them manually like a peasant
file(GLOB_RECURSE SOURCES "src/*.cpp")

# Defining the actual executable
add_executable(${PROJECT_NAME} ${SOURCES})

# Telling CMake where your headers live
target_include_directories(${PROJECT_NAME} PRIVATE src)

# Linking the libraries so the linker doesn't throw a tantrum
target_link_libraries(${PROJECT_NAME} PRIVATE
    ${EI_LIBRARIES}
    ${SYSTEMD_LIBRARIES}
)

# Including the library headers
target_include_directories(${PROJECT_NAME} PRIVATE
    ${EI_INCLUDE_DIRS}
    ${SYSTEMD_INCLUDE_DIRS}
)

# Adding compiler flags to ruin your self-esteem
target_compile_options(${PROJECT_NAME} PRIVATE
    ${EI_CFLAGS_OTHER}
    ${SYSTEMD_CFLAGS_OTHER}
    -Wall -Wextra -Wpedantic -Werror # Treat warnings as errors, cry about it.
)
