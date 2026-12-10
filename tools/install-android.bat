@echo off
setlocal disabledelayedexpansion
:: ---------------------------------------------------------------------------
:: install-android.bat -- one command from source to the phone:
::     check the phone, build, sign, verify, install over USB.
::
:: The design, and the reason for every step, is in
:: docs\design-addendum-android-install.md (AI-1 to AI-4). Read that first.
::
:: USAGE:   tools\install-android.bat            build, sign, install
::          tools\install-android.bat nobuild    sign and install the APK that
::                                               is already built
::
:: THE SECRETS RULE. The keystore and its passwords live in secrets\, a folder
:: git ignores. This script loads secrets\signing.env into variables and gives
:: apksigner their NAMES (env:KEYSTORE_PASS). A password is never an argument,
:: so it is in no command echo, no log and no process list. Nothing below may
:: ever echo %KEYSTORE_PASS% or %KEY_PASS%: error messages name the VARIABLE.
::
:: WHY "disabledelayedexpansion" ABOVE: with delayed expansion on, cmd treats
:: every "!" as the start of a variable, so a password containing "!" would be
:: silently mangled. That is also why this file uses goto instead of blocks.
::
:: THIS FILE IS ASCII-ONLY (CLAUDE.md, "bat files are ASCII-only").
:: ---------------------------------------------------------------------------

set "REPO=%~dp0.."
set "ENVFILE=%REPO%\secrets\signing.env"
set "BUILD=%REPO%\build-android"
set "UNSIGNED=%BUILD%\android-build\build\outputs\apk\release\android-build-release-unsigned.apk"
set "SDK=%LOCALAPPDATA%\Android\Sdk"
if defined ANDROID_SDK_ROOT set "SDK=%ANDROID_SDK_ROOT%"

:: ---- step 1: load secrets\signing.env -------------------------------------
if exist "%ENVFILE%" goto have_env
echo   [X] No secrets\signing.env.
echo       Copy secrets.example\signing.env to secrets\signing.env and fill
echo       it in. See docs\design-addendum-android-install.md.
exit /b 1
:have_env

set "KEYSTORE_FILE="
set "KEYSTORE_PASS="
set "KEY_ALIAS="
set "KEY_PASS="
:: Only the four known names are taken. A line starting with # is a comment.
:: The value is everything after the FIRST "=", so a password may contain "=".
for /f "usebackq eol=# tokens=1,* delims==" %%a in ("%ENVFILE%") do (
    if /i "%%a"=="KEYSTORE_FILE" set "KEYSTORE_FILE=%%b"
    if /i "%%a"=="KEYSTORE_PASS" set "KEYSTORE_PASS=%%b"
    if /i "%%a"=="KEY_ALIAS"     set "KEY_ALIAS=%%b"
    if /i "%%a"=="KEY_PASS"      set "KEY_PASS=%%b"
)
if not defined KEYSTORE_FILE set "KEYSTORE_FILE=secrets\release.keystore"
if not defined KEYSTORE_PASS goto missing_keystore_pass
if not defined KEY_ALIAS     goto missing_key_alias
if not defined KEY_PASS      goto missing_key_pass
goto env_ok
:missing_keystore_pass
echo   [X] KEYSTORE_PASS has no value in secrets\signing.env.
exit /b 1
:missing_key_alias
echo   [X] KEY_ALIAS has no value in secrets\signing.env.
exit /b 1
:missing_key_pass
echo   [X] KEY_PASS has no value in secrets\signing.env.
exit /b 1
:env_ok

:: A relative keystore path is relative to the repo root.
set "KEYSTORE=%KEYSTORE_FILE%"
if not exist "%KEYSTORE%" set "KEYSTORE=%REPO%\%KEYSTORE_FILE%"
if exist "%KEYSTORE%" goto have_keystore
echo   [X] No keystore file at KEYSTORE_FILE: %KEYSTORE_FILE%
echo       Put the SAME key the phone's app was signed with there.
echo       Do not create a new one: a new key cannot update the old app.
exit /b 1
:have_keystore

:: ---- the version, from the one place it is allowed to come from -----------
set "VERSION="
for /f "tokens=3" %%v in ('findstr /b "#define TICKTIMER_VERSION_STRING" "%REPO%\include\Version.h"') do set "VERSION=%%~v"
if defined VERSION goto have_version
echo   [X] Could not read TICKTIMER_VERSION_STRING from include\Version.h
exit /b 1
:have_version
set "SIGNED=%BUILD%\ticktimer-%VERSION%.apk"

:: ---- the Android tools -----------------------------------------------------
set "ADB=%SDK%\platform-tools\adb.exe"
if exist "%ADB%" goto have_adb
echo   [X] adb not found at %ADB%
echo       Install "Android SDK Platform-Tools" (Qt Creator: Edit, Preferences,
echo       Devices, Android), or set ANDROID_SDK_ROOT.
exit /b 1
:have_adb

:: Newest build-tools wins -- the SDK keeps several side by side.
set "BT="
for /f "delims=" %%d in ('dir /b /ad /o-n "%SDK%\build-tools" 2^>nul') do if not defined BT set "BT=%SDK%\build-tools\%%d"
if defined BT goto have_bt
echo   [X] No Android build-tools found under %SDK%\build-tools
exit /b 1
:have_bt
set "APKSIGNER=%BT%\apksigner.bat"
set "AAPT2=%BT%\aapt2.exe"

