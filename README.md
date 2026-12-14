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

KanonFix 2.3 is a portable Windows maintenance console. It has 51 tasks, seven pages and English and Arabic help for every row. The compact case stays the same size until you click the lower arrow or press **Tab**.

**Routine repair** starts with six items checked across pages. Press START and review the changes. EVENTS checks disk events, VOLUMES checks free space, WU CHECK reviews update history, and REBOOT checks pending restart flags. TEMP deletes user temp files last written more than 24 hours ago. DNS clears the resolver cache. Duration depends on the number of files and events. Opening the app alone changes nothing.

Right-click for **Full scan + auto-repair** or **Scan only** to select all eight SCAN items. Only the full plan enables automatic repairs for that selection. Windows may correct an error online during its native disk scan. Use stable power during repairs.

### When Windows Update fails with 0x800F081F

WU CHECK reviews up to 500 recent installation results over 30 days. A later success for the same update GUID clears an earlier failure. A newer cumulative update with a different GUID may supersede an older entry. Confirm the current result in Windows Update. A clean DISM check alone cannot verify that the update installed.

Right-click **Windows Update repair** to select only WU FIX. Review PLAN and press START. Choose a method in the bilingual dialog.

- **Windows 11 Recovery** requests the Recovery settings page under the signed-in user's token. Under **Fix problems using Windows Update**, choose **Reinstall now** when ready. This [Microsoft repair option](https://support.microsoft.com/en-us/windows/deployment/install-upgrade/fix-issues-by-reinstalling-the-current-version-of-windows) preserves apps, settings and files. Avoid Reset PC. Availability varies with Windows version and policy. Back up important data first, use stable power and internet, and wait for other updates to finish.
- **Use a mounted ISO** uses DISM with LimitAccess and an explicit WIM or ESD index after confirmation. Mount only trusted media. The app requires matching edition, architecture and build. Check language and patch level yourself against [Microsoft's repair source requirements](https://learn.microsoft.com/en-us/windows-hardware/manufacture/desktop/configure-a-windows-repair-source). Activity checks can defer this operation. A successful command triggers component verification unless a restart is needed.

Retry the update in Settings and confirm installation. Opening Settings or running a component repair does not mark the update installed. No automatic reinstall, reset, reboot or cache purge is triggered by history.

<p align="center"><img src="docs/images/drawer.png" alt="KanonFix system readings on the sliding display" width="672"></p>

The VITALS panel samples CPU, memory load and used space on the Windows volume. PLAN previews selections. RESULT shows the status of each requested operation. DETAIL shows supporting readings. GUIDE opens after a warning or failure. Press F2 to reopen it. Use the arrows or wheel to switch between English and Arabic guidance cards. Scroll with the wheel or the chevrons. Esc closes help first and then the drawer.

## Understanding a warning

BSOD reads WER 1001. SHUTDOWN reads Kernel-Power 41 separately and excludes entries with a known nonzero bug check. Event 41 records a restart following an unclean shutdown. Its timestamp can differ from the actual interruption. A zero code does not prove a power outage. Neither history check queues a repair. Only repairable DISM and SFC findings request automatic work. The queue runs after the checks, subject to storage, restart, restore and component health gates.

The offline dictionary contains 552 unique identifiers, including live dump values, from Windows SDK 10.0.26100, [Microsoft win32metadata](https://github.com/microsoft/win32metadata/blob/main/generation/WinSDK/RecompiledIdlHeaders/shared/bugcodes.h) and [Microsoft Learn](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/bug-check-code-reference2). Current SDK names take precedence when historical references differ. Unrecognized numeric codes are retained. Some codes share category guidance. Advice indicates what to check, without assigning blame to a component. See [0x1CA](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/bug-check-0x1ca--synthetic-watchdog-timeout) and [Event 41](https://learn.microsoft.com/en-us/troubleshoot/windows-client/performance/event-id-41-restart).

## Download

Get `KanonFix.exe` from the [latest release](../../releases/latest). It is a single portable file with no installer, and it asks for administrator rights when it starts.

Local development builds are unsigned. A published release can differ from this branch. Verify the publisher and compare the SHA-256 digest with an independently trusted value before approving elevation.

```powershell
Get-FileHash .\KanonFix.exe -Algorithm SHA256
```

## Tasks

| Page | Tasks |
|---|---|
| SCAN | DISM component store check, SFC verify, online disk scan, SMART drive health, disk errors in the event log, driver problems, blue screen history (90 days), unexpected restarts without a known stop code (30 days) |
| CHECK | Top CPU, memory and I/O users, startup programs, volumes and TRIM, temp size, connection settings, IPv4 gateway echo, update errors |
| INSPECT | Downloads, minidumps, power plan, Defender health, restart indicators, hotfix history and shell response |
| TOOLS | Windows Audio, print spooler, Search, Bluetooth and font service recovery, Store cache reset, USB status |
| FIX | Restore point, DISM repair (Windows Update or a mounted ISO), SFC repair, disk repair at restart, Windows Update reset, icon cache rebuild, memory test, Windows Update repair |
| CLEAN | User temp, Windows temp, Windows Update cache, WinSxS cleanup, recycle bin, crash reports, Delivery Optimization cache |
| NET+ | Network stack reset, DNS flush, clock sync, Defender update and quick scan, driver updates, app updates with winget |

Online-only tasks lock while offline. DISM can use trusted mounted installation media with confirmation. Restart badges mark changes that may require a reboot. **DISK FIX** targets the Windows volume only. Driver updates require individual approval. **APP UPD** can update multiple applications and accept license agreements. Review the confirmation before continuing.

The full automatic scan can add a restore point, DISM and SFC. Failed restore requests block dependent changes. A critical SMART result pauses heavy work. A warning or missing storage telemetry blocks automatic repairs. Manual selections need separate attention. Choose RESTORE explicitly to gate a manual repair on a restore point. Back up personal data separately. Windows System Restore cannot undo every change.

FILES scans regular files directly inside Downloads. It groups equal sizes and compares SHA-256 digests, with a 4,096-entry and 1 GiB read limit. It never deletes matches. TMP SIZE counts recent and locked files and is not a guarantee of recoverable space. DUMPS reads supported MDMP exception records. BSOD summarizes kernel event codes. Neither identifies a guilty driver with certainty.

<p align="center">
  <img src="docs/images/guide-stop.png" alt="Example stop guidance" width="49%">
  <img src="docs/images/guide-shutdown.png" alt="Example shutdown guidance" width="49%">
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
