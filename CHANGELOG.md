# Changelog

All notable changes to KanonFix are recorded here.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project uses [Semantic Versioning](https://semver.org/spec/v2.0.0.html). The version lives in `src/app/Version.h`; it is stamped into the executable's file properties and shown in the right-click menu and at the top of every run log.

## [2.4.1] - 2026-12-14

The first public release since 1.4.1. Versions 1.4.2 to 2.4.0 were internal builds and are folded into this entry.

### Added
- Three new pages bring the total to seven and 51 tasks. CHECK reads performance, startup items, free space, temp size, network, ping and Windows Update history. INSPECT reviews large and duplicate downloads, crash dumps, the power plan, Defender, restart flags, installed patches and Explorer response. TOOLS restarts audio, printing, search, Bluetooth and font services, resets the Microsoft Store cache and checks USB devices.
- WU FIX, a guided repair for updates that keep failing. It opens Windows 11 Recovery to reinstall the current version while keeping apps and files, or repairs from a mounted Windows ISO after checking its edition, architecture and build.
- A lower display opened with Tab or the arrow under the device. It shows live CPU, memory and disk readings, the plan before START, each task's result and the details behind it.
- GUIDE explains warnings in English and Arabic. It covers 552 blue screen stop codes from an offline dictionary, unexpected shutdowns and Windows Update error codes such as 0x800F081F. F2 reopens it.
- SHUTDOWN lists unexpected restarts from the last 30 days, separately from BSOD, which now covers 90 days.
- Each run saves a summary in text, HTML and JSON next to its log.
- A review dialog lists every change before a run starts.
- Right-click presets for a full scan with auto-repair, scan only and Windows Update repair, plus shortcuts to the reports, the previous run's checks and System Restore.

### Changed
- Routine repair selects 17 tasks: every scan, the temp and crash cleaners, DNS, time sync and Defender update and scan.
- A restore point that cannot be created no longer stops repairs. The run continues and records a warning.
- DISK FIX marks the volume for a check at the next restart, which works in every display language. Disk errors from the event log now target the exact affected volume and never guess between several.
- A drive that has failed or predicts failure blocks DISK FIX until the data is backed up.
- Driver updates are offered one at a time for approval.
- Confirmation dialogs belong to the main window and can no longer hide behind it.
- Files that are in use are recorded in the log instead of turning a cleanup into a warning.
- When an automatic DISM repair cannot reach a repair source it reports NEED SOURCE with the next step, instead of failing.
- SFC results come from CBS.log first.
- WU RESET keeps only the most recent backup of the update caches.
- CRASHES also removes MEMORY.DMP when it is older than 30 days.
- Independent checks run side by side, and the window redraws less often while idle.

### Fixed
- CHKDSK exit code 2 was reported as a warning. It means no problems were found.
- DUMPS could not read kernel crash dumps.

### Security
- Reports are written to the protected log folder.
- Cleaners confirm every parent folder of the target and accept local fixed drives only.
- Child processes start in System32 inside a job object, so none outlive the program.

## [1.4.1] - 2026-12-10

### Security
- A program file such as `winhttp.dll` or `wevtapi.dll` placed next to KanonFix.exe was loaded with administrator rights. Libraries now load from System32 only.
- APP UPD ran the first `winget.exe` found in the program folder, the current folder or the user's PATH. It now runs only the winget of the installed App Installer package under Program Files.
- TEMP cleaned whatever folder the user's TEMP variable named, with administrator rights. Cleaning the user's own folders (TEMP, user crash reports, icon caches) and writing `sfcdetails.txt` now use the signed-in user's own rights.
- Every cleaner opens each folder entry relative to its parent and never through a junction or link, so swapping a folder for a junction mid-clean cannot redirect a delete.
- The log folder in ProgramData could be created in advance by a standard user. It is now checked, moved aside if someone else owns it, and limited to SYSTEM and Administrators for writing.
- Opening the log ran the user's .log file handler elevated. Notepad now opens it with the user's own rights.
- RebuildIconCache no longer starts Explorer elevated when the user's token is not found.
- The executable is built with Control Flow Guard and CET shadow stack support.

## [1.4.0] - 2026-12-10

### Added
- Auto-repair: when a scan finds a problem, the matching repair joins the same run, after a restore point is created first. DISM CHK adds DISM FIX; SFC CHK adds DISM FIX then SFC FIX; DISK and EVENTS add DISK FIX; DRIVERS adds DRV UPD. Each addition is written to the run log, the screen shows how many fixes were added, and the right-click menu can turn it off.
- Routine repair: a light, safe set of tasks is ticked when the program opens: every scan, TEMP, WIN TEMP, CRASHES, DNS, TIME, DEF UPD and DEF SCAN. The screen reads ROUTINE REPAIR while that set is ticked, and task tooltips say which tasks belong to it.
- Right-click menu items to tick the routine set again or untick everything.

### Changed
- The help text of the scan tasks now says which repair each one triggers.

## [1.3.1] - 2026-12-10

### Fixed
- The right-click menu showed the version heading twice.
- Each run log started with the version line twice.
- A tooltip shown over the Arabic help text was drawn underneath it; the Arabic text now leaves the tooltip's area clear.

## [1.3.0] - 2026-12-10

### Added
- The version number is engraved into the body under the task list in a small pixel font. It is read from `src/app/Version.h`, so it always matches the release.

## [1.2.0] - 2026-12-10

### Added
- A small black power button under the R shoulder that exits the program. It asks first when tasks are still running, and its tooltip also names the keyboard shortcut (Alt+F4).

## [1.1.0] - 2026-12-10

### Added
- Hover tooltips: resting the cursor on any button, task row, the NET light or the screen explains what it does, including the keyboard shortcut.
- Version information in the executable's file properties, the right-click menu and each run log.

### Changed
- DISM is loaded at runtime from `dismapi.dll` in System32, so building no longer needs the Windows ADK.
- The LCD cube is drawn larger.
- DRV UPD searches, downloads and installs asynchronously, so STOP interrupts it at any stage.

### Fixed
- TEMP never deleted anything: the temp folder path kept its trailing backslash, which broke the `\\?\` search pattern.
- SFC CHK and SFC FIX reported SEE LOG on non-English Windows; the verdict now comes from `CBS.log`, which is always written in English.
- DISK FIX failed to schedule on non-English Windows, where chkdsk expects a localized answer; it now registers the boot-time check directly when the prompt is not accepted.
- Tool output was misread when it was UTF-16 starting with non-Latin text, had a byte order mark, was UTF-8, split a double-byte character across reads, or ended with a single unread byte.
- DNS and TIME reported a failure instead of CANCELLED when stopped mid-run.
- Ticked internet tasks were unticked for good after a brief connection drop.
- Closing the program could hang for several seconds while a connection check was in progress.
- `sfcdetails.txt` dropped the last `[SR]` line when `CBS.log` did not end with a newline.

## [1.0.0] - 2026-12-10

### Added
- First release: 28 tasks across the SCAN, FIX, CLEAN and NET+ pages, the handheld console interface with the 3D LCD, animated help popups in English and Arabic, internet detection that locks online tasks, and per-run logs in `%ProgramData%\KanonFix\Logs`.

[2.4.1]: https://github.com/Kanon4/kanonfix-windows/compare/v1.4.1...v2.4.1
[1.4.1]: https://github.com/Kanon4/kanonfix-windows/releases/tag/v1.4.1
[1.4.0]: #140---2026-12-10
[1.3.1]: #131---2026-12-10
[1.3.0]: #130---2026-12-10
[1.2.0]: #120---2026-12-10
[1.1.0]: #110---2026-12-10
[1.0.0]: #100---2026-12-10
