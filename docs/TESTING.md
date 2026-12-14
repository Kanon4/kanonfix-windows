# KanonFix 2.4.1 test guide

## Disposable Windows Sandbox

The servicing suite checks that only a pending restart defers WinSxS, checks structured update errors and the five-minute threshold, and cancels a run with a live test child. The child must return its own exit code and the next task must be cancelled. The optional CleanupTest runs the actual WINSXS task inside the disposable guest. Inspect cleanup.log for the underlying DISM result. A recorded skip or explained failure exercises result handling without proving a successful cleanup.

Use a Windows host with Windows Sandbox and the wsb command, Visual Studio 2026 C++ tools and the Windows SDK. The script builds the x64 release and a separate console test binary. Only the test binary accepts test switches. The portable application does not expose an unattended repair command.

```powershell
.\tests\Sandbox.ps1
.\tests\Sandbox.ps1 -FullScan -ServiceTests
.\tests\Sandbox.ps1 -CleanupTest
```

The runner creates a new instance with networking, clipboard sharing and GPU virtualization disabled. It maps a read-only binary directory and a new writable result directory. It closes that instance in a finally block. Results stay in the unique obj subdirectory printed at exit.

- Disk fixtures cover letter, GUID and device mappings, duplicate repair requests and ambiguous or reassigned targets. DISM fixtures distinguish unavailable sources from access errors.
- Basic checks use synthetic task outcomes for ordering, critical disk health, failed restore, repair dependencies, verification, overlap rejection and cancellation. They also check invalid selection, escaping and missing event logs.
- UI checks validate eight SCAN and eight FIX rows and seven rows per other page, Arabic help availability, drawer geometry, animation reversal, Escape, Tab and pointer input. The release test starts the actual application, opens the drawer and exits. The simulated crash and shutdown frames capture the native Arabic layer. Other PPM frames show the base pixel renderer. Tests check lookup and bilingual coverage for all 552 entries.
- File checks create two throwaway files and verify that a 24-hour threshold preserves the recent one.
- Routine tests simulate all 17 selections with auto-repair enabled and check all three restored repair links. File fixtures cover lock handling, dump age and both kernel header formats, backup rotation and large CBS logs. The wizard test exercises cancellation, Recovery handoff without a user token, and the ISO option without mounted media. It does not start a reinstall. Update history fixtures cover repeated failures, a later success and missing IDs. The test binary supports --read-update-history for a read-only summary without running the other suites.
- Quick diagnostics attempt 20 tasks. Tests force scan-only for real diagnostic tasks. The full set adds DISM, SFC and an online disk scan. Servicing checks can take several minutes. A completed run can include findings, unavailable hardware, warnings and skips. Read the task-level results.
- Service tests explicitly restart or start Windows Audio, Spooler and FontCache and flush DNS in the guest. Review each individual result. Only run them in a disposable guest.

## What the tests do not prove

The sandbox test process runs as SYSTEM on a non-interactive desktop. Physical storage counters, ordinary user tokens, Wi-Fi, USB devices, Defender data and desktop shell services can be absent. Offline tests cannot confirm successful downloads, live driver matching, installation or rollback.

Use a separate recoverable Windows 10 and Windows 11 VM with representative user profiles for the remaining cases. Keep a known-good snapshot outside the application. Check these items before a public release.

- Verify scaling, screen readers, long translations, multiple displays and non-English system tools.
- Confirm installation source selection, restore point behavior, disk checks after reboot and memory diagnostics across restarts.
- Exercise positive cases for per-user cleanup, Downloads, crash dumps, Store, driver selection and winget. Check cancellation, system shutdown and unavailable packages.
- Confirm service state restoration, real device health, Wi-Fi and gateway readings, user-specific report permissions and rollback requirements.
- Check performance against the same machine, disk and task plan. Frame scheduling and fewer redraws alone cannot predict wall-clock scan speed.
- Arrange independent security review and signing before publishing. No automated test proves absence of security defects.

The app supports manual check selection recall and an entry point to the Windows recovery wizard. Network configuration is logged for review. No saved commands are replayed. This is not a universal rollback system.
