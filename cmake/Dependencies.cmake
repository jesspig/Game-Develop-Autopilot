# ====================================================================
# Game-Develop-Autopilot 依赖管理 (git submodule)
#
# godot-cpp / googletest / rapidjson 均以 submodule 置于 third_party/,
# 版本由 gitlink 锁定的 commit 唯一确定, 不随上游 tag 移动而漂移。
#
# 选 submodule 而非 FetchContent 的理由:
#   - third_party/ 在 build/ 之外, 不被 .gitignore 排除, 随仓库一同流转;
#     FetchContent 的缓存位于 build/<preset>/_deps/, 换机或内网克隆后不存在,
#     必须重新访问 GitHub —— 在无外网或 GitHub 不可达的环境下直接构建失败。
#   - submodule checkout 到位后, configure 阶段完全不产生任何网络访问。
#
# 检出方式: git clone --recurse-submodules <repo>
#           或事后 git submodule update --init --recursive
#
# 缺失时直接 FATAL_ERROR 而非回退网络拉取: 回退会让构建行为不确定,
# 内网环境下会在 configure 中途抛出难以定位的 git 报错。
# ====================================================================

get_filename_component(GDA_PROJECT_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(GDA_THIRD_PARTY_DIR "${GDA_PROJECT_ROOT}/third_party")
set(GDA_SUBMODULE_BIN_DIR "${CMAKE_CURRENT_BINARY_DIR}/_sub")

function(gda_require_submodule name)
    if(NOT EXISTS "${GDA_THIRD_PARTY_DIR}/${name}/CMakeLists.txt")
        message(FATAL_ERROR
            "[gda] third_party/${name} 缺失。请先初始化子模块:\n"
            "  git submodule update --init --recursive\n"
            "或重新克隆时加上 --recurse-submodules。")
    endif()
endfunction()

# ====================================================================
# godot-cpp — Godot Engine C++ 绑定层 (10.0.0-stable / 507ed9d)
# ====================================================================
if(GDA_BUILD_PLUGIN)
    gda_require_submodule(godot-cpp)
    set(GODOTCPP_API_VERSION "4.7" CACHE STRING "The Godot API version to target")
    add_subdirectory("${GDA_THIRD_PARTY_DIR}/godot-cpp" "${GDA_SUBMODULE_BIN_DIR}/godot-cpp")
    if(GDA_UNITY_ENABLED)
        set_target_properties(godot-cpp PROPERTIES
            UNITY_BUILD ON
            UNITY_BUILD_BATCH_SIZE ${GDA_UNITY_BATCH})
        message(STATUS "[gda] godot-cpp Unity: batch=${GDA_UNITY_BATCH} (shared policy)")
    else()
        set_target_properties(godot-cpp PROPERTIES UNITY_BUILD OFF)
        message(STATUS "[gda] godot-cpp Unity: disabled (shared policy)")
    endif()
endif()

# rapidjson — 头文件 JSON codec (297637bc0a0f00dc504dbc1a47ebdaa577f8ae19, MIT)
# 仅使用 include/rapidjson 头文件，不 add_subdirectory、不编译 bin/jsonchecker (JSON License)
if(NOT EXISTS "${GDA_THIRD_PARTY_DIR}/rapidjson/include/rapidjson/reader.h")
    message(FATAL_ERROR
        "[gda] third_party/rapidjson 缺失。请先初始化子模块:\n"
        "  git submodule update --init --recursive")
endif()
add_library(gda_rapidjson INTERFACE)
target_include_directories(gda_rapidjson SYSTEM INTERFACE
    "${GDA_THIRD_PARTY_DIR}/rapidjson/include")

message(STATUS "[gda] Dependencies: godot-cpp + rapidjson (third_party submodule)")
