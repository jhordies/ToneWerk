# discover_engines.cmake
# Scans engine/ at configure time and builds source lists + per-file compile
# properties for every pmp engine found. A pmp engine is any directory under
# engine/ that has both a src/ subdirectory and a matching adapter in
# engine/adapters/<name>_engine.cpp.
#
# Engines with no src/ (e.g. la — header-only core, adapter only) are still
# compiled via the adapter glob and need no special flags.
#
# It appends to:
#   ALL_ENGINE_SOURCES  — all core + adapter + fx sources for add_library
#
# After include()ing this script, call apply_engine_flags() to set
# per-file COMPILE_DEFINITIONS and INCLUDE_DIRECTORIES.

set(ALL_ENGINE_SOURCES "")

# All adapter .cpp files (covers la_engine, sound_engine, and any future engines)
file(GLOB _adapter_sources "${ENGINE_DIR}/adapters/*.cpp")
list(APPEND ALL_ENGINE_SOURCES ${_adapter_sources})

# MK8 effect chain (not a pmp engine, no namespace needed)
list(APPEND ALL_ENGINE_SOURCES "${ENGINE_DIR}/fx/src/core/mk8_fx.cpp")

# Directories that are not pmp engines (no src/ core to glob)
set(_EXCLUDED_ENGINE_DIRS adapters fx la tools)

file(GLOB _engine_dirs RELATIVE "${ENGINE_DIR}" "${ENGINE_DIR}/*/")

foreach(_name ${_engine_dirs})
    list(FIND _EXCLUDED_ENGINE_DIRS "${_name}" _excluded)
    if(NOT _excluded EQUAL -1)
        continue()
    endif()

    set(_src_dir "${ENGINE_DIR}/${_name}/src")
    set(_adapter "${ENGINE_DIR}/adapters/${_name}_engine.cpp")

    # Must have both src/ and a matching adapter to be a pmp engine
    if(NOT EXISTS "${_src_dir}" OR NOT EXISTS "${_adapter}")
        continue()
    endif()

    string(TOUPPER "${_name}" _NAME)
    file(GLOB_RECURSE ENGINE_${_NAME}_SOURCES "${_src_dir}/*.cpp")
    list(APPEND ALL_ENGINE_SOURCES ${ENGINE_${_NAME}_SOURCES})

    message(STATUS "ToneWerk Android: discovered pmp engine '${_name}'")
endforeach()

# Apply per-engine compile flags after the target exists.
# Call this macro once after add_library().
macro(apply_engine_flags)
    # la engine: not a pmp engine (no namespace), but its adapter needs
    # the la/ and la/include/ directories which aren't set by any target.
    if(EXISTS "${ENGINE_DIR}/la/la" AND EXISTS "${ENGINE_DIR}/adapters/la_engine.cpp")
        set_source_files_properties(
            "${ENGINE_DIR}/adapters/la_engine.cpp"
            PROPERTIES
                INCLUDE_DIRECTORIES "${ENGINE_DIR}/la;${ENGINE_DIR}/la/include")
    endif()

    file(GLOB _engine_dirs_2 RELATIVE "${ENGINE_DIR}" "${ENGINE_DIR}/*/")
    foreach(_name ${_engine_dirs_2})
        list(FIND _EXCLUDED_ENGINE_DIRS "${_name}" _excluded2)
        if(NOT _excluded2 EQUAL -1)
            continue()
        endif()

        set(_src_dir "${ENGINE_DIR}/${_name}/src")
        set(_adapter "${ENGINE_DIR}/adapters/${_name}_engine.cpp")

        if(NOT EXISTS "${_src_dir}" OR NOT EXISTS "${_adapter}")
            continue()
        endif()

        string(TOUPPER "${_name}" _NAME)

        # Extra include path for engines that have an include/ sibling to src/
        set(_extra_inc "")
        if(EXISTS "${ENGINE_DIR}/${_name}/include")
            set(_extra_inc ";${ENGINE_DIR}/${_name}/include")
        endif()

        set_source_files_properties(
            "${_adapter}"
            ${ENGINE_${_NAME}_SOURCES}
            PROPERTIES
                COMPILE_DEFINITIONS "pmp=pmp_${_name}"
                INCLUDE_DIRECTORIES "${_src_dir}${_extra_inc}")

        # key_voice.cpp refuses fast math — apply to any engine that has it
        set(_kv "${_src_dir}/core/key_voice.cpp")
        if(EXISTS "${_kv}")
            set_source_files_properties("${_kv}"
                PROPERTIES COMPILE_FLAGS "-fno-fast-math")
        endif()
    endforeach()
endmacro()
