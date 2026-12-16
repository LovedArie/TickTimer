# ----------------------------------------------------------------------------
# Time & Focus Tracker — build recipe.
#
# CMake in one breath: this file doesn't build anything itself; it DESCRIBES
# the project (which sources form which programs, which libraries they need),
# and CMake generates the actual build system for whatever machine you're on.
# One recipe, every platform — which is why Qt Creator opens this file
# directly as "the project".
#
# LAYOUT (v2): headers in include/, implementations in src/, tests in tests/.
# The include/-plus-src/ split is a common C++ convention. The key line that
# makes it work is target_include_directories(... include) below: it adds
# include/ to the compiler's SEARCH PATH, so every file can simply write
#     #include "AppData.h"
# and the compiler finds it. Before this refactor, includes carried relative
# paths ("../domain/AppData.h") — which welds every file to the folder tree.
# An include directory decouples them: reorganize folders, edit ONE line here.
# ----------------------------------------------------------------------------

cmake_minimum_required(VERSION 3.21)

project(TickTimer VERSION 0.3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)          # the C++ we write to (design decision:
set(CMAKE_CXX_STANDARD_REQUIRED ON) # modern, but nothing newer than needed)

# Finds your installed Qt (any 6.x — built against 6.4 here, your 6.8 kit
# works unchanged). Widgets = the UI module; Test = the QTest framework.
find_package(Qt6 REQUIRED COMPONENTS Widgets Test Network)
# Sound is optional equipment (v19.8): with Qt Multimedia the app plays
# real chimes from resources; without it, Windows' own winmm plays them;
# failing both, it beeps. A missing module must cost sound, never builds.
# Never on Android, even when the kit has it: the module's own list of
# permissions puts CAMERA and RECORD_AUDIO on the app (docs/ANDROID.md).
if(NOT ANDROID)
    find_package(Qt6 QUIET COMPONENTS Multimedia)
endif()

# The sound tier as an INTERFACE library (v19.9.1 — the owner's Windows
# build taught the lesson: Shell.cpp is compiled into THREE targets,
# and hanging winmm on just the app left test_ui.exe with an undefined
# `__imp_PlaySoundW`). An INTERFACE library owns no code; it carries
# usage requirements — link lines, compile definitions — to every target
# that links it. The rule it encodes: a dependency belongs to the SOURCE
# that needs it, so it must travel with that source into every target;
# per-target sprinkling is how one of them gets forgotten.
add_library(ticktimer_sound INTERFACE)
if(Qt6Multimedia_FOUND)
    target_link_libraries(ticktimer_sound INTERFACE Qt6::Multimedia)
    target_compile_definitions(ticktimer_sound INTERFACE TICKTIMER_HAS_MULTIMEDIA)
    message(STATUS "TickTimer sound: QSoundEffect (Qt Multimedia found)")
elseif(WIN32)
    # Tier 2: Windows' own waveform API — always present, no extra DLLs.
    target_link_libraries(ticktimer_sound INTERFACE winmm)
    message(STATUS "TickTimer sound: winmm PlaySound (Qt Multimedia NOT in this kit — chimes still play)")
else()
    message(STATUS "TickTimer sound: system beep only (no Qt Multimedia on a non-Windows platform)")
endif()

# Turns on AUTOMOC and friends: Qt classes with Q_OBJECT need generated
# meta-code (signals/slots machinery); this makes CMake run Qt's moc tool
# automatically. Forgetting this is the #1 "undefined reference to vtable"
# error every Qt beginner meets — now you know the cure before the disease.
qt_standard_project_setup()

# Headers are listed alongside .cpp files ON PURPOSE: AUTOMOC scans the
# target's sources for Q_OBJECT, and headers it never sees it never mocs.
#
# A note on what this flat layout COSTS us: the old folders (domain/,
# storage/, tracking/, ui/) made the architecture visible in the file tree.
# Now the layers live only in these lists and in the include graph. The
# test target below still ENFORCES the layering (domain must build without
# Qt Widgets); the folders merely used to make it visible. Tradeoff, chosen
# deliberately for a simpler tree at this project size.
set(DOMAIN_SOURCES
    include/Activity.h
    include/AppData.h
    include/AssistantVerbs.h
    src/AssistantVerbs.cpp
    include/ProposalScrub.h
    src/ProposalScrub.cpp
    include/Memory.h
    src/Memory.cpp
    include/MemoryStore.h
    src/MemoryStore.cpp
    include/Intake.h
    src/Intake.cpp
    include/Category.h
    include/Event.h
    include/Folder.h
    include/Ids.h
    include/JsonStore.h
    # v31 — the recurring plan, and the pure function that walks it.
    # Header-only, domain-only: they must never include a widget header or
    # test_domain stops linking, which is the architecture test.
    include/Schedule.h
    include/Recurrence.h
    include/ReservedTime.h
    include/TimePad.h
    include/TapGuard.h
    include/ChipFlow.h
    # v31.2 - the three-way merge, pure and domain-only
    include/Merge.h
    # v31.3 - concurrency and column packing, pure and domain-only
    include/DayLayout.h
    include/CalendarZoom.h
    # 31.2.0 - moving and swapping planned blocks, pure and domain-only
    include/BlockMove.h
    include/Segment.h
    include/SpecialDay.h
    include/Task.h
    include/TaskCoverage.h
    include/MissedBlocks.h
    include/Reschedule.h
    include/Affordability.h
    include/NudgePhrasing.h
    include/Mood.h
    include/CheckIn.h
    include/Alarms.h
    include/Touch.h
    include/ReturnPolicy.h
    include/Stats.h
    include/DayBriefing.h
    include/TrackerService.h
    include/AlarmService.h
    src/AlarmService.cpp
    include/PomodoroEngine.h
    include/PomodoroLink.h
    src/PomodoroEngine.cpp
    src/PomodoroLink.cpp
    src/AppData.cpp
    src/JsonStore.cpp
    src/Stats.cpp
    src/DayBriefing.cpp
    src/TrackerService.cpp
    include/NavStack.h     # UX-3: the one Back stack (pure, Core-only)
    src/NavStack.cpp
    include/ShellFeatures.h       # shells SH-5: what each shell offers (header-only)
    # Slice S5 (closes B15): FeatureRegistry.h is a DOMAIN header and its
    # assistantDefault() calls ai::configured(). The provider layer is pure
    # (Core only: QUrl, QJson, QSettings), so it belongs beside its caller.
    # It sat in UI_SOURCES, and a Release build hid the gap by dropping the
    # unused inline - until enabled() gained a caller in test_domain.
    include/LlmProvider.h
    src/LlmProvider.cpp
)

