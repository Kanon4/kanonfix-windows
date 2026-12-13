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

KanonFix 2.0 is a portable Windows maintenance console. It has 49 tasks, seven pages and English and Arabic help for every row. The compact case stays the same size until you click the lower arrow or press **Tab**.

The seven SCAN checks are selected at launch. Auto-repair is off. Windows may correct an error online during its native disk scan. Cleanup, restarts, driver updates and scheduled volume repair are never added to the default scan. Select only the tasks you need.

<p align="center"><img src="docs/images/drawer.png" alt="KanonFix system readings on the sliding display" width="672"></p>

The VITALS panel samples CPU, memory load and used space on the Windows volume. PLAN previews selections. RESULT shows the status of each requested operation. DETAIL shows supporting readings. Scroll with the wheel or the chevrons. Esc closes help first and then the drawer.

## Download

Get `KanonFix.exe` from the [latest release](../../releases/latest). It is a single portable file with no installer, and it asks for administrator rights when it starts.

Local development builds are unsigned. A published release can differ from this branch. Verify the publisher and compare the SHA-256 digest with an independently trusted value before approving elevation.

```powershell
Get-FileHash .\KanonFix.exe -Algorithm SHA256
```

## Tasks

| Page | Tasks |
|---|---|
| SCAN | DISM component store check, SFC verify, online disk scan, SMART drive health, disk errors in the event log, driver problems, blue screen history |
| CHECK | Top CPU, memory and I/O users, startup programs, volumes and TRIM, temp size, connection settings, IPv4 gateway echo, update errors |
| INSPECT | Downloads, minidumps, power plan, Defender health, restart indicators, hotfix history and shell response |
| TOOLS | Windows Audio, print spooler, Search, Bluetooth and font service recovery, Store cache reset, USB status |
| FIX | Restore point, DISM repair (Windows Update or a mounted ISO), SFC repair, disk repair at restart, Windows Update reset, icon cache rebuild, memory test |
| CLEAN | User temp, Windows temp, Windows Update cache, WinSxS cleanup, recycle bin, crash reports, Delivery Optimization cache |
| NET+ | Network stack reset, DNS flush, clock sync, Defender update and quick scan, driver updates, app updates with winget |

Online-only tasks lock while offline. DISM can use trusted mounted installation media with confirmation. Restart badges mark changes that may require a reboot. **DISK FIX** targets the Windows volume only. Driver updates require individual approval. **APP UPD** can update multiple applications and accept license agreements. Review the confirmation before continuing.

The optional automatic plan can add a restore point, DISM and SFC. Failed restore requests block dependent changes. A critical SMART result pauses heavy work. A warning or missing storage telemetry blocks automatic repairs. Manual selections need separate attention. Choose RESTORE explicitly to gate a manual repair on a restore point. Back up personal data separately. Windows System Restore cannot undo every change.

FILES scans regular files directly inside Downloads. It groups equal sizes and compares SHA-256 digests, with a 4,096-entry and 1 GiB read limit. It never deletes matches. TMP SIZE counts recent and locked files and is not a guarantee of recoverable space. DUMPS reads supported MDMP exception records. BSOD summarizes kernel event codes. Neither identifies a guilty driver with certainty.

<p align="center">
  <img src="docs/images/results.png" alt="Scan results in Windows Sandbox" width="49%">
  <img src="docs/images/details.png" alt="Resource readings in Windows Sandbox" width="49%">
</p>

## Controls

| Action | Mouse | Keyboard |
|---|---|---|
| Slide the display | Lower arrow | Tab |
| Move through the list | D-pad | Arrow keys |
| Tick a task | Click the row, or A | Z or Space |
| Help for a task | `?`, or B | X or F1 |
| Change page | L and R, or the arrows by the page name | Q and E, Page Up and Page Down |
| Run the ticked tasks | START | Enter |
| Close a popup | Its X, or any button | Esc |

Right-click for scan-only selection, previous checks, reports, System Restore, stop or exit. Reloading previous checks restores checkboxes for review. No repair plan is executed on startup. The small dot under R closes the program.

## Logs and privacy

A timestamped log and local HTML, JSON and text summaries are created in `C:\ProgramData\KanonFix\Logs`. Reports include task timings, original observations and restart advice. A warning from an initial check stays in the report even if a later fix succeeds. Some task times overlap. Details in the pixel display are abbreviated. Use the text files for Unicode and long names.

A report can contain device details, process names, file names and network settings. Inspect it before sharing. The previous check selection is stored in `HKCU\Software\KanonFix`. The connection monitor contacts Microsoft's connectivity test. PING sends six echo requests to a local IPv4 gateway. Windows Update, Defender, time service, DISM and winget can use their own network endpoints.

## Security and testing

The program requests administrator rights. New report files restrict access to the running account, Administrators and SYSTEM. Cleaners use handle-relative traversal on fixed local volumes. User-only tasks can skip if the signed-in account is unavailable. The application uses a system DLL search policy and starts tools from known paths. These measures do not guarantee safety on every system.

See [test coverage and limitations](docs/TESTING.md). Report security concerns privately via [GitHub security advisories](../../security/advisories/new).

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
