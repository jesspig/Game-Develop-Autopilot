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

function(gda_resolve_cache_or_env _name _out_var)
    if(DEFINED ENV{${_name}})
        set(${_out_var} "$ENV{${_name}}" PARENT_SCOPE)
    else()
        set(${_out_var} "${${_name}}" PARENT_SCOPE)
    endif()
endfunction()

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

if(DEFINED ENV{GDA_CPU_COUNT})
    gda_require_positive_uint("ENV{GDA_CPU_COUNT}" "$ENV{GDA_CPU_COUNT}")
    set(_cpu "$ENV{GDA_CPU_COUNT}")
endif()
if(DEFINED ENV{GDA_TOTAL_MEM_MB})
    gda_require_positive_uint("ENV{GDA_TOTAL_MEM_MB}" "$ENV{GDA_TOTAL_MEM_MB}")
    set(_mem_mb "$ENV{GDA_TOTAL_MEM_MB}")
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

gda_require_uint("GDA_COMPILE_JOBS" "${_gda_compile_jobs_raw}")
gda_require_uint("GDA_LINK_JOBS" "${_gda_link_jobs_raw}")
gda_require_uint("GDA_UNITY_BATCH_SIZE" "${_gda_unity_batch_size_raw}")
gda_require_positive_uint("GDA_MAX_COMPILE_MEM_MB" "${_gda_max_compile_mem_mb}")
gda_require_positive_uint("GDA_MAX_LINK_MEM_MB" "${_gda_max_link_mem_mb}")
gda_require_positive_uint("GDA_UNITY_MEM_MB" "${_gda_unity_mem_mb}")

# ── 3. Compute compile pool (Ninja -j) ──
#     precedence: env GDA_COMPILE_JOBS > cache GDA_COMPILE_JOBS (!=0) > auto
#     auto bound: max(1, min(memory bound, cpu - reserve))
if(NOT "${_gda_compile_jobs_raw}" STREQUAL "0")
    set(_compile_jobs "${_gda_compile_jobs_raw}")
else()
    if(DEFINED GDA_IS_CI AND GDA_IS_CI)
        set(_reserve 0)
    else()
        set(_reserve 2)
    endif()
    math(EXPR _from_mem "${_mem_mb} / ${_gda_max_compile_mem_mb}")
    math(EXPR _from_cpu "${_cpu} - ${_reserve}")
    if(_from_cpu LESS 1)
        set(_from_cpu 1)
    endif()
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
set(CMAKE_BUILD_PARALLEL_LEVEL "${_compile_jobs}" CACHE STRING
    "Max parallel build jobs (auto)" FORCE)

# ── 4. Compute link pool (Ninja pool, separate from compile) ──
#     linking needs more memory and blocks the linker, cap at 4
if(NOT "${_gda_link_jobs_raw}" STREQUAL "0")
    set(_link_jobs "${_gda_link_jobs_raw}")
else()
    math(EXPR _from_mem_link "${_mem_mb} / ${_gda_max_link_mem_mb}")
    if(_from_mem_link LESS 1)
        set(_from_mem_link 1)
    endif()
    # prefer memory bound over cpu bound for linking
    if(_from_mem_link LESS 4)
        set(_link_jobs ${_from_mem_link})
    else()
        set(_link_jobs 4)
    endif()
endif()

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
#     memory-aware:  each unity file should fit in GDA_UNITY_MEM_MB
#     cpu-aware:     cap at cpu/2 to keep parallelism
option(GDA_UNITY_BUILD "Enable unity (jumbo) build" ON)

set(GDA_UNITY_ENABLED OFF)
set(GDA_UNITY_BATCH 1)

if(GDA_UNITY_BUILD AND _cpu GREATER 1)
    set(GDA_UNITY_ENABLED ON)
    if(NOT "${_gda_unity_batch_size_raw}" STREQUAL "0")
        set(GDA_UNITY_BATCH "${_gda_unity_batch_size_raw}")
        message(STATUS "[gda] Unity: batch=${GDA_UNITY_BATCH} (user-specified)")
    else()
        math(EXPR _batch_from_mem "${_mem_mb} / ${_gda_unity_mem_mb}")
        math(EXPR _batch_from_cpu "(${_cpu} + 1) / 2")
        if(_batch_from_cpu LESS 1)
            set(_batch_from_cpu 1)
        endif()
        if(_batch_from_mem LESS _batch_from_cpu)
            set(GDA_UNITY_BATCH ${_batch_from_mem})
        else()
            set(GDA_UNITY_BATCH ${_batch_from_cpu})
        endif()
        if(GDA_UNITY_BATCH LESS 2)
            set(GDA_UNITY_BATCH 2)   # minimum 2 per batch
        endif()
        message(STATUS "[gda] Unity: batch=${GDA_UNITY_BATCH} "
            "(${_cpu} cores, ${_mem_mb} MB, ${_gda_unity_mem_mb} MB/unit)")
    endif()
else()
    message(STATUS "[gda] Unity: disabled (${_cpu} core(s))")
endif()
