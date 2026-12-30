# ====================================================================
# BuildOptimization — memory + CPU + file-count aware
#
# Ninja jobs:   min(memory_per_job, cpu_cores - reserve)  (reserve: CI=0, else 2)
# Unity batch:  min(memory_per_batch, cpu_cores / 2)
# Link jobs:    min(memory_per_link, 4) — linking is memory-heavy
#
# User overrides (cmake -D... or environment):
#   GDA_COMPILE_JOBS       — force compile parallelism (0 = auto)
#   GDA_LINK_JOBS          — force link parallelism (0 = auto)
#   GDA_UNITY_BATCH_SIZE   — force unity batch size (0 = auto)
#   GDA_MAX_COMPILE_MEM_MB — per-compile-job memory estimate (default 1500)
#   GDA_MAX_LINK_MEM_MB    — per-link-job memory estimate (default 4000)
#   GDA_UNITY_MEM_MB       — per-unity-file memory allowance (default 500)
#   GDA_CPU_COUNT / GDA_TOTAL_MEM_MB — simulate hardware for policy checks
# ====================================================================

function(gda_require_uint _label _value)
    if(NOT "${_value}" MATCHES "^[0-9]+$")
        message(FATAL_ERROR "[gda] ${_label} 须为非负整数，实际为 '${_value}'")
    endif()
endfunction()

function(gda_require_positive_uint _label _value)
    if(NOT "${_value}" MATCHES "^[1-9][0-9]*$")
        message(FATAL_ERROR "[gda] ${_label} 须为正整数，实际为 '${_value}'")
    endif()
endfunction()

function(gda_normalize_uint _label _value _out_var)
    gda_require_uint("${_label}" "${_value}")
    string(REGEX REPLACE "^0+([0-9])" "\\1" _normalized "${_value}")
    if("${_normalized}" STREQUAL "")
        set(_normalized "0")
    endif()
    set(${_out_var} "${_normalized}" PARENT_SCOPE)
endfunction()

function(gda_resolve_cache_or_env _name _out_var)
    if(DEFINED ENV{${_name}} AND NOT "$ENV{${_name}}" STREQUAL "")
        set(${_out_var} "$ENV{${_name}}" PARENT_SCOPE)
    elseif(DEFINED ${_name} AND NOT "${${_name}}" STREQUAL "")
        set(${_out_var} "${${_name}}" PARENT_SCOPE)
    else()
        set(${_out_var} "" PARENT_SCOPE)
    endif()
endfunction()

