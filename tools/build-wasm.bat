@echo off
setlocal enabledelayedexpansion
REM ===========================================================================
REM  build-wasm.bat  --  build the WebAssembly app and lay out a servable
REM                      folder in build-wasm\serve\.
REM
REM  WHY THIS EXISTS: the WASM build needs three things on PATH that no other
REM  build in this project needs - the Emscripten SDK, a Ninja, and a Qt for
REM  WebAssembly kit (a DIFFERENT Qt from the desktop one). The stock
REM  wasm_singlethread kit from the Maintenance Tool is the one to use - see
REM  section 3 below and docs\WEB.md.
REM  Finding that combination once and then not writing it down is how a build
REM  becomes "the thing only that one afternoon could do".
REM
REM  USAGE:  tools\build-wasm.bat
REM  OUTPUT: build-wasm\serve\  - copy its CONTENTS to /var/www/ticktimer-app
REM          on the server (see deploy\Caddyfile.example, the /app block).
REM ===========================================================================

set "ROOT=%~dp0.."

REM --- 1. Emscripten ---------------------------------------------------------
REM Qt pins the version it was built against and refuses a mismatch with a
REM FATAL_ERROR naming both numbers, which is the good kind of failure.
if not exist "C:\emsdk\emsdk_env.bat" (
    echo   [X] Emscripten SDK not found at C:\emsdk
    echo       Install it:  git clone https://github.com/emscripten-core/emsdk
    echo                    cd emsdk ^&^& emsdk install 4.0.7 ^&^& emsdk activate 4.0.7
    exit /b 1
)
call "C:\emsdk\emsdk_env.bat" >nul 2>nul

REM --- 2. Ninja --------------------------------------------------------------
REM The Qt kits ship no Ninja and Emscripten cannot use MSVC's generator.
where ninja >nul 2>nul
if errorlevel 1 (
    if exist "C:\msys64\ucrt64\bin\ninja.exe" (
        set "PATH=C:\msys64\ucrt64\bin;!PATH!"
    ) else (
        echo   [X] ninja not found. Install it, or add its folder to PATH.
        exit /b 1
    )
)

REM --- 3. The WASM Qt kit -- THE STOCK ONE ------------------------------------
REM
REM Until 2026-12 this script REFUSED the stock "wasm_singlethread" kit and
REM wanted one built by hand with asyncify, because QDialog::exec() needs a
REM nested event loop and a browser's one thread cannot run one without it.
REM
REM UX-3 removed every exec() from the app (dialogs are open() plus signals),
REM so the reason is gone, and design-addendum-ios-performance IP-2 verified
REM it: the stock-kit build starts, signs in, opens a dialog and closes it
REM with Back. Asyncify cost 23.3 MB against 16.0 MB of .wasm.
REM
REM A wasm_asyncify kit that is already installed still works - the app runs
REM on it, only larger - so it is the fallback, with a line saying so.
REM
REM IF A NEW exec() EVER APPEARS the stock build aborts when that dialog opens
REM (a bare "Aborted()." in Release). The check is one line:
REM     grep -rn "exec()" src/ | grep -v app.exec
REM must match comments only.
set "QTWASM="
for /d %%V in ("C:\Qt\6.*") do (
    if exist "%%V\wasm_singlethread\bin\qt-cmake.bat" set "QTWASM=%%V\wasm_singlethread"
)
if not defined QTWASM (
    for /d %%V in ("C:\Qt\6.*") do (
        if exist "%%V\wasm_asyncify\bin\qt-cmake.bat" set "QTWASM=%%V\wasm_asyncify"
    )
    if defined QTWASM (
        echo   NOTE: only a wasm_asyncify kit was found. It works, but the download
        echo       is about half again larger. Install the single-threaded WebAssembly
        echo       kit from the Qt Maintenance Tool to get the small build.
    ) else (
        echo   [X] No Qt for WebAssembly kit found under C:\Qt.
        echo       Install the single-threaded WebAssembly kit for Qt 6.11 from
        echo       the Qt Maintenance Tool - see docs\WEB.md.
        exit /b 1
    )
)
echo   Using Qt kit: %QTWASM%

REM --- 4. Configure and build ------------------------------------------------
REM A build folder REMEMBERS the kit it was configured with, and the configure
REM step below is skipped when the folder exists. So a build-wasm\ left over
REM from the asyncify kit would keep building the large app while the line
REM above reports the stock kit. Stop and say so instead.
if not exist "%ROOT%\build-wasm\CMakeCache.txt" goto :configure
for %%K in ("%QTWASM%") do set "KITNAME=%%~nxK"
findstr /C:"%KITNAME%" "%ROOT%\build-wasm\CMakeCache.txt" >nul
if not errorlevel 1 goto :configure
echo   [X] build-wasm\ was configured with a different Qt kit than %KITNAME%.
echo       Delete the build-wasm folder and run this script again.
exit /b 1
:configure
if not exist "%ROOT%\build-wasm\CMakeCache.txt" (
    echo   Configuring...
    call "%QTWASM%\bin\qt-cmake.bat" -G Ninja -S "%ROOT%" -B "%ROOT%\build-wasm" -DCMAKE_BUILD_TYPE=Release
    if errorlevel 1 exit /b 1
)
echo   Building  ^(first time takes a few minutes^)...
cmake --build "%ROOT%\build-wasm"
if errorlevel 1 exit /b 1

REM --- 5. Pack the servable folder --------------------------------------------
REM The shell page, the manifest and the icons are OURS (web\); the .js/.wasm
REM and qtloader.js are the build's. tools\pack-web.js puts both halves in
REM build-wasm\serve\, names the build's files by a hash of their content,
REM writes those names into index.html, and writes a .br and a .gz copy of
REM each (design-addendum-ios-performance, IP-3). The brotli step takes
REM about a minute: it is the slowest, smallest setting, paid once here
REM instead of on every download.
REM
REM Node comes with the Emscripten SDK (emsdk_env.bat sets EMSDK_NODE), so
REM this needs nothing installed that section 1 did not already check.
set "OUT=%ROOT%\build-wasm\serve"
set "NODE=node"
if defined EMSDK_NODE set "NODE=%EMSDK_NODE%"
echo   Packing  ^(brotli takes about a minute^)...
"%NODE%" "%ROOT%\tools\pack-web.js" "%ROOT%\build-wasm" "%ROOT%\web" "%OUT%"
if errorlevel 1 exit /b 1

echo.
echo   Done. Servable app is in:
echo     %OUT%
echo.
echo   Try it locally:   cd "%OUT%" ^&^& python -m http.server 8099
echo                     then open http://localhost:8099/
echo.
echo   Deploy:           copy the CONTENTS of that folder to
echo                     /var/www/ticktimer-app on the server,
echo                     index.html LAST ^(it names the other files^).
echo.
echo   FIRST THING TO CHECK, every time: write something, RELOAD the page,
echo   and confirm it is still there. That is the persistent-storage mount
echo   (web\index.html) doing its job - without it the app looks perfect and
echo   forgets everything.
