# ====================================================================
# Compiler cache: sccache / ccache auto-detection.
# 完全自动：优先 sccache (支持 MSVC)，回退 ccache (GCC/Clang only)
# 显式 -DCMAKE_*_COMPILER_LAUNCHER 优先于自动探测；GDA_NO_SCCACHE 仅清除
# 由本模块自动写入的 launcher。
# ====================================================================

find_program(GDA_SCCACHE NAMES sccache)
find_program(GDA_CCACHE NAMES ccache)

set(_gda_no_cache_raw "$ENV{GDA_NO_SCCACHE}")
string(TOLOWER "${_gda_no_cache_raw}" _gda_no_cache_lower)
set(_cache_opted_out FALSE)
if(_gda_no_cache_lower MATCHES "^(1|on|yes|true|y|[1-9][0-9]*)$")
    set(_cache_opted_out TRUE)
endif()

set(_cache_program "")
if(NOT _cache_opted_out)
    if(GDA_SCCACHE)
        set(_cache_program "${GDA_SCCACHE}")
    elseif(NOT MSVC AND GDA_CCACHE)
        # ccache 不支持 MSVC
        set(_cache_program "${GDA_CCACHE}")
    endif()
endif()

foreach(_gda_lang IN ITEMS C CXX)
    set(_gda_launcher_var "CMAKE_${_gda_lang}_COMPILER_LAUNCHER")
    set(_gda_auto_var "GDA_AUTO_${_gda_lang}_COMPILER_LAUNCHER")

    set(_gda_auto_value "")
    if(DEFINED ${_gda_auto_var})
        set(_gda_auto_value "${${_gda_auto_var}}")
    endif()

    if(_cache_opted_out)
        if(DEFINED ${_gda_auto_var} AND "${${_gda_launcher_var}}" STREQUAL "${_gda_auto_value}")
            set(${_gda_launcher_var} "" CACHE STRING "Compiler launcher" FORCE)
            unset(${_gda_auto_var} CACHE)
        endif()
    elseif(NOT DEFINED ${_gda_auto_var})
        set(_gda_launcher_normal FALSE)
        if(DEFINED ${_gda_launcher_var} AND NOT DEFINED CACHE{${_gda_launcher_var}})
            set(_gda_launcher_normal TRUE)
        endif()
        if(NOT DEFINED ${_gda_launcher_var} OR ("${${_gda_launcher_var}}" STREQUAL "" AND NOT _gda_launcher_normal))
            if(_cache_program)
                set(${_gda_launcher_var} "${_cache_program}" CACHE STRING
                    "Compiler launcher (auto-detected by GDA)" FORCE)
                set(${_gda_auto_var} "${_cache_program}" CACHE INTERNAL
                    "Launcher auto-set by GDA" FORCE)
            endif()
        else()
            set(${_gda_auto_var} "" CACHE INTERNAL "Launcher is user-managed")
        endif()
    elseif("${${_gda_launcher_var}}" STREQUAL "${_gda_auto_value}")
        if(_cache_program)
            set(${_gda_launcher_var} "${_cache_program}" CACHE STRING
                "Compiler launcher (auto-detected by GDA)" FORCE)
            set(${_gda_auto_var} "${_cache_program}" CACHE INTERNAL
                "Launcher auto-set by GDA" FORCE)
        else()
            set(${_gda_launcher_var} "" CACHE STRING "Compiler launcher" FORCE)
            unset(${_gda_auto_var} CACHE)
        endif()
    else()
        unset(${_gda_auto_var} CACHE)
    endif()
endforeach()

if(_cache_opted_out)
    message(STATUS "[gda] Cache: disabled via GDA_NO_SCCACHE")
elseif(_cache_program)
    get_filename_component(_cache_name "${_cache_program}" NAME)
    message(STATUS "[gda] Cache: ${_cache_name} (${_cache_program})")
else()
    message(STATUS "[gda] Cache: none found (direct compilation)")
endif()