get_filename_component(_gda_project_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

# ── 1. Detect hardware ──
include(ProcessorCount)
ProcessorCount(_cpu)
if(_cpu LESS 1)
    set(_cpu 1)
endif()

cmake_host_system_information(RESULT _mem_mb QUERY TOTAL_PHYSICAL_MEMORY)
if(_mem_mb LESS 1)
    set(_mem_mb 1024)   # fallback: 1 GB
endif()

if(DEFINED ENV{GDA_CPU_COUNT} AND NOT "$ENV{GDA_CPU_COUNT}" STREQUAL "")
    gda_normalize_uint("ENV{GDA_CPU_COUNT}" "$ENV{GDA_CPU_COUNT}" _cpu_env)
    if(_cpu_env LESS 1)
        message(FATAL_ERROR "[gda] ENV{GDA_CPU_COUNT} 须为正整数，实际为 '$ENV{GDA_CPU_COUNT}'")
    endif()
    set(_cpu "${_cpu_env}")
endif()
if(DEFINED ENV{GDA_TOTAL_MEM_MB} AND NOT "$ENV{GDA_TOTAL_MEM_MB}" STREQUAL "")
    gda_normalize_uint("ENV{GDA_TOTAL_MEM_MB}" "$ENV{GDA_TOTAL_MEM_MB}" _mem_env)
    if(_mem_env LESS 1)
        message(FATAL_ERROR "[gda] ENV{GDA_TOTAL_MEM_MB} 须为正整数，实际为 '$ENV{GDA_TOTAL_MEM_MB}'")
    endif()
    set(_mem_mb "${_mem_env}")
endif()

message(STATUS "[gda] Hardware: ${_cpu} cores, ${_mem_mb} MB RAM")

# ── 2. User overrides with validation ──
set(GDA_COMPILE_JOBS "0" CACHE STRING
    "Max parallel compile jobs (0 = auto)")
set(GDA_LINK_JOBS "0" CACHE STRING
    "Max parallel link jobs (0 = auto)")
set(GDA_UNITY_BATCH_SIZE "0" CACHE STRING
    "Unity batch count (0 = auto)")
set(GDA_MAX_COMPILE_MEM_MB "1500" CACHE STRING
    "Estimated memory per compile job (MB)")
set(GDA_MAX_LINK_MEM_MB "4000" CACHE STRING
    "Estimated memory per link job (MB)")
set(GDA_UNITY_MEM_MB "500" CACHE STRING
    "Memory allowance per unity-batch file (MB)")

gda_resolve_cache_or_env(GDA_COMPILE_JOBS _gda_compile_jobs_raw)
gda_resolve_cache_or_env(GDA_LINK_JOBS _gda_link_jobs_raw)
gda_resolve_cache_or_env(GDA_MAX_COMPILE_MEM_MB _gda_max_compile_mem_mb)
gda_resolve_cache_or_env(GDA_MAX_LINK_MEM_MB _gda_max_link_mem_mb)
gda_resolve_cache_or_env(GDA_UNITY_MEM_MB _gda_unity_mem_mb)
gda_resolve_cache_or_env(GDA_UNITY_BATCH_SIZE _gda_unity_batch_size_raw)

gda_normalize_uint("GDA_COMPILE_JOBS" "${_gda_compile_jobs_raw}" _gda_compile_jobs)
gda_normalize_uint("GDA_LINK_JOBS" "${_gda_link_jobs_raw}" _gda_link_jobs)
gda_normalize_uint("GDA_UNITY_BATCH_SIZE" "${_gda_unity_batch_size_raw}" _gda_unity_batch_size)
gda_normalize_uint("GDA_MAX_COMPILE_MEM_MB" "${_gda_max_compile_mem_mb}" _gda_max_compile_mem_mb)
gda_normalize_uint("GDA_MAX_LINK_MEM_MB" "${_gda_max_link_mem_mb}" _gda_max_link_mem_mb)
gda_normalize_uint("GDA_UNITY_MEM_MB" "${_gda_unity_mem_mb}" _gda_unity_mem_mb)
foreach(_gda_mem_setting IN ITEMS _gda_max_compile_mem_mb _gda_max_link_mem_mb _gda_unity_mem_mb)
    if(${_gda_mem_setting} LESS 1)
        message(FATAL_ERROR "[gda] ${_gda_mem_setting} 须为正整数，实际为 '${${_gda_mem_setting}}'")
    endif()
endforeach()

# ── 3. Compute link pool first (reserve link memory budget) ──
#     linking needs more memory and blocks the linker, cap at 4
#     reserve at most a quarter of RAM for concurrent link edges
if(NOT "${_gda_link_jobs}" STREQUAL "0")
    set(_link_jobs "${_gda_link_jobs}")
else()
    math(EXPR _link_budget_mb "${_mem_mb} / 4")
    math(EXPR _from_mem_link "${_link_budget_mb} / ${_gda_max_link_mem_mb}")
    if(_from_mem_link LESS 1)
        set(_from_mem_link 1)
    endif()
    if(_from_mem_link LESS 4)
        set(_link_jobs ${_from_mem_link})
    else()
        set(_link_jobs 4)
    endif()
endif()

# ── 4. Compute compile pool under a shared memory budget ──
#     global -j caps all concurrent edges, so worst-case peak is
#     min(link_jobs, compile_jobs) * link_mem + (compile_jobs - links) * compile_mem
if(NOT "${_gda_compile_jobs}" STREQUAL "0")
    set(_compile_jobs "${_gda_compile_jobs}")
else()
    if(DEFINED GDA_IS_CI AND GDA_IS_CI)
        set(_reserve 0)
    else()
        set(_reserve 2)
    endif()
    math(EXPR _from_cpu "${_cpu} - ${_reserve}")
    if(_from_cpu LESS 1)
        set(_from_cpu 1)
    endif()
    math(EXPR _link_reserved_mb "${_link_jobs} * ${_gda_max_link_mem_mb}")
    math(EXPR _compile_budget_mb "${_mem_mb} - ${_link_reserved_mb}")
    if(_compile_budget_mb LESS 0)
        set(_compile_budget_mb 0)
    endif()
    math(EXPR _compile_extra "${_compile_budget_mb} / ${_gda_max_compile_mem_mb}")
    math(EXPR _from_mem "${_link_jobs} + ${_compile_extra}")
    if(_from_mem LESS _from_cpu)
        set(_compile_jobs ${_from_mem})
    else()
        set(_compile_jobs ${_from_cpu})
    endif()
    if(_compile_jobs LESS 1)
        set(_compile_jobs 1)
    endif()
endif()
set(GDA_COMPILE_JOBS_EFFECTIVE "${_compile_jobs}" CACHE STRING
    "Effective compile jobs (auto)" FORCE)
set(CMAKE_BUILD_PARALLEL_LEVEL "${_compile_jobs}")

# ── 5. Create Ninja job pools ──
# 使用 gda_ 前缀避免与上游依赖的 compile_pool/link_pool 冲突
set(GDA_JOB_POOL_COMPILE "")
set(GDA_JOB_POOL_LINK "")
if(CMAKE_GENERATOR MATCHES "Ninja")
    set_property(GLOBAL APPEND PROPERTY JOB_POOLS
        gda_compile_pool=${_compile_jobs}
        gda_link_pool=${_link_jobs})
    set(GDA_JOB_POOL_COMPILE gda_compile_pool)
    set(GDA_JOB_POOL_LINK gda_link_pool)
    message(STATUS "[gda] Ninja pools: compile=${_compile_jobs}, link=${_link_jobs}")
else()
    message(STATUS "[gda] Ninja jobs: ${_compile_jobs} (non-Ninja generator)")
endif()

function(gda_apply_job_pools target)
    if(GDA_JOB_POOL_COMPILE STREQUAL "")
        return()
    endif()
    set_target_properties(${target} PROPERTIES
        JOB_POOL_COMPILE "${GDA_JOB_POOL_COMPILE}"
        JOB_POOL_LINK "${GDA_JOB_POOL_LINK}")
endfunction()

# ── 6. Unity batch size ──
#     GDA_UNITY_MEM_MB bounds concurrent unity TUs, not the source merge count
#     batch derives from source count vs. unity parallelism with a sane cap
option(GDA_UNITY_BUILD "Enable unity (jumbo) build" ON)

set(GDA_UNITY_ENABLED OFF)
set(GDA_UNITY_BATCH 1)

if(GDA_UNITY_BUILD AND _cpu GREATER 1)
    set(GDA_UNITY_ENABLED ON)
    if(NOT "${_gda_unity_batch_size}" STREQUAL "0")
        set(GDA_UNITY_BATCH "${_gda_unity_batch_size}")
        message(STATUS "[gda] Unity: batch=${GDA_UNITY_BATCH} (user-specified)")
    else()
        file(GLOB_RECURSE _gda_unity_sources "${_gda_project_root}/src/*.cpp")
        list(LENGTH _gda_unity_sources _gda_source_count)
        if(_gda_source_count LESS 1)
            set(_gda_source_count 64)
        endif()
        math(EXPR _unity_concurrency_mem "${_mem_mb} / ${_gda_unity_mem_mb}")
        if(_unity_concurrency_mem LESS 1)
            set(_unity_concurrency_mem 1)
        endif()
        set(_unity_parallel ${_compile_jobs})
        if(_unity_parallel GREATER _unity_concurrency_mem)
            set(_unity_parallel ${_unity_concurrency_mem})
        endif()
        if(_unity_parallel LESS 1)
            set(_unity_parallel 1)
        endif()
        math(EXPR _batch_from_parallel "(${_gda_source_count} + ${_unity_parallel} - 1) / ${_unity_parallel}")
        if(_batch_from_parallel GREATER 16)
            set(GDA_UNITY_BATCH 16)
        else()
            set(GDA_UNITY_BATCH ${_batch_from_parallel})
        endif()
        if(GDA_UNITY_BATCH LESS 2)
            set(GDA_UNITY_BATCH 2)
        endif()
        message(STATUS "[gda] Unity: batch=${GDA_UNITY_BATCH} "
            "(${_gda_source_count} sources, ${_unity_parallel} unity jobs, ${_gda_unity_mem_mb} MB/unit)")
    endif()
else()
    message(STATUS "[gda] Unity: disabled (${_cpu} core(s))")
endif()
