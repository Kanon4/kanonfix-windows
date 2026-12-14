<p align="center">
  <img src="docs/images/console.png" alt="KanonFix main screen" width="672">
</p>

<h1 align="center">KanonFix</h1>

<p align="center">Windows repair in one small window. Scan, repair, clean and fix the network without touching a command line.</p>

<p align="center">
  <a href="../../releases/latest"><img src="https://img.shields.io/badge/download-latest-b8235a?style=flat-square" alt="Download"></a>
  <img src="https://img.shields.io/badge/Windows-10%20%7C%2011-2b6cb0?style=flat-square" alt="Windows 10 and 11">
  <img src="https://img.shields.io/badge/C%2B%2B-20-3b4a5a?style=flat-square" alt="C++20">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-3f8f4f?style=flat-square" alt="MIT license"></a>
</p>

## Servicing and updates

WU CACHE, WU RESET, DO CACHE and WINSXS check for pending restarts, installer activity, servicing processes and recent Windows Update events. Download starts, installation starts and failed installations trigger a one-hour grace period. Idle workers can also cause a conservative skip. Check GUIDE and retry later. These checks are snapshots and cannot lock out new Windows activity.

WU CACHE leaves services running, preserves files modified in the last 24 hours and checks for activity during longer cleanups. WU RESET remains a separate repair action. WU CHECK explains recorded failures, which may already have been resolved.

During component cleanup the clock and moving bar indicate that DISM has yet to report a positive percentage. NO CHANGE means five minutes without a new percentage. Stop cancels subsequent tasks and lets DISM exit normally, with no forced four-hour deadline for this command. Keep power connected and check Windows Update if the wait continues.

## Overview

KanonFix is a portable Windows 10 and 11 maintenance tool with English and Arabic help. Get the executable from [Releases](../../releases), run it as administrator, review the selected tasks and press START. Back up important files and use stable power.

## Routine repair

The 17 default selections are DISM CHK, SFC CHK, DISK, SMART, DRIVERS, BSOD, EVENTS, VOLUMES, WU CHECK, REBOOT, TEMP, WIN TEMP, CRASHES, DNS, TIME, DEF UPD and DEF SCAN. The routine checks Windows, storage, devices and update history, removes temporary files older than a day and crash data older than 30 days, flushes DNS, syncs time and updates and scans with Defender. Online tasks require a connection.

Auto-repair starts enabled. Windows file problems can queue DISM or SFC. A disk scan returning 3 or errors on connected disks within 30 days can schedule a Windows volume check at restart. Device problems can queue driver updates for individual approval. A failed restore point produces a warning and repairs continue. A failed or predicted failing drive blocks DISK FIX. Right-click for Scan only.

## Changes in 2.4.0

Prompts now belong to the main window. Disk scheduling works across display languages, SFC checks CBS first and DUMPS reads kernel headers. Locked files are logged, CRASHES includes old MEMORY.DMP files, and WU RESET keeps the latest .old backup. Only a pending restart defers WinSxS cleanup. Wait for active updates to finish before resetting or clearing caches.

## Controls and reports

Use the arrows to change pages and A to select tasks. B opens help. Tab toggles the lower display and F2 opens GUIDE. Reports are saved in %ProgramData%\KanonFix\Logs.

## Build

Open KanonFix.sln in Visual Studio 2026 with Desktop development with C++ and build Release x64. See [testing](docs/TESTING.md), [changelog](CHANGELOG.md) and [MIT license](LICENSE).
