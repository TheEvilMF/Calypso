# Compiles C and C++ with the speed profile in tmrs/pgo-data, when there is one (merged_c.profdata, retrained for the C side
# alone, before merged.profdata). Given to CMake as CMAKE_PROJECT_INCLUDE by build_rust.bat, build_runtime.bat and
# pgo_c.bat. Not in CMAKE_C_FLAGS: CMake tries those on a test program in a folder of its own, where a relative path finds no
# profile and a new build folder could not be configured; a full path has this folder's spaces in it.
#
# A static function stands in the profile under the full path of its file, so only the folder the profile was made in found
# them: in a tree, a release or on a player's PC 2,287 functions (the renderer's, the SPU regions') were built without their
# profile, and no message said so. tools/pgo_names.py cuts the paths in the profile to what lies below the project's folder, and
# the compiler cuts as many folders from its own names.
get_filename_component(_tm_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(_tm_pgo "${_tm_root}/tmrs/pgo-data")
foreach(_f merged_c.profdata merged.profdata)
    if(EXISTS "${_tm_pgo}/${_f}")
        set(_use "${_tm_pgo}/${_f}")
        set(_short "${_tm_pgo}/short_${_f}")
        if("${_use}" IS_NEWER_THAN "${_short}")
            find_program(TM_PYTHON NAMES python python3 HINTS "${_tm_root}/.venv/Scripts" "${_tm_root}/../../../.venv/Scripts" NO_DEFAULT_PATH)
            find_program(TM_PYTHON NAMES python python3)
            execute_process(COMMAND "${TM_PYTHON}" -I "${CMAKE_CURRENT_LIST_DIR}/pgo_names.py" "${_use}" "${_short}" RESULT_VARIABLE _bad OUTPUT_VARIABLE _said ERROR_VARIABLE _said)
            message(STATUS "${_said}")
        endif()
        if(EXISTS "${_short}")
            string(REGEX MATCHALL "/" _n "${_tm_root}/")
            list(LENGTH _n _n)
            set(_use "${_short}")
            add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:SHELL:-mllvm -static-func-strip-dirname-prefix=${_n}>")
        endif()
        add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:-fprofile-use=${_use}>"
            $<$<COMPILE_LANGUAGE:C,CXX>:-Wno-profile-instr-unprofiled>
            $<$<COMPILE_LANGUAGE:C,CXX>:-Wno-profile-instr-out-of-date>
            $<$<COMPILE_LANGUAGE:C,CXX>:-Wno-backend-plugin>)
        message(STATUS "speed profile: ${_use}")
        break()
    endif()
endforeach()
