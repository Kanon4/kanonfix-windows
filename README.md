<p align="center">
  <img src="docs/images/hero.png" alt="KanonFix main screen" width="672">
</p>

<h1 align="center">KanonFix</h1>

<p align="center">Windows repair in one small window. Scan, repair, clean and fix the network without touching a command line.</p>

<p align="center">
  <a href="../../releases/latest"><img src="https://img.shields.io/github/v/release/Kanon4/kanonfix-windows?style=flat-square&color=b8235a&label=download" alt="Latest release"></a>
  <img src="https://img.shields.io/badge/Windows-10%20%7C%2011-2b6cb0?style=flat-square" alt="Windows 10 and 11">
  <img src="https://img.shields.io/badge/C%2B%2B-20-3b4a5a?style=flat-square" alt="C++20">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-3f8f4f?style=flat-square" alt="MIT license"></a>
</p>

## Overview

KanonFix runs the standard Windows repair tools in the right order and reads their results for you. DISM, SFC, CHKDSK, Windows Update, Defender and winget sit behind one list of checkboxes. Every run is logged, and every task explains itself in English and Arabic.

It opens with a routine repair already selected: every scan, a light cleanup and a network refresh. Press START, review the plan and confirm. When a scan finds a problem, the matching repair joins the same run on its own, after a restore point is requested.

## Download

Get `KanonFix.exe` from the [latest release](../../releases/latest). It is a single portable file with no installer, and it asks for administrator rights when it starts.

The release is not code-signed yet, so SmartScreen may warn you. Choose More info, then Run anyway. Each release lists the file's SHA-256 hash, which you can check with:

```powershell
Get-FileHash .\KanonFix.exe -Algorithm SHA256
```

## Tasks

| Page | Tasks |
|---|---|
| SCAN | Component store, system files, online disk scan, drive health, disk errors, devices, blue screens, unexpected shutdowns |
| FIX | Restore point, DISM and SFC repair, disk check at restart, Windows Update reset and repair, icon cache, memory test |
| CLEAN | User and Windows temp, update cache, WinSxS, recycle bin, crash reports, Delivery Optimization |
| NET+ | Network reset, DNS flush, clock sync, Defender update and scan, driver updates, app updates with winget |
| CHECK | Performance, startup items, free space, temp size, network, ping, Windows Update history |
| TOOLS | Audio, printing, search, Bluetooth and font services, Microsoft Store cache, USB devices |
| INSPECT | Downloads, crash dumps, power plan, Defender, restart flags, installed patches, Explorer response |

Tasks that need the internet are locked while the computer is offline. Tasks that finish after a restart carry a restart badge.

<p align="center">
  <img src="docs/images/help.png" alt="Task help in English and Arabic" width="49%">
  <img src="docs/images/fix-page.png" alt="FIX page" width="49%">
</p>

## Auto-repair

| Scan finding | Repair added |
|---|---|
| Component store damage | DISM FIX |
| Corrupt system files | DISM FIX, then SFC FIX |
| Disk scan needs an offline check | DISK FIX on the Windows volume |
| Disk errors in the event log | DISK FIX on the affected volume |
| Device problems | DRV UPD, one driver at a time for approval |

A restore point is requested first. If Windows cannot create one, the run continues and says so. A drive that has failed or predicts failure blocks DISK FIX until your data is backed up. Right-click the device and choose Scan only to turn auto-repair off.

## Results and guidance

Press Tab to open the lower display. It shows live CPU, memory and disk readings, the plan, each task's result and the details behind it. After a warning, GUIDE explains it in English and Arabic, including 552 blue screen stop codes and common Windows Update errors. F2 reopens it.

<p align="center">
  <img src="docs/images/drawer.png" alt="Live readings on the lower display" width="672">
</p>

## Controls

| Action | Mouse | Keyboard |
|---|---|---|
| Move through the list | D-pad | Arrow keys |
| Tick a task | Click the row, or A | Z or Space |
| Help for a task | `?`, or B | X or F1 |
| Change page | L and R, or the arrows by the page name | Q and E, Page Up and Page Down |
| Run the ticked tasks | START | Enter |
| Lower display | The arrow under the device | Tab |
| Guidance | GUIDE tab | F2 |
| Close a popup or the display | Its X, or any button | Esc |

Right-click the device for presets, reports, the last log and always-on-top. The small dot under R closes the program.

## Logs and reports

Each run writes a log and a summary in text, HTML and JSON to `C:\ProgramData\KanonFix\Logs`. Open them from the right-click menu. When SFC finds files it cannot repair, it also leaves `sfcdetails.txt` on your desktop.

## Security

KanonFix runs elevated, so it is built to stay safe in places other programs can write to. Libraries load from System32 only. winget runs only from its installed package. Your own folders are cleaned with your own rights, and no cleaner follows a junction or link. Logs and reports are writable by administrators only. The only network request it makes on its own is the standard Windows connectivity check to `www.msftconnecttest.com`.

Found a vulnerability? Please report it privately through [GitHub security advisories](../../security/advisories/new) rather than a public issue.

## Building

Requirements: Visual Studio 2026 with the Desktop development with C++ workload (v145 toolset) and Windows SDK 10.0.26100.

```powershell
msbuild KanonFix.sln /p:Configuration=Release /p:Platform=x64
```

The executable is written to `bin\Release\KanonFix.exe`. The code is plain Win32 and C++20 with no third-party dependencies. See [TESTING.md](docs/TESTING.md) for the test suite.

| Folder | Contents |
|---|---|
| `src/app` | Version information |
| `src/core` | Task model, catalog, runner, connectivity and logging |
| `src/platform` | Windows wrappers: processes, DISM, WMI, event log, services, file cleaning |
| `src/tasks` | The tasks themselves |
| `src/ui` | Pixel renderer, console layout, tooltips and the window |
| `tests` | Test binary and Windows Sandbox runner |

## Changelog

Versions follow [Semantic Versioning](https://semver.org). See [CHANGELOG.md](CHANGELOG.md) for every release.

## License

Released under the [MIT License](LICENSE). You are free to use, change and share the code, including in commercial work, as long as the copyright notice and license text stay with it.
