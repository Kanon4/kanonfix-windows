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

## Overview

KanonFix is a portable Windows 10 and 11 maintenance tool with English and Arabic help. Get the executable from [Releases](../../releases), run it as administrator, review the selected tasks and press START. Back up important files and use stable power.

## Routine repair

The 17 default selections are DISM CHK, SFC CHK, DISK, SMART, DRIVERS, BSOD, EVENTS, VOLUMES, WU CHECK, REBOOT, TEMP, WIN TEMP, CRASHES, DNS, TIME, DEF UPD and DEF SCAN. The routine checks Windows, storage, devices and update history, removes temporary files older than a day and crash data older than 30 days, flushes DNS, syncs time and updates and scans with Defender. Online tasks require a connection.

Auto-repair starts enabled. Windows file problems can queue DISM or SFC. DISK exit code 3 requests a check of the Windows volume at restart. EVENTS examines the past 30 days and targets identifiable fixed volumes. Unresolved events require review. Selecting DISK FIX manually also requests the Windows volume. Device problems can queue driver updates for individual approval. A failed restore point produces a warning and repairs continue. A failed or predicted failing drive blocks DISK FIX. Right-click for Scan only.

## Changes in 2.4.1

CHKDSK exit code 2 shows OK with NO PROBLEMS and retains the tool output in the log. Disk repair checks the target identity again before scheduling. NEED SOURCE means automatic DISM repair did not finish. Retry online or mount a matching Windows ISO and select DISM FIX manually. Other DISM failures keep their error codes in the log. Wait for active updates to finish before resetting or clearing caches.

## Controls and reports

Use the arrows to change pages and A to select tasks. B opens help. Tab toggles the lower display and F2 opens GUIDE. Reports are saved in %ProgramData%\KanonFix\Logs.

## Build

Open KanonFix.sln in Visual Studio 2026 with Desktop development with C++ and build Release x64. See [testing](docs/TESTING.md), [changelog](CHANGELOG.md) and [MIT license](LICENSE).