# ---- the core: the app without its window (shells slice S3) ---------------
# AppCore owns the data, the store, the tracker and the services. It may use
# Qt Network (sync, share, nudges) and must NEVER use Qt Widgets: three
# shells share it. `core_without_widgets`, further down, is the proof.
set(CORE_SOURCES
    include/AppCore.h
    src/AppCore.cpp
    include/CorePort.h      # the contract (S4): shells include THIS
    include/CoreAdapter.h
    src/CoreAdapter.cpp
)

set(UI_SOURCES
    include/ActivitiesPage.h
    # v31 — the editor an Activity never had. Header listed beside the .cpp
    # because AUTOMOC only mocs what the target lists (CLAUDE.md).
    include/ActivityDetailDialog.h
    src/ActivityDetailDialog.cpp
    # v31 — the third model/view list, so activities can be dragged
    include/ActivityListModel.h
    src/ActivityListModel.cpp
    include/ActivityRowDelegate.h
    src/ActivityRowDelegate.cpp
    include/AgendaWidget.h
    # v31 — CategoryTree's twin for flat lists: a drag becomes a domain
    # intent, and the domain does the moving.
    include/ReorderListView.h
    src/ReorderListView.cpp
    include/DueDateDialog.h
    include/EventDialog.h
    include/BlockSheet.h
    include/BlockMoreScreen.h
    include/Sheets.h
    include/GlancePanel.h
    include/Shell.h
    include/ShellKind.h
    include/RoundTile.h    # AP-1: rounded corners from a cached tile (AgendaWidget)
    include/PickActivityDialog.h
    include/ChoiceList.h
    include/PlannerPage.h
    include/PomodoroPage.h
    include/PomodoroMiniWindow.h
    src/PomodoroMiniWindow.cpp
    include/NotificationToast.h
    src/NotificationToast.cpp
    # 31.2.0 - the corner Undo bar, deliberately NOT a NotificationToast
    include/UndoBar.h
    src/UndoBar.cpp
    # 31.2.0 (B8) - the wheel must not edit a control it merely hovers over
    include/WheelGuard.h
    src/WheelGuard.cpp
    # EM-5 - one "from when to when" control for every dialog that asks it
    include/TimeRangeEdit.h
    src/TimeRangeEdit.cpp
    # Reserved time: the form, and the sheet a tap on the shading opens
    include/ReservedTimeDialog.h
    src/ReservedTimeDialog.cpp
    include/ProbeOverlay.h
    src/ProbeOverlay.cpp
    # v30.6 — how the app SPEAKS, as an interface plus one implementation
    # per platform. WHICH one is a shell's answer since slice S7:
    # Shell::makeNotifier(), overridden in AndroidShell.cpp.
    include/Notifier.h
    include/DesktopNotifier.h
    src/DesktopNotifier.cpp
    include/AndroidNotifier.h
    src/AndroidNotifier.cpp
    include/Affordability.h
    include/AffordabilityService.h
    src/AffordabilityService.cpp
    include/DebugPanel.h
    src/DebugPanel.cpp
    include/ProposalCard.h
    src/ProposalCard.cpp
    include/NudgePhrasing.h
    include/Mood.h
    include/CheckIn.h
    include/CheckInService.h
    src/CheckInService.cpp
    include/NudgeClient.h
    src/NudgeClient.cpp
    include/ReviewWidgets.h
    include/SpecialDaysPage.h
    include/TaskDetailDialog.h
    include/TaskDetailForm.h
    include/TaskDetailPanel.h
    include/QuickAddParser.h
    include/LlmQuickAdd.h
    include/LlmQuickAddClient.h
    include/ChatSession.h
    include/ChatClient.h
    include/ChatPage.h
    include/QuickAddPreview.h
    include/QuickCaptureOverlay.h
    include/TaskSnapshotModel.h
    include/CategoryTaskModel.h
    include/CategoryTaskDelegate.h
    include/TaskListModel.h
    include/TaskFilterProxy.h
    include/TaskCardDelegate.h
    include/UpcomingPage.h
    include/CalendarPinch.h
    include/HoldGesture.h
    include/WeekAgendaView.h
    include/Theme.h
    include/Widgets.h
    include/Responsive.h
    include/ResponsiveWatcher.h
    src/ResponsiveWatcher.cpp
    src/ActivitiesPage.cpp
    src/AgendaWidget.cpp
    src/DueDateDialog.cpp
    src/EventDialog.cpp
    src/GlancePanel.cpp
    include/NeedsBlockCard.h
    src/NeedsBlockCard.cpp
    include/SlidePanel.h
    src/SlidePanel.cpp
    src/Shell.cpp
    src/RoundTile.cpp
    src/BlockSheet.cpp
    src/BlockMoreScreen.cpp
    src/Sheets.cpp
    src/PickActivityDialog.cpp
    src/ChoiceList.cpp
    src/PlannerPage.cpp
    src/PomodoroPage.cpp
    src/ReviewWidgets.cpp
    src/SpecialDaysPage.cpp
    src/TaskDetailDialog.cpp
    src/TaskDetailForm.cpp
    src/TaskDetailPanel.cpp
    src/QuickAddParser.cpp
    src/LlmQuickAdd.cpp
    src/IntakeExtract.cpp
    src/LlmQuickAddClient.cpp
    include/IntakeClient.h
    src/IntakeClient.cpp
    src/ChatSession.cpp
    src/ChatClient.cpp
    src/ChatPage.cpp
    src/QuickCaptureOverlay.cpp
    src/TaskSnapshotModel.cpp
    src/CategoryTaskModel.cpp
    src/CategoryTaskDelegate.cpp
    src/TaskListModel.cpp
    src/TaskFilterProxy.cpp
    src/TaskCardDelegate.cpp
    src/UpcomingPage.cpp
    src/CalendarPinch.cpp
    src/HoldGesture.cpp
    src/WeekAgendaView.cpp
    include/SessionStore.h
    src/SessionStore.cpp
    src/AuthClient.cpp
    src/LoginDialog.cpp
    src/SyncClient.cpp
    src/SyncService.cpp
    src/SyncDialog.cpp
    src/ShareClient.cpp
    src/SharingDialog.cpp
    src/CompareDialog.cpp
    include/Prefs.h
    include/SettingsDialog.h
    src/SettingsDialog.cpp
    include/SettingsPages.h
    src/SettingsPages.cpp
    include/CatchUpCard.h
    src/CatchUpCard.cpp
    src/UpdateClient.cpp
    src/UpdateBanner.cpp
    src/ArchivePage.cpp
    include/AuthClient.h
    include/LoginDialog.h
    include/SyncClient.h
    include/SyncService.h
    include/SyncDialog.h
    include/ShareClient.h
    include/SharingDialog.h
    include/CompareDialog.h
    include/Compare.h
    include/UpdateClient.h
    include/UpdateBanner.h
    include/ArchivePage.h
    include/Version.h
    include/WebNav.h       # UX-3: the web build's popstate door onto NavStack
    src/WebNav.cpp
    include/WebPerf.h      # UX-11: startup marks + paint counter for the ?probe HUD
    src/WebPerf.cpp
    include/FeatureRegistry.h     # UX-1: the Features registry (header-only, like Prefs.h)
    include/NowCard.h      # UX-4: the live block, one button
    src/NowCard.cpp
    include/TrackingPill.h # UX-4: the running tracker on every page
    src/TrackingPill.cpp
)

