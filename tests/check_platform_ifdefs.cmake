# ---------------------------------------------------------------------------
# platform_ifdefs - "which platform am I?" is asked in few places (slice S7).
#
# This script reads every file under src/ and include/ and FAILS if a
# PREPROCESSOR line names Q_OS_ANDROID, Q_OS_WASM or __EMSCRIPTEN__ outside
# the short list below. A comment that mentions one is fine; an #if is not.
#
# WHY. A platform #ifdef in a page or a service is a second place that
# decides what a phone gets, and it is invisible to every test that runs on
# a desktop. The shell is chosen once; platform code lives in a leaf shell or
# in that platform's own implementation file.
#
# TO ADD A FILE TO THE LIST is a design decision: write it in
# docs/design-addendum-shells.md (slice S7) first.
#
# Run by ctest as:  cmake -DROOT=<repo> -P tests/check_platform_ifdefs.cmake
# ---------------------------------------------------------------------------
set(ALLOWED
    Shell.cpp              # shell::currentPlatform(), the one question
    AndroidShell.cpp       # a leaf
    IosShell.cpp           # a leaf
    AndroidNotifier.cpp    # one platform's implementation, empty elsewhere
    WebNav.cpp             # the same, for the web
    WebPerf.cpp)           # the same, for the web

file(GLOB FILES "${ROOT}/src/*.cpp" "${ROOT}/src/*.h" "${ROOT}/include/*.h")
list(LENGTH FILES COUNT)
if(COUNT LESS 100)
    message(FATAL_ERROR "platform_ifdefs: found only ${COUNT} files under "
                        "${ROOT}; is ROOT right?")
endif()

set(BAD "")
foreach(F ${FILES})
    get_filename_component(NAME "${F}" NAME)
    list(FIND ALLOWED "${NAME}" AT)
    if(AT GREATER -1)
        continue()
    endif()
    file(STRINGS "${F}" LINES
         REGEX "^[ \t]*#[ \t]*(if|ifdef|ifndef|elif).*(Q_OS_ANDROID|Q_OS_WASM|__EMSCRIPTEN__)")
    foreach(L ${LINES})
        string(APPEND BAD "\n  ${NAME}:  ${L}")
    endforeach()
endforeach()

if(BAD)
    message(FATAL_ERROR "A platform #ifdef outside the allowed files:${BAD}\n"
        "Put platform code in a leaf shell (a hook) or in that platform's own "
        "implementation file (docs/design-addendum-shells.md, slice S7).")
endif()
message(STATUS "platform_ifdefs: ${COUNT} files, no platform #ifdef outside the list.")
