# ---------------------------------------------------------------------------
# shell_includes - the architecture test for the contract (shells slice S4).
#
# A shell file may reach the core through CorePort.h only. This script reads
# every shell source and FAILS if one includes the header of a class the core
# owns. Without it the contract is a habit; with it, going around the
# contract breaks `ctest`.
#
# Run by ctest as:  cmake -DROOT=<repo> -P tests/check_shell_includes.cmake
# ---------------------------------------------------------------------------
set(FORBIDDEN
    AppCore.h AppData.h JsonStore.h TrackerService.h
    PomodoroEngine.h PomodoroLink.h AlarmService.h
    AffordabilityService.h CheckInService.h
    SyncService.h SyncClient.h ShareClient.h)

file(GLOB SHELL_FILES
    "${ROOT}/include/Shell.h"  "${ROOT}/src/Shell.cpp"
    "${ROOT}/include/*Shell.h" "${ROOT}/src/*Shell.cpp")
list(REMOVE_DUPLICATES SHELL_FILES)
list(LENGTH SHELL_FILES COUNT)
if(COUNT LESS 10)
    message(FATAL_ERROR "shell_includes: found only ${COUNT} shell files "
                        "under ${ROOT}; expected 10. Is ROOT right?")
endif()

set(BAD "")
foreach(F ${SHELL_FILES})
    file(STRINGS "${F}" LINES REGEX "^[ \t]*#[ \t]*include")
    foreach(H ${FORBIDDEN})
        foreach(L ${LINES})
            if(L MATCHES "[\"<]${H}[\">]")
                string(APPEND BAD "\n  ${F}\n      includes ${H}")
            endif()
        endforeach()
    endforeach()
endforeach()

if(BAD)
    message(FATAL_ERROR "A shell file goes AROUND the contract:${BAD}\n"
        "Shells reach the core through CorePort.h only "
        "(docs/design-addendum-shells.md, SH-4).")
endif()
message(STATUS "shell_includes: ${COUNT} shell files, none goes around CorePort.")