# ---- the leaf shells: each build compiles only its own (shells slice S8) ---
# UI_SOURCES above holds what every window needs (Shell itself, the pages).
# The LEAVES are listed here, apart, so that an APK carries no desktop rail
# and the desktop app carries no phone tab bar.
set(SHELL_DESKTOP_SOURCES include/DesktopShell.h src/DesktopShell.cpp)
set(SHELL_PHONE_SOURCES   include/PhoneShell.h   src/PhoneShell.cpp
                          include/MobileNavBar.h src/MobileNavBar.cpp)
set(SHELL_IOS_SOURCES     include/IosShell.h     src/IosShell.cpp
                          include/IosTabBar.h    src/IosTabBar.cpp) # IS-1: the iPhone's own tab bar
set(SHELL_ANDROID_SOURCES include/AndroidShell.h src/AndroidShell.cpp)

# WHICH leaves the APP target gets. One setting, a list of shell names:
#     desktop   ios   android        (or the single word: all)
# The default follows the platform. The web gets two because a laptop
# browser and an iPhone open the same URL.
#     cmake -B build -DTICKTIMER_SHELLS=all     # the phone layout in the
#                                               # desktop app, for a look
if(ANDROID)
    set(_ticktimer_default_shells "android")
elseif(EMSCRIPTEN)
    set(_ticktimer_default_shells "desktop;ios")
else()
    set(_ticktimer_default_shells "desktop")
endif()
set(TICKTIMER_SHELLS "${_ticktimer_default_shells}" CACHE STRING
    "Leaf shells compiled into the app: a list of desktop, ios, android; or all")

# ticktimer_use_shells(<target> <shell>...)
# Adds the named leaves' sources to a target and tells its code which exist
# (TICKTIMER_HAS_<NAME>_SHELL). Shell.cpp reads those in shell::make() and
# shell::available(), and nowhere else. PhoneShell rides along with either
# phone leaf. A word it does not know stops the configure: a typo here
# would otherwise ship an app with a shell missing.
function(ticktimer_use_shells target)
    set(shells ${ARGN})
    if("all" IN_LIST shells)
        set(shells desktop ios android)
    endif()
    if(NOT shells)
        message(FATAL_ERROR "TICKTIMER_SHELLS is empty: ${target} would have no window.")
    endif()
    set(phone FALSE)
    foreach(s ${shells})
        if(s STREQUAL "desktop")
            target_sources(${target} PRIVATE ${SHELL_DESKTOP_SOURCES})
            target_compile_definitions(${target} PRIVATE TICKTIMER_HAS_DESKTOP_SHELL)
        elseif(s STREQUAL "ios")
            target_sources(${target} PRIVATE ${SHELL_IOS_SOURCES})
            target_compile_definitions(${target} PRIVATE TICKTIMER_HAS_IOS_SHELL)
            set(phone TRUE)
        elseif(s STREQUAL "android")
            target_sources(${target} PRIVATE ${SHELL_ANDROID_SOURCES})
            target_compile_definitions(${target} PRIVATE TICKTIMER_HAS_ANDROID_SHELL)
            set(phone TRUE)
        else()
            message(FATAL_ERROR "TICKTIMER_SHELLS: unknown shell '${s}'. "
                                "Use desktop, ios, android, or all.")
        endif()
    endforeach()
    if(phone)
        target_sources(${target} PRIVATE ${SHELL_PHONE_SOURCES})
    endif()
