# Design addendum — one command from source to the phone

**Status: the script is WRITTEN, 2026-12-10, and has NOT been run.** It was
written on a Linux machine, which cannot run a `.bat` file or reach a phone.
Its first run on the owner's PC is the test; the checks are in
`QA_CHECKLIST.md`.

The owner's words: *"when the android shell is ready, i want to connect my
android phone and have the apk install"*, and *"the release keystore, would it
be possible for me to just put it in a folder and have the bat command
retrieve the key without you seeing it and have that file be ignored to git.
Like a .env ?"*

Yes to both. Four decisions, AI-1 to AI-4.

![The flow](../diagrams/android_install.svg)

*Source: `diagrams/android_install.puml`.*

---

## AI-1 · The secrets live in one ignored folder

| File | In git? | Holds |
|---|---|---|
| `secrets\release.keystore` | **never** | the signing key |
| `secrets\signing.env` | **never** | `KEYSTORE_FILE`, `KEYSTORE_PASS`, `KEY_ALIAS`, `KEY_PASS` |
| `secrets.example\signing.env` | yes | the same four names, **no values** |

`.gitignore` gets one line, `secrets/`. It ignores the whole folder, so a
file added there later is ignored too, whatever its name.

**Why a folder and not single files.** A rule per file protects the files
someone remembered. A rule on the folder protects the next one as well.

**Alternative rejected: keep typing the password** (what `tools\sign-apk.bat`
does today, on purpose: "Nothing is stored"). It is the safer choice and it
stays available. It is rejected as the *default* because the goal is one
command, and a prompt in the middle is the step that gets skipped.

**What this costs, said plainly.** The passwords sit in a plain text file on
the PC. Anyone who can read the owner's files on that PC can sign as
TickTimer. That is acceptable for a personal PC with a login password and
disk encryption. It is not acceptable on a shared PC.

## AI-2 · The passwords never appear on a command line or the screen

The script reads `signing.env` into environment variables and hands
`apksigner` their **names**:

```
apksigner sign --ks "%KEYSTORE_FILE%" --ks-key-alias "%KEY_ALIAS%" ^
          --ks-pass env:KEYSTORE_PASS --key-pass env:KEY_PASS ...
```

`env:NAME` means "read the password from that variable yourself". The value
is never an argument, so it is in no command echo, no log and no process
list. The script runs under `@echo off`, uses `setlocal` so the variables die
with it, and its error messages name the **variable** that is missing, never
its value.

**Alternative rejected: `androiddeployqt --sign <keystore> <alias>
--storepass <password>`.** It works, but the password is an argument: any
other program on the PC can read it while the build runs.

## AI-3 · One script: check, build, sign, verify, install

`tools\install-android.bat`, in this order. Each step stops the script with
one plain sentence if it fails.

| # | Step | Stops when |
|---|---|---|
| 1 | Load `secrets\signing.env` | the file, the keystore or one of the four names is missing |
| 2 | `adb devices` | no phone, more than one, or the phone says `unauthorized` |
| 3 | Build the release APK: `cmake --build build-android --target apk` | the build fails, or `build-android\` was never configured |
| 4 | `apksigner sign` (AI-2) | wrong password or alias |
| 5 | `apksigner verify` | the signature does not verify |
| 6 | `aapt2 dump badging`: `versionName` equals `Version.h` | the stale-version trap in `CLAUDE.md` |
| 7 | `adb install -r` | Android refuses (see below) |

Step 2 runs **before** the build: a build takes minutes, and learning after
it that the cable was loose wastes them.

`-r` replaces the installed app and keeps its data. Android allows it only
when the new APK is signed with the **same key** as the installed one. If the
phone has a build signed with another key (a debug build from Qt Creator),
step 7 fails with `INSTALL_FAILED_UPDATE_INCOMPATIBLE`. The script then says
so and stops. It does **not** uninstall: that deletes the planner on the
phone, and only the owner decides that.

`tools\sign-apk.bat` stays as it is: the same signing, with a typed password.

## AI-4 · Claude never opens `secrets\`

A rule in `CLAUDE.md`, rule 4 of the owner's standing rules: never read,
print, copy or commit anything under `secrets\`. The template in
`secrets.example\` is the only place Claude works.

This rule is a promise, not a lock. The lock is that the folder is not in
git, so a cloud session never receives it at all. A session that runs **on
the owner's PC** could read it; the rule is what stops that.

---

## Back up the keystore, off the PC

Android identifies "the same app" by package name **and** signing key. If the
keystore is lost, no future build can update the installed app: every phone
must uninstall first, which deletes its local planner. There is no recovery.

Keep one copy of `release.keystore` and its passwords somewhere that is not
this PC and not this repository: a password manager, or an encrypted USB
stick. `docs/ANDROID.md`, "Why the key matters more than the build", has the
long version.

## Moving the key that exists today

`docs/ANDROID.md` creates the key as `%USERPROFILE%\android-release-key.jks`.
Either copy that file to `secrets\release.keystore`, or leave it where it is
and set `KEYSTORE_FILE` to its path. **It must be the same key** the phone's
installed app was signed with. Do not create a new one.

## What the script does not do for you (as written)

- **It does not configure `build-android\` the first time.** That is done
  once in Qt Creator: Android kit, build directory `build-android`, build
  type **Release**, signing **off** (the script signs). After that the script
  rebuilds by itself. The exact `qt-cmake` command line for this PC was not
  known when the script was written, and a guessed one that half-works is
  worse than a clear message.
- `tools\install-android.bat nobuild` skips step 3 and signs and installs
  the APK that is already built.
- A password that contains a double quote (`"`) cannot be read from
  `signing.env`. Every other character is fine, `!` and `=` included.

## Explicitly NOT done

- No uninstall, ever, from the script.
- No Play Store upload, no CI signing (backlog F30 has its own design).
- No install over Wi-Fi; USB only.

## Not verified

- **The whole script.** Not one line of it has run. Batch files fail in ways
  that only show on Windows.
- That the `apk` target leaves the unsigned release APK where
  `sign-apk.bat` already expects it:
  `build-android\android-build\build\outputs\apk\release\`.
- The Android SDK location. The script uses `ANDROID_SDK_ROOT`, else
  `%LOCALAPPDATA%\Android\Sdk`, the same place `sign-apk.bat` looks.
