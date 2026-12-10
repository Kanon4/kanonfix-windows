<p align="center">
  <img src="docs/images/hero.png" alt="KanonFix main screen" width="672">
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

KanonFix runs the standard Windows repair tools in the right order and reads their results for you. DISM, SFC, CHKDSK, Windows Update, Defender and winget all sit behind one list of checkboxes. Every run is logged, and every task explains itself in English and Arabic.

It opens with a routine repair already selected: every scan plus a light cleanup and network refresh. Press START and that is all most people need. When a scan finds a problem, the matching repair joins the same run on its own, after a restore point is created.

## Download

Get `KanonFix.exe` from the [latest release](../../releases/latest). It is a single portable file with no installer, and it asks for administrator rights when it starts.

The release is not code-signed yet, so SmartScreen may warn you. Choose More info, then Run anyway. Each release lists the file's SHA-256 hash, which you can check with:

```powershell
Get-FileHash .\KanonFix.exe -Algorithm SHA256
```

## Tasks

| Page | Tasks |
|---|---|
| SCAN | DISM component store check, SFC verify, online disk scan, SMART drive health, disk errors in the event log, driver problems, blue screen history |
| FIX | Restore point, DISM repair (Windows Update or a mounted ISO), SFC repair, disk repair at restart, Windows Update reset, icon cache rebuild, memory test |
| CLEAN | User temp, Windows temp, Windows Update cache, WinSxS cleanup, recycle bin, crash reports, Delivery Optimization cache |
| NET+ | Network stack reset, DNS flush, clock sync, Defender update and quick scan, driver updates, app updates with winget |

Tasks that need the internet are locked while the computer is offline. Tasks that finish after a restart carry a restart badge.

<p align="center">
  <img src="docs/images/help.png" alt="Task help in English and Arabic" width="49%">
  <img src="docs/images/fix-page.png" alt="FIX page" width="49%">
</p>

## Controls

| Action | Mouse | Keyboard |
|---|---|---|
| Move through the list | D-pad | Arrow keys |
| Tick a task | Click the row, or A | Z or Space |
| Help for a task | `?`, or B | X or F1 |
| Change page | L and R, or the arrows by the page name | Q and E, Page Up and Page Down |
| Run the ticked tasks | START | Enter |
| Close a popup | Its X, or any button | Esc |

Hover over anything for a short description. Right-click the device for the log, the routine selection, auto-repair and always-on-top. The small dot under R closes the program.

## Logs

Each run writes a log to `C:\ProgramData\KanonFix\Logs`. Open the latest one from the right-click menu. When SFC finds files it cannot repair, it also leaves `sfcdetails.txt` on your desktop.

## Security

KanonFix runs elevated, so it is built to stay safe in places other programs can write to. Libraries load from System32 only. winget runs only from its installed package. Your own folders are cleaned with your own rights, and no cleaner follows a junction or link. The only network request it makes on its own is the standard Windows connectivity check to `www.msftconnecttest.com`.

Found a vulnerability? Please report it privately through [GitHub security advisories](../../security/advisories/new) rather than a public issue.

## Building

Requirements: Visual Studio 2026 with the Desktop development with C++ workload (v145 toolset) and Windows SDK 10.0.26100.

```powershell
msbuild KanonFix.sln /p:Configuration=Release /p:Platform=x64
```

The executable is written to `bin\Release\KanonFix.exe`. The code is plain Win32 and C++20 with no third-party dependencies.

| Folder | Contents |
|---|---|
| `src/app` | Version information |
| `src/core` | Task model, catalog, runner, connectivity and logging |
| `src/platform` | Windows wrappers: processes, DISM, WMI, event log, services, file cleaning |
| `src/tasks` | The tasks themselves |
| `src/ui` | Pixel renderer, console layout, tooltips and the window |

## Changelog

Versions follow [Semantic Versioning](https://semver.org). See [CHANGELOG.md](CHANGELOG.md) for every release.

## License

Released under the [MIT License](LICENSE). You are free to use, change and share the code, including in commercial work, as long as the copyright notice and license text stay with it.