endfunction()

qt_add_executable(ticktimer
    ${DOMAIN_SOURCES}
    ${CORE_SOURCES}
    ${UI_SOURCES}
    src/main.cpp
    # WIN32-only: the .rc compiles to the embedded icon + version metadata.
    # A list variable that's empty everywhere else, so this one line serves
    # all platforms — the app builds identically on Linux/macOS, just
    # without a Windows icon resource they wouldn't use anyway.
    $<$<PLATFORM_ID:Windows>:${CMAKE_SOURCE_DIR}/installer/ticktimer.rc>
)

# THE line of this refactor: include/ joins the compiler's header search
# path for this target. PRIVATE = "for building this target only" (nobody
# links against an app, so nothing needs to inherit the path).
target_include_directories(ticktimer PRIVATE include)
ticktimer_use_shells(ticktimer ${TICKTIMER_SHELLS}) # this build's leaves (S8)

target_link_libraries(ticktimer PRIVATE Qt6::Widgets Qt6::Network)
target_link_libraries(ticktimer PRIVATE ticktimer_sound)
# The chime WAVs ride inside the binary as Qt resources — nothing to
# copy beside the .exe, nothing for the installer to forget.
qt_add_resources(ticktimer "sounds" PREFIX "/sounds" BASE resources FILES
    resources/notify_phase.wav
    resources/notify_block.wav
)

# On Windows this hides the console window behind the GUI; harmless elsewhere.
set_target_properties(ticktimer PROPERTIES WIN32_EXECUTABLE ON)

# ---- the app version, read ONCE from the header that owns it (v30.3) --------
#
# Android's two version properties used to be hand-typed literals down in the
# if(ANDROID) block, and they had drifted to "14" while the app said 30.2.1 — a
# THIRD version seam, unpinned by any test, sixteen major versions stale.
#
# installerVersionMatchesTheHeader() pins the Inno one because Inno genuinely
# cannot read a C header. CMake can, so the better fix here is not a test but
# NO SEAM: nothing to keep in sync means nothing that can drift. Bump
# include/Version.h and Android follows, silently and always.
#
# Parsed HERE, outside any platform branch, on purpose: a regex that stopped
# matching would otherwise lie in wait until whoever next built for a phone.
# Out here it fails on the very next configure, on any machine.
file(READ "${CMAKE_SOURCE_DIR}/include/Version.h" _ticktimer_version_h)

# ...and tell CMake that this build DEPENDS on that file (v30.8). file(READ)
# happens at CONFIGURE time and leaves no trace in the build graph, so without
# this line `cmake --build` after a version bump re-links the same C++ against
# the OLD version name and stamps a stale APK — which is exactly what happened
# on the 30.8.0 build: Version.h said 30.8.0, the APK said 30.7.0, and nothing
# anywhere was wrong except that CMake was never asked again.
#
# It is worse than a wrong label, because Android's versionCode is monotonic:
# ship 300800 and then a stale 300700, and the phone refuses the downgrade with
# an error that names neither file. The claim three paragraphs up — "bump
# include/Version.h and Android follows, silently and always" — is only true
# with this line under it.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${CMAKE_SOURCE_DIR}/include/Version.h")
foreach(_part MAJOR MINOR PATCH)
    string(REGEX MATCH
           "#define[ \t]+TICKTIMER_VERSION_${_part}[ \t]+([0-9]+)"
           _matched "${_ticktimer_version_h}")
    if(NOT _matched)
        # Fail LOUDLY. A regex that quietly matched nothing would ship an APK
        # versioned 0.0.0 — which Android installs happily over a real one and
        # then refuses to upgrade, because versionCode may never go backwards.
        message(FATAL_ERROR
                "Could not read TICKTIMER_VERSION_${_part} from "
                "include/Version.h — every version stamped by this build "
                "would be wrong.")
    endif()
    set(_v_${_part} "${CMAKE_MATCH_1}")
endforeach()

# versionCode is Android's monotonic "is this an upgrade?" INTEGER. Nobody sees
# it; it only has to increase. major*10000 + minor*100 + patch keeps that true
# for any minor/patch under 100, and still reads back as the real version when
# somebody squints at it: 30.2.1 -> 300201.
math(EXPR _ticktimer_version_code
     "${_v_MAJOR} * 10000 + ${_v_MINOR} * 100 + ${_v_PATCH}")
set(_ticktimer_version_name "${_v_MAJOR}.${_v_MINOR}.${_v_PATCH}")
message(STATUS "TickTimer version ${_ticktimer_version_name} "
               "(Android versionCode ${_ticktimer_version_code})")


