#pragma once

#include "core/Task.h"

namespace kf::tasks {
TaskOutcome PatchHistory(TaskContext& context);
TaskOutcome ShellHealth(TaskContext& context);

TaskOutcome Downloads(TaskContext& context);
TaskOutcome Dumps(TaskContext& context);
TaskOutcome PowerPlan(TaskContext& context);
TaskOutcome Protection(TaskContext& context);
TaskOutcome BootState(TaskContext& context);

TaskOutcome AudioFix(TaskContext& context);
TaskOutcome PrintFix(TaskContext& context);
TaskOutcome SearchFix(TaskContext& context);
TaskOutcome BluetoothFix(TaskContext& context);
TaskOutcome FontFix(TaskContext& context);
TaskOutcome StoreFix(TaskContext& context);
TaskOutcome UsbCheck(TaskContext& context);

TaskOutcome Performance(TaskContext& context);
TaskOutcome Startup(TaskContext& context);
TaskOutcome Volumes(TaskContext& context);
TaskOutcome SpacePreview(TaskContext& context);
TaskOutcome LinkCheck(TaskContext& context);
TaskOutcome Gateway(TaskContext& context);
TaskOutcome UpdateRepair(TaskContext& context);
TaskOutcome UpdatesCheck(TaskContext& context);


TaskOutcome ScanComponentStore(TaskContext& context);
TaskOutcome VerifySystemFiles(TaskContext& context);
TaskOutcome ScanSystemDrive(TaskContext& context);
TaskOutcome ReadDriveHealth(TaskContext& context);
TaskOutcome ReviewDiskEvents(TaskContext& context);
TaskOutcome ReviewDrivers(TaskContext& context);
TaskOutcome ReviewCrashes(TaskContext& context);
TaskOutcome ReviewShutdowns(TaskContext& context);

TaskOutcome CreateRestorePoint(TaskContext& context);
TaskOutcome RepairComponentStore(TaskContext& context);
TaskOutcome RepairSystemFiles(TaskContext& context);
TaskOutcome ScheduleDiskRepair(TaskContext& context);
TaskOutcome ResetWindowsUpdate(TaskContext& context);
TaskOutcome RebuildIconCache(TaskContext& context);
TaskOutcome ScheduleMemoryTest(TaskContext& context);

TaskOutcome CleanUserTemp(TaskContext& context);
TaskOutcome CleanWindowsTemp(TaskContext& context);
TaskOutcome CleanUpdateCache(TaskContext& context);
TaskOutcome CleanComponentStore(TaskContext& context);
TaskOutcome EmptyRecycleBin(TaskContext& context);
TaskOutcome CleanCrashReports(TaskContext& context);
TaskOutcome CleanDeliveryOptimization(TaskContext& context);

TaskOutcome ResetNetworkStack(TaskContext& context);
TaskOutcome FlushDns(TaskContext& context);
TaskOutcome SyncClock(TaskContext& context);
TaskOutcome UpdateDefender(TaskContext& context);
TaskOutcome RunDefenderScan(TaskContext& context);
TaskOutcome UpdateDrivers(TaskContext& context);
TaskOutcome UpdateApps(TaskContext& context);

}
