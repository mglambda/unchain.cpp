cmake_minimum_required(VERSION 3.16)
project(unchain VERSION 1.0.0 LANGUAGES CXX)

# Force Debug mode by default because typing -D is apparently too hard
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug" CACHE STRING "Choose the type of build." FORCE)
endif()


set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# --- Mandatory Legacy Policies ---
# These are required to handle the outdated CMake scripts within the oatpp dependency.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
if(POLICY CMP0048)
    cmake_policy(SET CMP0048 NEW)
endif()
if(POLICY CMP0077)
    cmake_policy(SET CMP0077 NEW)
endif()

# --- Dependencies ---
include(FetchContent)

FetchContent_Declare(
    oatpp
    GIT_REPOSITORY https://github.com/oatpp/oatpp.git
    GIT_TAG        1.3.1
)
FetchContent_MakeAvailable(oatpp)

find_package(PkgConfig REQUIRED)
pkg_check_modules(EI REQUIRED IMPORTED_TARGET libei-1.0)
pkg_check_modules(SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)
find_package(spdlog REQUIRED)


find_package(PkgConfig REQUIRED)
pkg_check_modules(SPEECHD REQUIRED speech-dispatcher)







# --- Executable Setup ---
file(GLOB_RECURSE SOURCES "src/*.cpp")
add_executable(${PROJECT_NAME} ${SOURCES})

# Explicitly add the oatpp source directory to include path
target_include_directories(${PROJECT_NAME} PRIVATE 
    src 
    ${oatpp_SOURCE_DIR}/src
    ${SPEECHD_INCLUDE_DIRS}    
)

# Fetching yaml-cpp because looking at JSON files apparently ruins your vibe
FetchContent_Declare(
    yaml-cpp
    GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git
    GIT_TAG        0.8.0 # Or whatever recent tag hasn't been broken yet
)

# This actually downloads and populates the dependency at configure time
FetchContent_MakeAvailable(yaml-cpp)

# Link against the raw 'oatpp' target
target_link_libraries(${PROJECT_NAME} PRIVATE
    PkgConfig::EI
    PkgConfig::SYSTEMD
    spdlog::spdlog
    oatpp
    yaml-cpp::yaml-cpp
${SPEECHD_LIBRARIES}    
)

# Hardening fix AND Debug Logging
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    target_compile_definitions(${PROJECT_NAME} PRIVATE 
        _FORTIFY_SOURCE=0 
        SPDLOG_ACTIVE_LEVEL=SPDLOG_LEVEL_DEBUG
    )
endif()

target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra -Wpedantic -Werror -Wno-unused-parameter)