# ---- WebAssembly: persistent storage (v30.4) ---------------------------------
# Qt points QStandardPaths at /home/web_user in a browser, but mounts NOTHING
# there — Emscripten's default filesystem is MEMFS, which lives in RAM and dies
# with the tab. Built without this flag the app looks perfectly fine and forgets
# your entire planner on every reload, which is the worst kind of working.
#
# -lidbfs.js links Emscripten's IndexedDB-backed filesystem. Mounting it and
# syncing it is the shell page's job (web/index.html) because the mount has to
# happen before main() runs and the populate is asynchronous; this flag only
# makes IDBFS exist to be mounted.
if(EMSCRIPTEN)
    target_link_options(ticktimer PRIVATE -lidbfs.js)

    # -sFORCE_FILESYSTEM makes Emscripten export the filesystem machinery to
    # JavaScript instead of tree-shaking it away. Without it the shell page
    # can mount nothing: `addRunDependency` in particular is not exported, and
    # the module ABORTS the moment the page calls it — before Qt starts, with
    # no message worth reading unless assertions are on.
    #
    # That is exactly how this was found: a bare "Aborted()." in Release, and
    # then, with the option below, a sentence naming the missing export and
    # suggesting this very flag.
    #
    # addRunDependency is not optional here. It is what holds startup open
    # until IndexedDB has been read into the filesystem; without it Qt starts
    # against an empty directory, loads a blank planner, and saves it over the
    # real one.
    target_link_options(ticktimer PRIVATE -sFORCE_FILESYSTEM=1)

    # -sASSERTIONS turns Emscripten's "Aborted(). Build with -sASSERTIONS for
    # more info." into a sentence naming what actually failed. Off by default
    # because it costs size and speed in a shipped build; an OPTION rather
    # than a line somebody comments in and out, because the next person to
    # meet a bare Aborted() should find a switch, not a suggestion.
    #     tools\build-wasm.bat  (normal)
    #     cmake -B build-wasm -DTICKTIMER_WASM_ASSERTIONS=ON   (diagnosing)
    option(TICKTIMER_WASM_ASSERTIONS
           "Build the WebAssembly app with Emscripten assertions" OFF)
    if(TICKTIMER_WASM_ASSERTIONS)
        target_link_options(ticktimer PRIVATE -sASSERTIONS=1)
        message(STATUS "TickTimer WASM: assertions ON (diagnostic build)")
    endif()

    # Export ENV so the shell page can set an environment variable before
    # main() runs. Emscripten builds the module as a closure and exports only
    # what it is asked to; ENV is not exported by default.
    #
    # WHY WE NEED ONE. Every diagnostic switch in this project is an
    # environment variable — TICKTIMER_PROBE, TICKTIMER_COMPACT,
    # TICKTIMER_AI_DOWN — because on a desktop or over adb you can set one.
    # A browser tab has no environment and no shell, so `?probe` in the URL
    # is the only surface a person holding a phone can reach. Exporting ENV
    # lets that URL set the SAME variable the other two platforms set, which
    # keeps one mechanism rather than growing a web-only second way to ask.
    # web/index.html then passes it through qtloader's `qt.environment`.
    #
    # THE PROPERTY, NOT -sEXPORTED_RUNTIME_METHODS. The obvious spelling,
    #     target_link_options(ticktimer PRIVATE -sEXPORTED_RUNTIME_METHODS=ENV)
    # builds and silently does nothing. That option REPLACES the list rather
    # than adding to it, and Qt appends its own
    # (UTF16ToString, stringToUTF16, JSEvents, specialHTMLTargets, FS,
    # callMain) after ours, so the last one wins and ENV is dropped. Matching
    # Qt's list by hand would work until the day Qt changes it, and then break
    # something unrelated. This property is Qt's own append-instead-of-replace
    # seam — it is the fix qtloader.js names in the error it throws when
    # `qt.environment` is used without it.
    set_target_properties(ticktimer PROPERTIES
                          QT_WASM_EXTRA_EXPORTED_METHODS "ENV")
