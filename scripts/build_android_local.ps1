<#
.SYNOPSIS
    Build a local Android debug APK with your own copy of the game bundled in, and optionally
    install it on a connected device.

.DESCRIPTION
    Runs `gradlew assembleDebug -PgameData=<folder>` in android\. The debug APK carries the game's
    STATIC, USECODE, SOUND and FLICS folders from your install, and a fresh install imports them on
    first start without the file picker. Updating with `adb install -r` keeps the app's data, so
    the import only happens again after an uninstall or "Clear storage".

    The APK holds your game files: it is for your own devices only. Never share it. The bundling
    is debug-only and refused in CI (android\app\build.gradle), so release builds never carry it.

        powershell -ExecutionPolicy Bypass -File scripts\build_android_local.ps1 -Install

    The APK is copied to <repo>\build-latest\templar-debug.apk (gitignored).

.PARAMETER GameData
    The game's install folder (default: $env:TEMPLAR_GAME_DIR, then the GOG install found in the
    registry).
.PARAMETER Install
    Install on the connected device with adb (exactly one device must be attached).
.PARAMETER Clean
    With -Install: uninstall first. Needed when the installed app is signed with another key (a
    release build); this deletes the app's saves on the device.
.PARAMETER Abi
    arm64-v8a (phones, the default) or x86_64 (emulator). Comma separated for both.
.PARAMETER Out
    Where to copy the APK (default <repo>\build-latest\templar-debug.apk).
.PARAMETER NoDaemon
    Pass --no-daemon to Gradle (the scheduled local build uses this).
#>
[CmdletBinding()]
param(
    [string]$GameData,
    [switch]$Install,
    [switch]$Clean,
    [string]$Abi = 'arm64-v8a',
    [string]$Out,
    [switch]$NoDaemon
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$android = Join-Path $repo 'android'
$package = 'io.github.illum1nerdi.templar'

function Find-GameData {
    if ($env:TEMPLAR_GAME_DIR -and (Test-Path (Join-Path $env:TEMPLAR_GAME_DIR 'STATIC'))) {
        return $env:TEMPLAR_GAME_DIR
    }
    # GOG Galaxy and the offline installer both record the install path here.
    foreach ($key in 'HKLM:\SOFTWARE\WOW6432Node\GOG.com\Games\1207658933', 'HKLM:\SOFTWARE\GOG.com\Games\1207658933') {
        $p = (Get-ItemProperty -Path $key -Name path -ErrorAction SilentlyContinue).path
        if ($p -and (Test-Path (Join-Path $p 'STATIC'))) { return $p }
    }
    return $null
}

function Find-Sdk {
    foreach ($p in $env:ANDROID_HOME, $env:ANDROID_SDK_ROOT, (Join-Path $env:LOCALAPPDATA 'Android\Sdk')) {
        if ($p -and (Test-Path (Join-Path $p 'platforms'))) { return $p }
    }
    return $null
}

function Find-Adb([string]$sdk) {
    $cmd = Get-Command adb -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    if ($sdk) {
        $p = Join-Path $sdk 'platform-tools\adb.exe'
        if (Test-Path $p) { return $p }
    }
    throw 'adb not found (install the Android SDK platform-tools or put adb on PATH)'
}

function Invoke-Native([string]$exe, [string[]]$argv) {
    # Windows PowerShell turns a native program's stderr lines into errors; only the exit code counts.
    $ErrorActionPreference = 'Continue'
    & $exe @argv 2>&1 | ForEach-Object { "$_" }
}

if (-not $GameData) { $GameData = Find-GameData }
if (-not $GameData) {
    throw 'Game data not found: pass -GameData <the game''s install folder> or set TEMPLAR_GAME_DIR'
}
$GameData = (Resolve-Path $GameData).Path

$sdk = Find-Sdk
if (-not $sdk) { throw 'Android SDK not found: set ANDROID_HOME' }
$env:ANDROID_HOME = $sdk
if (-not $Out) { $Out = Join-Path $repo 'build-latest\templar-debug.apk' }

Write-Host "Building the debug APK ($Abi) with the game from $GameData"
$gradleArgs = @('assembleDebug', "-PgameData=$GameData", "-Pabis=$Abi")
if ($NoDaemon) { $gradleArgs = @('--no-daemon') + $gradleArgs }
Push-Location $android
try {
    Invoke-Native (Join-Path $android 'gradlew.bat') $gradleArgs | ForEach-Object { Write-Host $_ }
    $code = $LASTEXITCODE
} finally {
    Pop-Location
}
if ($code -ne 0) { throw "Gradle failed (exit $code)" }

$apk = Join-Path $android 'app\build\outputs\apk\debug\app-debug.apk'
New-Item -ItemType Directory -Force (Split-Path -Parent $Out) | Out-Null
Copy-Item -LiteralPath $apk -Destination $Out -Force
Write-Host ('APK: {0} ({1:n0} MB)' -f $Out, ((Get-Item $Out).Length / 1MB))

if ($Install) {
    $adb = Find-Adb $sdk
    $devices = @(Invoke-Native $adb @('devices') | Where-Object { $_ -match '^\S+\s+device$' })
    if ($devices.Count -eq 0) { throw 'No device attached (adb devices lists none)' }
    if ($devices.Count -gt 1 -and -not $env:ANDROID_SERIAL) { throw 'More than one device attached; set ANDROID_SERIAL to pick one' }
    if ($Clean) {
        Write-Host "Uninstalling $package (deletes its data on the device)"
        Invoke-Native $adb @('uninstall', $package) | ForEach-Object { Write-Host $_ }
    }
    Write-Host 'Installing (adb install -r keeps the app''s data and imported game)'
    $result = @(Invoke-Native $adb @('install', '-r', $Out))
    $result | ForEach-Object { Write-Host $_ }
    if ($LASTEXITCODE -ne 0) {
        if ($result -match 'INSTALL_FAILED_UPDATE_INCOMPATIBLE') {
            throw 'The installed app is signed with another key (a release build?). Run again with -Clean to replace it (deletes its saves on the device).'
        }
        throw "adb install failed (exit $LASTEXITCODE)"
    }
}