:: ---- step 2: is exactly one phone connected and allowed? -------------------
:: BEFORE the build on purpose: a build takes minutes, and learning after it
:: that the cable was loose wastes them.
set /a READY=0
set /a NOTREADY=0
for /f "skip=1 tokens=1,2" %%a in ('"%ADB%" devices') do (
    if "%%b"=="device" set /a READY+=1
    if not "%%b"=="device" set /a NOTREADY+=1
)
if %READY% EQU 1 goto phone_ok
if %READY% GTR 1 goto too_many_phones
if %NOTREADY% GTR 0 goto phone_not_allowed
echo   [X] No phone found.
echo       Plug it in by USB. On the phone: Settings, Developer options,
echo       USB debugging ON. See docs\ANDROID.md section 3.
exit /b 1
:too_many_phones
echo   [X] More than one Android device is connected. Unplug all but one.
exit /b 1
:phone_not_allowed
echo   [X] The phone is connected but has not allowed this PC.
echo       Unlock the phone and tap "Allow" on "Allow USB debugging?".
exit /b 1
:phone_ok
echo   [1/5] Phone connected.

:: ---- step 3: build the release APK (unsigned) ------------------------------
if /i "%~1"=="nobuild" goto built

:: Gradle needs a real JDK. Without JAVA_HOME it takes the Java 8 shim off
:: PATH and fails at the last step (CLAUDE.md). Qt Creator knows where its JDK
:: is, so ask its settings file.
if defined JAVA_HOME goto have_java
for /f "usebackq tokens=1,* delims==" %%a in (`findstr /b /c:"OpenJDKLocation" "%APPDATA%\QtProject\QtCreator.ini" 2^>nul`) do set "JAVA_HOME=%%b"
if defined JAVA_HOME goto have_java
echo   [X] JAVA_HOME is not set and Qt Creator's settings name no JDK.
echo       Set JAVA_HOME to the JDK Qt Creator uses for Android.
exit /b 1
:have_java

if exist "%BUILD%\CMakeCache.txt" goto configured
echo   [X] No Android build tree at build-android\ yet.
echo       Configure it once. In Qt Creator: open the project with the
echo       Android kit, set the build directory to build-android and the
echo       build type to Release, then run CMake. After that this script
echo       rebuilds it by itself.
exit /b 1
:configured

echo   [2/5] Building the APK (this takes a few minutes)...
cmake --build "%BUILD%" --target apk
if errorlevel 1 goto build_failed
goto built
:build_failed
echo.
echo   [X] The build failed. The error is above this line.
exit /b 1
:built

if exist "%UNSIGNED%" goto have_unsigned
echo   [X] No unsigned release APK at:
echo       %UNSIGNED%
echo       The build tree must be a RELEASE build with signing switched OFF
echo       in Qt Creator: this script does the signing.
exit /b 1
:have_unsigned

:: ---- step 4: sign. Passwords go by NAME (env:), never as an argument. -----
echo   [3/5] Signing TickTimer %VERSION%...
call "%APKSIGNER%" sign --ks "%KEYSTORE%" --ks-key-alias "%KEY_ALIAS%" --ks-pass env:KEYSTORE_PASS --key-pass env:KEY_PASS --out "%SIGNED%" "%UNSIGNED%"
if errorlevel 1 goto sign_failed
goto signed
:sign_failed
echo.
echo   [X] Signing failed: a wrong password or alias in secrets\signing.env,
echo       or KEYSTORE_FILE is not the keystore they belong to.
exit /b 1
:signed

:: ---- step 5: verify the signature ------------------------------------------
call "%APKSIGNER%" verify "%SIGNED%" >nul 2>&1
if errorlevel 1 goto verify_failed
goto verified
:verify_failed
echo   [X] Signed, but the result does not verify. Not installing it.
exit /b 1
:verified

:: ---- step 6: is this APK really the version in Version.h? ------------------
:: CMake reads Version.h at CONFIGURE time, so a build alone can re-link new
:: code under the old version name (CLAUDE.md, "check the APK's stamp").
if not exist "%AAPT2%" goto stamp_skipped
"%AAPT2%" dump badging "%SIGNED%" | findstr /c:"versionName='%VERSION%'" >nul
if errorlevel 1 goto stamp_wrong
echo   [4/5] Signed and verified: version %VERSION%.
goto stamped
:stamp_skipped
echo   [4/5] Signed and verified. (aapt2 not found: version stamp NOT checked.)
goto stamped
:stamp_wrong
echo   [X] The APK does not carry version %VERSION% from Version.h.
echo       Re-run CMake for build-android, then run this script again.
exit /b 1
:stamped

:: ---- step 7: install. -r replaces the app and KEEPS its data. --------------
echo   [5/5] Installing on the phone...
set "ADBLOG=%TEMP%\ticktimer-adb-install.txt"
"%ADB%" install -r "%SIGNED%" > "%ADBLOG%" 2>&1
if errorlevel 1 goto install_failed
findstr /c:"Success" "%ADBLOG%" >nul
if errorlevel 1 goto install_failed
del "%ADBLOG%" >nul 2>&1
echo.
echo   [OK] TickTimer %VERSION% is installed. Open it on the phone.
echo        The signed file is %SIGNED%
endlocal
exit /b 0

:install_failed
type "%ADBLOG%"
findstr /c:"INSTALL_FAILED_UPDATE_INCOMPATIBLE" "%ADBLOG%" >nul
if errorlevel 1 goto install_failed_other
echo.
echo   [X] The app on the phone was signed with a DIFFERENT key (often a
echo       debug build from Qt Creator), so Android will not replace it.
echo       This script does not uninstall: that deletes the planner on the
echo       phone. If you accept that, uninstall TickTimer on the phone
echo       yourself, then run this script again.
exit /b 1
:install_failed_other
echo.
echo   [X] Android refused the install. Its reason is above this line.
exit /b 1