endif()
# ---- Android packaging ---------------------------------------------------------
# qt_add_executable above is what makes this possible at all: on an Android
# kit it builds the app as a shared library and hands it to Qt's
# androiddeployqt, which wraps it in a Gradle project and produces the APK.
# Qt Creator drives that pipeline when you press Run on an Android kit —
# these properties are just the facts stamped into the package.
if(ANDROID)
    set_target_properties(ticktimer PROPERTIES
        # Reverse-DNS id Android uses to tell apps apart; installing a build
        # with a DIFFERENT package name creates a second app (and a second,
        # empty data folder) instead of updating the first. Pick once, keep.
        QT_ANDROID_PACKAGE_NAME    "org.ticktimer.app"
        # Both DERIVED from include/Version.h above (v30.3) — never typed
        # here, so they cannot drift from the app's own idea of its version
        # the way they had by sixteen major versions.
        QT_ANDROID_VERSION_CODE    ${_ticktimer_version_code}
        QT_ANDROID_VERSION_NAME    "${_ticktimer_version_name}"
        # Android 9 (API 28) and newer — old enough for any phone you own,
        # new enough that Qt 6 doesn't have to carry compatibility shims.
        QT_ANDROID_MIN_SDK_VERSION "28"
        # ...and the OTHER end of that range, pinned in v30.6 after the
        # installed APK was found reporting targetSdk 36 while this file
        # said nothing about it. Unset, the property takes Qt's own default
        # (Qt6AndroidGradleHelpers.cmake), so the app was silently opted in
        # to every behaviour change of an Android version nobody here had
        # tested against — and would move again on the next Qt upgrade.
        # targetSdk is a DECLARATION that the app was written for that
        # platform's rules; it should be raised deliberately, after a run on
        # a real phone, never inherited.
        #
        # 34, NOT 35, and this is a design decision rather than caution
        # (v30.7). Android 15 forces EDGE-TO-EDGE on any app targeting 35 or
        # higher: the app is handed the whole panel and becomes responsible
        # for insetting itself out from under a 26dp status bar and a 48dp
        # gesture bar. Every layout in this codebase assumes an already-inset
        # window, so what that produced on the phone was content quietly
        # underneath the system chrome — "Delete this block" behind the
        # gesture pill, and the quick-capture sheet under the clock (the
        # bug §3.50 could only work around, because Qt Widgets has no
        # safe-area API to ask and Qt's own SafeArea support is documented
        # as returning zero on Android until the first resize event).
        #
        # Targeting 34 opts out: Android insets the window for us and the
        # layouts are correct exactly as written. The cost is that Google
        # removes this opt-out for apps targeting 36 — which never binds
        # here, because those deadlines belong to the Play Store and this
        # app is sideloaded to a handful of known people (docs/ANDROID.md).
        # Raise it the day someone builds real inset handling, not before.
        QT_ANDROID_TARGET_SDK_VERSION "34"
        # v30.6 — our own AndroidManifest.xml and the Java that backs the
        # notification alarms. Qt overlays this directory onto the generated
        # Gradle project, so `android/src/**.java` is compiled with no
        # further declaration here. See android/AndroidManifest.xml for the
        # rule about keeping its %%INSERT_...%% tokens intact.
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
    )

    # ---- OpenSSL, which Qt for Android does NOT ship ---------------------
    #
    # THE BUG THIS PREVENTS, because it cost an evening and looked like four
    # different problems: Qt packages its TLS BACKEND plugin
    # (libplugins_tls_qopensslbackend) automatically, but not the OpenSSL
    # libraries that plugin exists to call. The resulting APK builds clean,
    # installs, launches, renders, and talks plain HTTP perfectly — and every
    # https:// request fails before it gets an HTTP status code, which the
    # client can only report as "Can't reach the server. Is it running, and is
    # the address correct?" Both of which are true and neither of which is the
    # problem. The server was fine; the phone had no TLS at all.
    #
    # WHY THIS HARD-FAILS INSTEAD OF WARNING. A warning scrolls past in a
    # Gradle build and the punishment arrives days later on somebody else's
    # phone, wearing a network error's clothes. The whole deployment is HTTPS
    # (docs/SERVER.md: Caddy terminates TLS, and the WebAssembly client
    # REQUIRES it), so an Android build without OpenSSL is not a degraded
    # build, it is a broken one. Refusing to configure is the cheapest place
    # to say so.
    #
    # Get the libraries with Qt Creator's Preferences → Devices → Android →
    # "Download OpenSSL", or clone https://github.com/KDAB/android_openssl.
    # Point at them explicitly with -DTICKTIMER_ANDROID_OPENSSL=<path> when
    # they live somewhere the guesses below do not cover.
    set(TICKTIMER_ANDROID_OPENSSL "" CACHE PATH
        "Path to the android_openssl checkout (contains android_openssl.cmake)")

    if(NOT TICKTIMER_ANDROID_OPENSSL)
        foreach(_guess
                "$ENV{ANDROID_SDK_ROOT}/android_openssl"
                "$ENV{ANDROID_HOME}/android_openssl"
                "$ENV{LOCALAPPDATA}/Android/Sdk/android_openssl"
                "$ENV{HOME}/Android/Sdk/android_openssl")
            if(EXISTS "${_guess}/android_openssl.cmake")
                set(TICKTIMER_ANDROID_OPENSSL "${_guess}")
                break()
            endif()
        endforeach()
    endif()

    if(NOT EXISTS "${TICKTIMER_ANDROID_OPENSSL}/android_openssl.cmake")
        message(FATAL_ERROR
            "Android build needs OpenSSL, and it was not found.\n"
            "Qt ships the TLS backend plugin but NOT OpenSSL itself, so "
            "without this the APK builds and installs and then cannot make a "
            "single https:// request — it fails as a network error, which is "
            "a lie about where the problem is.\n"
            "Fix: Qt Creator → Preferences → Devices → Android → Download "
            "OpenSSL, or clone https://github.com/KDAB/android_openssl, then "
            "re-configure with -DTICKTIMER_ANDROID_OPENSSL=<that path>.")
    endif()

    include("${TICKTIMER_ANDROID_OPENSSL}/android_openssl.cmake")
    add_android_openssl_libraries(ticktimer)
    message(STATUS "Android OpenSSL: ${TICKTIMER_ANDROID_OPENSSL}")
endif()

# ---- tests -------------------------------------------------------------------
# The test binary compiles the domain/storage/tracking sources DIRECTLY and
# links only QtCore/Gui/Test — no Widgets. That this even builds is the
# architecture test nobody has to write: the day a domain file #includes a
# widget header, this target breaks and the layering violation is caught.
#
# Tests, dev tools and THE SERVER are DESKTOP-ONLY. On Android every
# executable is its own app, so a phone configure would try to package each
# test as an APK. On WebAssembly (v30.3.1) every executable is its own web
# PAGE, and the server is worse than pointless there — a browser tab cannot
# listen on a TCP port, and QTcpServer does not exist in that build at all.
#
# The domain they test is identical on every platform, so desktop-green is the
# proof — nothing is lost by fencing them off.
#
# Named rather than repeated: three platforms now, and "not Android" had
# already stopped meaning "desktop" the moment a second non-desktop target
# existed.
if(NOT ANDROID AND NOT EMSCRIPTEN)
    set(TICKTIMER_DESKTOP TRUE)
else()
    set(TICKTIMER_DESKTOP FALSE)
endif()

if(TICKTIMER_DESKTOP)

enable_testing()

# ---- the architecture test for the core (shells slice S3) -----------------
# Compiles AppCore.cpp with Qt Core, Gui and Network on the include path and
# NOT Qt Widgets. The day AppCore, or any header it includes, reaches for a
# widget, this target stops compiling. It is the same idea as test_domain
# linking without Widgets, one layer up. An OBJECT library: nothing links it,
# so it costs one compile and proves one thing.
qt_add_library(core_without_widgets OBJECT ${CORE_SOURCES})
target_include_directories(core_without_widgets PRIVATE include)
target_link_libraries(core_without_widgets PRIVATE
    Qt6::Core Qt6::Gui Qt6::Network)

