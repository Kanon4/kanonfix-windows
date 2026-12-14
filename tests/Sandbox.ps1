# Windows Sandbox integration test. Only the two newly created test directories are shared.
[CmdletBinding()]
param(
    [switch]$FullScan,
    [switch]$CleanupTest,
    [switch]$ServiceTests
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$session = Join-Path $repo ('obj\Sandbox-' + [guid]::NewGuid().ToString('N'))
$inputDir = Join-Path $session 'Binaries'
$resultDir = Join-Path $session 'Results'
New-Item -ItemType Directory -Path $inputDir,$resultDir | Out-Null
Get-Command wsb.exe -ErrorAction Stop | Out-Null
& (Join-Path $PSScriptRoot 'Build.cmd')
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
foreach ($binary in 'KanonFix.exe','check.exe') {
    Copy-Item -LiteralPath (Join-Path $repo "bin\Release\$binary") -Destination $inputDir
}

$config = '<Configuration><Networking>Disable</Networking><ClipboardRedirection>Disable</ClipboardRedirection><VGpu>Disable</VGpu></Configuration>'
$vm = wsb.exe start --raw -c $config | ConvertFrom-Json
if ($LASTEXITCODE -ne 0 -or !$vm.Id) { throw 'Unable to create disposable Windows Sandbox' }
$vmId = [guid]$vm.Id
try {
    wsb.exe share --id $vmId -f $inputDir -s C:\KFTest
    if ($LASTEXITCODE -ne 0) { throw 'Cannot mount read-only input' }
    wsb.exe share --id $vmId -f $resultDir -s C:\KFResults -w
    if ($LASTEXITCODE -ne 0) { throw 'Cannot mount result folder' }
    $modes = @('ui','release','fixtures','servicing','routine','quick')
    if ($ServiceTests) { $modes += 'sandbox-services' }
    if ($FullScan) { $modes += 'scan' }
    if ($CleanupTest) { $modes = @('sandbox-cleanup') + $modes }
    foreach ($mode in $modes) {
        Write-Host "Running $mode inside Windows Sandbox"
        $command = "cmd.exe /c cd /d C:\KFResults && C:\KFTest\check.exe --$mode >C:\KFResults\$mode.txt 2>&1"
        wsb.exe exec --id $vmId -r System -c $command
        $code = $LASTEXITCODE
        $result = Get-Content -LiteralPath (Join-Path $resultDir "$mode.txt")
        $result | Write-Output
        $marker = switch ($mode) {
            'ui' { 'PASS pointer closes tray' }
            'release' { 'PASS release closes' }
            'sandbox-cleanup' { 'PASS guest cleanup result recorded' }
            'routine' { 'PASS missing media or busy guard blocks DISM' }
            'servicing' { 'PASS servicing stop preserves child' }
            'fixtures' { 'PASS age filter preserves recent files' }
            'sandbox-services' { 'PASS services completed' }
            default { 'PASS reports saved' }
        }
        if ($code -ne 0 -or ($result -match '^FAIL ') -or $result -notcontains $marker) {
            throw "Failed suite $mode"
        }
        if ($mode -eq 'sandbox-cleanup') {
            $log = $result[-2]
            if ($log -notmatch '^C:\\ProgramData\\KanonFix\\Logs\\run-[0-9-]+\.log$') { throw 'Unexpected log location' }
            wsb.exe exec --id $vmId -r System -c "cmd.exe /c copy $log C:\KFResults\cleanup.log"
            if ($LASTEXITCODE -ne 0) { throw 'Cleanup log copy failed' }
        }
        if ($mode -in @('quick','scan')) {
            $log = $result[-1]
            if ($log -notmatch '^C:\\ProgramData\\KanonFix\\Logs\\run-[0-9-]+\.log$') { throw 'Unexpected log location' }
            $prefix = $log.Substring(0,$log.Length-4)
            foreach ($ext in 'json','html','txt') {
                wsb.exe exec --id $vmId -r System -c "cmd.exe /c copy $prefix.$ext C:\KFResults\$mode-report.$ext"
                if ($LASTEXITCODE -ne 0) { throw 'Report copy failed' }
            }
            $report = Get-Content -LiteralPath (Join-Path $resultDir "$mode-report.json") -Raw -Encoding UTF8 | ConvertFrom-Json
            $expected = if ($mode -eq 'quick') { 20 } else { 23 }
            if ($report.tasks.Count -ne $expected -or ($report.tasks | Where-Object automatic)) {
                throw 'Unexpected scan plan'
            }
        }
    }
} finally {
    wsb.exe stop --id $vmId
    Write-Host "Test results saved in $resultDir"
}
