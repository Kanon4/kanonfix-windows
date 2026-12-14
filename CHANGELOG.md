# Changelog

All notable changes to KanonFix are recorded here.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project uses [Semantic Versioning](https://semver.org/spec/v2.0.0.html). The version lives in `src/app/Version.h`; it is stamped into the executable's file properties and shown in the right-click menu and at the top of every run log.

## [2.4.1] - 2026-12-14

### Fixed

- Display NO PROBLEMS for CHKDSK exit code 2 and retain details in the log.
- Schedule event-based disk checks only for identifiable volumes and revalidate their identities before scheduling.
- Report missing online DISM sources as incomplete repairs with a warning while preserving unrelated failures.

## [2.4.0] - 2026-12-14

### Fixed

- Restore automatic disk repair for scan exit code 3 and connected drive errors within 30 days.
- Restore driver update review for devices reporting problems.
- Continue repairs after restore point failure and log a warning.
- Limit SMART blocking to disk repair on failed or predicted failing drives and report unknown health as OK with UNKNOWN.
- Defer only WinSxS cleanup for a pending restart and remove worker and recent event restrictions.
- Schedule disk checks using fsutil and verify the volume dirty bit independently of display language.
- Show owned dialogs on the UI thread and skip only the current driver on Cancel.
- Suppress ISO prompts for automatic component repairs.
- Log locked and inaccessible files without raising cleanup warnings.
- Treat disk scan exit code 2 as OK and retain its details in the log.
- Read 32-bit and 64-bit kernel dump codes and parameters alongside MDMP exceptions.
- Prefer the latest CBS log data for SFC results and fall back to console output.

### Changed

- Restore the 17 routine selections with automatic repair enabled by default.
- Retain only the most recent .old backup after resetting each Windows Update cache.
- Include MEMORY.DMP in crash cleanup when older than 30 days.
- Align the plan, help, documentation and regression tests with the restored behavior.

## [2.3.0] - 2026-12-14

- Start with Routine repair selected. Keep full automatic scan and scan-only presets available from the context menu.
- Track consecutive failures per update GUID and guide repeated source errors to WU FIX.
- Offer Windows 11 Recovery and explicit local DISM repair from mounted media. Check media architecture, edition and build. Require user confirmation and leave installation verification to Windows Update.
- Exercise the routine, UI, history matching and wizard cancellation in the disposable test suite.

## [2.2.0] - 2026-12-14

- Defer WU CACHE, WU RESET, DO CACHE and WINSXS on pending reboot, update activity, servicing workers or unknown state.
- Keep Windows Update services running during WU CACHE. Preserve downloads modified within 24 hours.
- Show live run time, DISM waiting animation and five-minute progress warnings. Stop waits for component cleanup to finish.
- Explain recent update failures in English and Arabic, including missing repair sources (0x800F081F).

## [2.1.0] - 2026-12-14

- Separate 90-day BSOD history from 30-day unclean restart history. Read the structured event fields and retain unknown codes.
- Add an offline 552-entry stop/live dump dictionary and bilingual GUIDE cards, also exported to HTML, text and JSON.
- Enable automatic DISM and SFC repair by default after review. Keep history informational, maintain the restore and storage gates and retain explicit scan-only mode.
- Use a new selection key for the expanded catalog to avoid replaying a previous version's checkbox positions.

## [2.0.0] - 2026-12-13

Local development milestones for the 2.0 branch follow. They are not separate published releases.

- **1.4.2** — Default to scan only. Require successful restore before dependent automatic changes. Preserve recent crash files and stop scheduling disk or driver repairs from event history.
- **1.5.0** — Cache scaled pixels, reduce idle frame rate, refresh task snapshots on change, buffer logs and bound child output.
- **1.6.0** — Prioritize drive health, overlap independent checks, review driver updates individually and verify supported repairs.
- **1.7.0** — Add performance, storage, startup, network and update checks.
- **1.8.0** — Add service and Store tools and USB inspection. Retain Windows Update backups. Remove direct boot registry fallback.
- **1.9.0** — Add text, HTML and JSON summaries and regression tests.
- **2.0.0** — Add sliding display, check selection recall, recovery shortcut, advanced inspection, restricted report permissions, safer folder traversal and Sandbox integration tests.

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

[1.4.1]: #141---2026-12-10
[1.4.0]: #140---2026-12-10
[1.3.1]: #131---2026-12-10
[1.3.0]: #130---2026-12-10
[1.2.0]: #120---2026-12-10
[1.1.0]: #110---2026-12-10
[1.0.0]: #100---2026-12-10