qt_add_executable(test_domain
    ${DOMAIN_SOURCES}
    tests/test_domain.cpp
)
target_include_directories(test_domain PRIVATE include)
target_link_libraries(test_domain PRIVATE Qt6::Core Qt6::Gui Qt6::Test)
# installerVersionMatchesTheHeader() reads the .iss and compares its
# AppVersion to Version.h. A test binary has no reliable idea where the
# source tree is — it may be run from build-release/, from ctest, or from
# a deploy folder — so the path is baked in at configure time rather than
# guessed from argv[0] or the working directory.
# ...and the same trick for the same reason (v30.6): androidManifestKeeps
# TheVersionTokens() reads our hand-written manifest and checks that the
# placeholders androiddeployqt substitutes are still in it. A hand-written
# manifest is precisely where a FOURTH version seam would start drifting,
# and this repo has already paid for the third one.
target_compile_definitions(test_domain PRIVATE
    TICKTIMER_ISS_PATH="${CMAKE_CURRENT_SOURCE_DIR}/installer/ticktimer.iss"
    TICKTIMER_MANIFEST_PATH="${CMAKE_CURRENT_SOURCE_DIR}/android/AndroidManifest.xml")

add_test(NAME domain COMMAND test_domain)

# The model/view suite: unit-tests TaskListModel + TaskFilterProxy directly,
# through the QAbstractItemModel interface (rowCount / data / roles / filter /
# sort) — no widgets, so it links like the domain suite (Gui for QColor only).
# The DELEGATE, being paint code, is exercised by test_ui driving the real page;
# this suite proves the data side that a delegate merely renders.
qt_add_executable(test_taskmodel
    ${DOMAIN_SOURCES}
    include/TaskSnapshotModel.h
    include/CategoryTaskModel.h
    include/TaskListModel.h
    include/TaskFilterProxy.h
    src/TaskSnapshotModel.cpp
    src/CategoryTaskModel.cpp
    src/TaskListModel.cpp
    src/TaskFilterProxy.cpp
    tests/test_taskmodel.cpp
)
target_include_directories(test_taskmodel PRIVATE include)
target_link_libraries(test_taskmodel PRIVATE Qt6::Core Qt6::Gui Qt6::Test)

add_test(NAME taskmodel COMMAND test_taskmodel)

# The quick-add parser suite: a PURE function, so the leanest target in the
# project — parser + tests, Core/Test only. No domain, no widgets, no Gui.
# This is what "parse is a pure function" buys: microsecond tests, zero setup.
qt_add_executable(test_nlp
    include/QuickAddParser.h
    include/LlmProvider.h
    include/LlmQuickAdd.h
    src/QuickAddParser.cpp
    # v24: the provider layer joins this target rather than starting its own.
    # It is pure (QUrl/QJson/QSettings, no QNetworkAccessManager), so it earns
    # a seat in the Core-only suite — which is the whole argument for having
    # written it as free functions over a value instead of a network class.
    src/LlmProvider.cpp
    src/LlmQuickAdd.cpp
    # v25: chat:: is pure too — a transcript, a budget and a prompt, no
    # sockets — so the conversation layer is asserted here, offline, in
    # microseconds. Note what is NOT here: brief::, which reads AppData and
    # therefore belongs to test_domain. Two pure AI layers, two suites,
    # neither able to drag the other's dependencies in.
    include/ChatSession.h
    src/ChatSession.cpp
    # v29.1: intake's extraction half is pure too (values in, JSON out —
    # the prompt takes the area NAME, not AppData, precisely so it can sit
    # here). Its domain-reading brain stays in Intake.cpp / test_domain.
    include/Intake.h
    src/IntakeExtract.cpp
    # v30.0: memory:: earns a seat by the same argument chat:: did — a string
    # in and values out, no AppData, no clock, no socket. Note what is NOT
    # here: MemoryStore, which knows QStandardPaths and QSaveFile. The split
    # between the two files is exactly what lets the prompt band be asserted
    # in this Core-only suite without dragging the disk in behind it.
    include/Memory.h
    src/Memory.cpp
    # v30.5 — the layout size class. Header-only with NO Qt includes at all,
    # which is precisely why it belongs in the Core-only suite: a layout
    # judgement that compiles without Gui or Widgets cannot have learned
    # anything about widgets. Same admission rule as LlmProvider above.
    include/Responsive.h
    # v30.7 — the touch-target standard, admitted on exactly the same rule:
    # plain ints and a bool, no screen and no QApplication, so Android's
    # minimums are pinned in the suite that cannot accidentally learn about
    # widgets.
    include/Touch.h
    tests/test_nlp.cpp
)
target_include_directories(test_nlp PRIVATE include)
target_link_libraries(test_nlp PRIVATE Qt6::Core Qt6::Test)

add_test(NAME nlp COMMAND test_nlp)
set_tests_properties(taskmodel PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The UI regression suite: real widgets, driven headlessly on the
# "offscreen" platform (same trick as the screenshot tool). It exists for
# bugs the domain suite CANNOT see — widget lifetime, signal re-entrancy,
# event-loop ordering. Its first test is the add-a-task crash: the bug's
# tombstone, guaranteed to resurrect the failure if the fix is ever undone.
qt_add_executable(test_ui
    ${DOMAIN_SOURCES}
    ${CORE_SOURCES}
    ${UI_SOURCES}
    tests/FakeCore.h   # listed so AUTOMOC sees its Q_OBJECT (slice S4)
    tests/test_ui.cpp
)
target_include_directories(test_ui PRIVATE include)
ticktimer_use_shells(test_ui all) # the suite builds every leaf by name (S8)
target_link_libraries(test_ui PRIVATE Qt6::Widgets Qt6::Test Qt6::Network
                                      ticktimer_sound)
# (No sound RESOURCES here on purpose: the tests never reach the chime
# code — setupNotifications bails on the headless tray guard — and if a
# desktop run ever did, empty resource bytes fall back to the beep.)

# The "offscreen" platform plugin brings no fonts of its own, and on a machine
# with no fontconfig it substitutes a fallback far wider than any real UI font.
# The cost is not cosmetic — it is that WIDTHS BECOME UNASSERTABLE. Measured on
# this project: the layout probe reports a 1051px window minimum where the real
# one is 522. Pointing Qt at the OS font directory brings the headless numbers
# within ~1% of a native run (528 vs 522), which is the whole reason the phone
# width budget in test_ui can be a test at all instead of a manual probe.
#
# Note QT_QPA_FONTDIR REPLACES the font source rather than adding to it, so a
# wrong path here is worse than no path. everyPageFitsAPhoneScreen() therefore
# measures a known string before trusting it, and says so when it looks wrong.
if(WIN32)
    set(TICKTIMER_TEST_FONTDIR "$ENV{SystemRoot}/Fonts")
elseif(APPLE)
    set(TICKTIMER_TEST_FONTDIR "/System/Library/Fonts")
else()
    set(TICKTIMER_TEST_FONTDIR "/usr/share/fonts")
endif()

add_test(NAME ui COMMAND test_ui)

# The contract's architecture test (shells slice S4): no shell file includes
# the header of a class the core owns. A script, not a binary - see the file.
add_test(NAME shell_includes
    COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_SOURCE_DIR}
            -P ${CMAKE_SOURCE_DIR}/tests/check_shell_includes.cmake)
