<#
.SYNOPSIS
    Install (or remove) the scheduled task that keeps <repo>\build-latest on origin/master.

.DESCRIPTION
    Registers "Templar - update local build" for the current user. It runs
    scripts/update_local_build.ps1 from the private worktree build-auto\src, so the updater updates
    itself along with master. It runs at logon and every 10 minutes, with no window
    (conhost --headless), and does nothing when master hasn't moved. No administrator rights needed.

        powershell -ExecutionPolicy Bypass -File scripts\install_local_autobuild.ps1             # install, build now
        powershell -ExecutionPolicy Bypass -File scripts\install_local_autobuild.ps1 -Uninstall  # remove the task

    -Android also builds build-latest\templar-debug.apk, an Android debug build with your own game
    files bundled in (scripts/build_android_local.ps1); add -AndroidInstall to install each new one
    on the device attached over adb. Run the installer again without them to turn that off.

        powershell -ExecutionPolicy Bypass -File scripts\install_local_autobuild.ps1 -Android -AndroidInstall

    -Uninstall leaves build-latest\ (your last build) and build-auto\ (sources and build cache) in
    place; delete them by hand if you want the space back.
#>
[CmdletBinding()]
param(
    [string]$Repo,
    [int]$Minutes = 10,
    [switch]$Uninstall,
    [switch]$Android,
    [switch]$AndroidInstall
)

$ErrorActionPreference = 'Stop'
$taskName = 'Templar - update local build'

if ($Uninstall) {
    if (Get-ScheduledTask -TaskName $taskName -ErrorAction SilentlyContinue) {
        Unregister-ScheduledTask -TaskName $taskName -Confirm:$false
        Write-Host "Removed the '$taskName' task. build-latest\ and build-auto\ are left as they are."
    } else {
        Write-Host "No '$taskName' task is installed."
    }
    exit 0
}

if (-not $Repo) {
    $here = Split-Path -Parent $PSScriptRoot
    $common = (& git -C $here rev-parse --path-format=absolute --git-common-dir).Trim()
    $Repo = Split-Path -Parent $common
}
$Repo = (Resolve-Path $Repo).Path

# First run builds now and creates build-auto\src, where the task's copy of the updater lives.
$extra = @{}
if ($Android) { $extra.Android = $true }
if ($Android -and $AndroidInstall) { $extra.AndroidInstall = $true }
& (Join-Path $PSScriptRoot 'update_local_build.ps1') -Repo $Repo -Force @extra
if ($LASTEXITCODE -ne 0) { throw "The first build failed; see $Repo\build-auto\update.log" }

$updater = Join-Path $Repo 'build-auto\src\scripts\update_local_build.ps1'
if (-not (Test-Path $updater)) {
    throw "$updater is missing: origin/master doesn't have update_local_build.ps1 yet (merge it first)"
}

$psArgs = "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File `"$updater`" -Repo `"$Repo`""
if ($Android) { $psArgs += ' -Android' }
if ($Android -and $AndroidInstall) { $psArgs += ' -AndroidInstall' }
$action = New-ScheduledTaskAction -Execute 'conhost.exe' -Argument "--headless powershell.exe $psArgs" -WorkingDirectory $Repo
$every = New-ScheduledTaskTrigger -Once -At (Get-Date).AddMinutes(1) -RepetitionInterval (New-TimeSpan -Minutes $Minutes)
$logon = New-ScheduledTaskTrigger -AtLogOn -User "$env:USERDOMAIN\$env:USERNAME"
$settings = New-ScheduledTaskSettingsSet -StartWhenAvailable -MultipleInstances IgnoreNew `
    -ExecutionTimeLimit (New-TimeSpan -Hours 1) -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries
$principal = New-ScheduledTaskPrincipal -UserId "$env:USERDOMAIN\$env:USERNAME" -LogonType Interactive -RunLevel Limited

Register-ScheduledTask -TaskName $taskName -Action $action -Trigger @($every, $logon) -Settings $settings `
    -Principal $principal -Description "Builds origin/master into $Repo\build-latest when it changes." -Force | Out-Null

Write-Host ""
Write-Host "Installed '$taskName' (every $Minutes minutes and at logon)."
Write-Host "  Game:  $Repo\build-latest\templar.exe   (BUILD_INFO.txt says which commit)"
if ($Android) { Write-Host "  APK:   $Repo\build-latest\templar-debug.apk   (your game files inside: never share it)" }
Write-Host "  Log:   $Repo\build-auto\update.log"
Write-Host "  Stop:  powershell -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Uninstall"
