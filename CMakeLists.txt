cmake_minimum_required(VERSION 3.28...4.2)

# ── 编译器自动探测 (project 之前) ──
# 优先级: Clang/clang-cl > 系统默认
if(NOT DEFINED CACHE{CMAKE_CXX_COMPILER})
    if(WIN32)
        find_program(GDA_CLANG_CL NAMES clang-cl)
        if(GDA_CLANG_CL)
            set(CMAKE_C_COMPILER "${GDA_CLANG_CL}")
            set(CMAKE_CXX_COMPILER "${GDA_CLANG_CL}")
            set(CMAKE_C_FLAGS "--target=x86_64-pc-windows-msvc" CACHE STRING "")
            set(CMAKE_CXX_FLAGS "--target=x86_64-pc-windows-msvc" CACHE STRING "")
            message(STATUS "[gda] Auto-detected: clang-cl (${GDA_CLANG_CL})")
        endif()
    else()
        find_program(GDA_CLANGXX NAMES clang++-19 clang++-18 clang++-17 clang++-16 clang++)
        if(GDA_CLANGXX)
            set(CMAKE_CXX_COMPILER "${GDA_CLANGXX}")
            get_filename_component(_cxx_name "${GDA_CLANGXX}" NAME)
            if(_cxx_name MATCHES "^clang\\+\\+-(.+)$")
                set(_ver "${CMAKE_MATCH_1}")
                find_program(GDA_CLANG NAMES "clang-${_ver}" "clang")
            else()
                find_program(GDA_CLANG NAMES "clang")
            endif()
            if(GDA_CLANG)
                set(CMAKE_C_COMPILER "${GDA_CLANG}")
            endif()
        endif()
    endif()
endif()

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" GDA_VERSION)
string(STRIP "${GDA_VERSION}" GDA_VERSION)
string(REGEX MATCH "^[0-9]+\\.[0-9]+\\.[0-9]+" GDA_VERSION_NUMERIC "${GDA_VERSION}")
if(GDA_VERSION_NUMERIC STREQUAL "")
    message(FATAL_ERROR "[gda] VERSION must start with major.minor.patch: ${GDA_VERSION}")
endif()

project(Game-Develop-Autopilot VERSION ${GDA_VERSION_NUMERIC} LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC OFF)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── 模块包含 ──
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# ── Ninja 探测 ──
find_program(GDA_NINJA NAMES ninja)
if(GDA_NINJA AND CMAKE_GENERATOR MATCHES "Ninja")
    message(STATUS "[gda] Ninja: ${GDA_NINJA}")
elseif(GDA_NINJA AND NOT CMAKE_GENERATOR MATCHES "Ninja")
    message(WARNING "[gda] Ninja available (${GDA_NINJA}) but generator is '${CMAKE_GENERATOR}'. Use -G Ninja for faster builds.")
endif()

option(GDA_BUILD_PLUGIN "Build the GDExtension plugin (CLI-only jobs turn this off)" ON)

include(Platform)
include(BuildOptimization)
include(CompilerOptions)
include(Cache)
include(Dependencies)
include(Lto)
include(skill_gen)

# ====================================================================
# game-develop-autopilot — SHARED (GDExtension)
# ====================================================================
configure_file(src/core/version.hpp.in "${CMAKE_BINARY_DIR}/generated/version.hpp" @ONLY)

if(GDA_BUILD_PLUGIN)

include(cmake/sources/gda_core.cmake)
include(cmake/sources/api_contract.cmake)
include(cmake/sources/api_storage.cmake)
include(cmake/sources/api_transport.cmake)
include(cmake/sources/api_instance_guard.cmake)

add_library(game-develop-autopilot SHARED
    ${GDA_CORE_SOURCES}
    ${GDA_API_CONTRACT_SOURCES}
    ${GDA_API_STORAGE_SOURCES}
    ${GDA_API_TRANSPORT_SOURCES}
    ${GDA_API_INSTANCE_GUARD_SOURCES})

set_source_files_properties(
    src/runtime/debugger_ops.cpp
    src/composition/program.cpp
    src/composition/engine.cpp
    src/composition/managed.cpp
    src/runtime/debugger_access.cpp
    src/runtime/runtime_ops.cpp
    src/composition/runtime.cpp
    src/composition/reflection.cpp
    src/composition/lifecycle.cpp
    src/composition/scripting.cpp
    PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)

add_dependencies(game-develop-autopilot gda_skill_embed_header)

set_target_properties(game-develop-autopilot PROPERTIES
    UNITY_BUILD ${GDA_UNITY_ENABLED}
    UNITY_BUILD_BATCH_SIZE ${GDA_UNITY_BATCH})

gda_apply_job_pools(game-develop-autopilot)

set_source_files_properties(
    src/runtime/game_bridge.cpp
    src/runtime/game_bridge_eval.cpp
    PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)

target_include_directories(game-develop-autopilot PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_BINARY_DIR}/generated)

target_link_libraries(game-develop-autopilot PRIVATE godot-cpp gda_rapidjson)
if(WIN32)
    target_compile_definitions(game-develop-autopilot PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(game-develop-autopilot PRIVATE ws2_32)
endif()
if(MSVC)
    target_link_options(game-develop-autopilot PRIVATE "/WHOLEARCHIVE:$<TARGET_FILE:godot-cpp>")
endif()

endif()

# ====================================================================
# gda CLI (C++ 重写) — 三目标: gda_protocol / gda_cli_core / gda_cli
# 构建产物统一命名为 gda（唯一 CLI，无双轨旧称）。
# ====================================================================
include(cmake/sources/cli_foundation.cmake)

add_library(gda_protocol STATIC ${GDA_PROTOCOL_SOURCES})
target_link_libraries(gda_protocol PRIVATE gda_rapidjson)
target_include_directories(gda_protocol PUBLIC
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_BINARY_DIR}/generated)
set_target_properties(gda_protocol PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON)

add_library(gda_cli_core STATIC ${GDA_CLI_FOUNDATION_SOURCES} ${GDA_CLI_PLATFORM_SOURCES})
target_include_directories(gda_cli_core PUBLIC
    ${CMAKE_SOURCE_DIR}/src/cli
    ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(gda_cli_core PUBLIC gda_protocol)
target_link_libraries(gda_cli_core PRIVATE gda_rapidjson)
if(WIN32)
    target_link_libraries(gda_cli_core PUBLIC shell32 ws2_32 bcrypt)
endif()
set_target_properties(gda_cli_core PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON)
gda_apply_job_pools(gda_cli_core)

add_executable(gda_cli ${GDA_CLI_MAIN_SOURCES})
target_include_directories(gda_cli PRIVATE
    ${CMAKE_SOURCE_DIR}/src/cli
    ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(gda_cli PRIVATE gda_cli_core)
set_target_properties(gda_cli PROPERTIES
    OUTPUT_NAME "gda"
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON)
gda_apply_job_pools(gda_cli)

# ====================================================================
# 测试基础设施 (默认关闭, 显式 -DGDA_ENABLE_TESTS=ON 启用)
# ====================================================================
option(GDA_ENABLE_TESTS "Enable tests" OFF)
if(GDA_ENABLE_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()