# Slice S7: a platform #ifdef lives in a leaf shell or in that platform's own
# implementation file, nowhere else. Also a script.
add_test(NAME platform_ifdefs
    COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_SOURCE_DIR}
            -P ${CMAKE_SOURCE_DIR}/tests/check_platform_ifdefs.cmake)
# ENVIRONMENT is a CMake list, so the ";" separates two VAR=VALUE entries.
set_tests_properties(ui PROPERTIES ENVIRONMENT
    "QT_QPA_PLATFORM=offscreen;QT_QPA_FONTDIR=${TICKTIMER_TEST_FONTDIR}")

# ---- optional developer tools --------------------------------------------------
# Off by default so a normal build stays lean. `option()` declares a switch
# settable from the command line: cmake -B build -DBUILD_TOOLS=ON
# The tool reuses the app's own sources — same window, same theme — so the
# screenshot can never drift from what users actually see.
option(BUILD_TOOLS "Build developer tools (README screenshot generator)" OFF)
if(BUILD_TOOLS)
    qt_add_executable(screenshot-tool
        ${DOMAIN_SOURCES}
        ${CORE_SOURCES}
    ${UI_SOURCES}
        tools/screenshot.cpp
    )
    target_include_directories(screenshot-tool PRIVATE include)
    ticktimer_use_shells(screenshot-tool all) # it draws every shell (S8)
    target_link_libraries(screenshot-tool PRIVATE Qt6::Widgets Qt6::Network
                                                  ticktimer_sound)
endif()

# ---- auth: shared account/hashing code, the server, and its tests ----------
# Desktop-only (a phone doesn't host the server; the client TALKS to one).
# AccountStore + PasswordHash are compiled once into a small static library so
# the server AND the account tests link the exact same code — no risk of the
# test verifying a different build than production runs.
add_library(ticktimer_auth STATIC
    src/AccountStore.cpp
    src/PlannerStore.cpp
    src/ShareStore.cpp
    # v30.2 — remembered devices. Lives in server/ because only the server
    # has one, but joins the LIBRARY so test_auth links the same build the
    # server runs, which is this library's whole reason to exist.
    server/DeviceStore.cpp
)
target_include_directories(ticktimer_auth PUBLIC include server)
target_link_libraries(ticktimer_auth PUBLIC Qt6::Core)

qt_add_executable(ticktimer-server
    server/AuthServer.cpp
    server/server_main.cpp
    $<$<PLATFORM_ID:Windows>:${CMAKE_SOURCE_DIR}/installer/ticktimer-server.rc>
)
target_include_directories(ticktimer-server PRIVATE include server)
# Network, not Widgets: a headless service. QCoreApplication + QTcpServer.
target_link_libraries(ticktimer-server PRIVATE ticktimer_auth Qt6::Network)

qt_add_executable(test_auth
    ${DOMAIN_SOURCES}
    tests/test_auth.cpp
)
target_include_directories(test_auth PRIVATE include)
target_link_libraries(test_auth PRIVATE ticktimer_auth Qt6::Test Qt6::Gui)
add_test(NAME auth COMMAND test_auth)
# Headless environments (CI, ctest on a server) have no display; the suite
# links Qt6::Gui, whose default platform plugin (xcb) aborts without one.
# "offscreen" renders nowhere — exactly right for tests. Same property the
# ui suite has carried since it was born; auth needed it too the first time
# plain `ctest` ran on a machine with no display attached.
set_tests_properties(auth PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# End-to-end: spawns the REAL ticktimer-server, drives the REAL AuthClient
# against it over a real socket. Proves the whole loop (client → HTTP → server
# → store → response) not just the pieces. Kept separate from the fast unit
# tests because it needs the server binary and a live port.
qt_add_executable(test_login_live
    ${DOMAIN_SOURCES}
    include/AuthClient.h
    include/SyncClient.h
    include/SyncService.h
    include/ShareClient.h
    include/UpdateClient.h
    include/SessionStore.h
    src/SessionStore.cpp
    src/AuthClient.cpp
    src/SyncClient.cpp
    src/SyncService.cpp
    src/ShareClient.cpp
    src/UpdateClient.cpp
    tests/test_login_live.cpp
)
target_include_directories(test_login_live PRIVATE include)
target_link_libraries(test_login_live PRIVATE Qt6::Widgets Qt6::Network Qt6::Test)
add_test(NAME login_live COMMAND test_login_live)
set_tests_properties(login_live PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

endif() # TICKTIMER_DESKTOP
