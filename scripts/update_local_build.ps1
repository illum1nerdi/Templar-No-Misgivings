<#
.SYNOPSIS
    Keep a ready-to-run Windows build of origin/master in <repo>\build-latest.

.DESCRIPTION
    Fetches origin/master and, when it has moved since the last build, checks it out in a private
    worktree (<repo>\build-auto\src), builds it there with MSYS2 MinGW64, and copies templar.exe,
    ultima8.dat and every MinGW DLL the program needs (found by walking objdump's DLL imports) into
    <repo>\build-latest. Your own checkout, branch and uncommitted changes are never touched:
    the only change to the main repository is `git fetch`.

    build-latest is updated in place: files you add there (portable.txt, a data folder) are kept,
    and only files an earlier run copied in are removed when a build stops needing them. If the
    game is running from build-latest the update waits for the next run.

    scripts/install_local_autobuild.ps1 runs this every 10 minutes and at logon; it can also be run
    by hand. Both build-auto\ and build-latest\ match .gitignore's /build*/ rule.

.PARAMETER Repo
    The main checkout (default: the repository this script sits in, or the one that owns its worktree).
.PARAMETER Force
    Build even if build-latest already has origin/master.
.PARAMETER MsysRoot
    MSYS2 install folder (default C:\msys64).
.PARAMETER Android
    Also build an Android debug APK with your own game files bundled in, as
    build-latest\templar-debug.apk (scripts/build_android_local.ps1; needs the Android SDK and the
    game's install folder in TEMPLAR_GAME_DIR or GOG's registry entry). Local only: never share it.
.PARAMETER AndroidInstall
    With -Android: install each new APK on the device attached over adb, if there is one.
#>
[CmdletBinding()]
param(
    [string]$Repo,
    [switch]$Force,
    [string]$MsysRoot = 'C:\msys64',
    [switch]$Android,
    [switch]$AndroidInstall
)

$ErrorActionPreference = 'Stop'

if (-not $Repo) {
    # This script runs from build-auto\src\scripts (the worktree) or from a normal checkout.
    $here = Split-Path -Parent $PSScriptRoot
    $common = (& git -C $here rev-parse --path-format=absolute --git-common-dir).Trim()
    $Repo = Split-Path -Parent $common
}
$Repo = (Resolve-Path $Repo).Path
$auto = Join-Path $Repo 'build-auto'
$src = Join-Path $auto 'src'
$bld = Join-Path $auto 'build'
$out = Join-Path $Repo 'build-latest'
$log = Join-Path $auto 'update.log'
$mingw = Join-Path $MsysRoot 'mingw64\bin'
New-Item -ItemType Directory -Force $auto | Out-Null

function Write-Log([string]$msg) {
    $line = '{0:yyyy-MM-dd HH:mm:ss}  {1}' -f (Get-Date), $msg
    Add-Content -Path $log -Value $line -Encoding utf8
    Write-Host $line
}

# Keep the log short.
if ((Test-Path $log) -and (Get-Item $log).Length -gt 512KB) {
    $tail = Get-Content $log -Tail 400
    Set-Content -Path $log -Value $tail -Encoding utf8
}

# One run at a time (a build can outlast the 10 minute schedule).
$lockPath = Join-Path $auto 'update.lock'
try {
    $lock = [System.IO.File]::Open($lockPath, 'OpenOrCreate', 'ReadWrite', 'None')
} catch {
    Write-Host 'Another update is running; skipping.'
    exit 0
}

function Invoke-Native([string]$exe, [string[]]$argv, [string]$what) {
    # Windows PowerShell turns a native program's stderr lines into errors; only the exit code counts.
    $ErrorActionPreference = 'Continue'
    $output = & $exe @argv 2>&1 | ForEach-Object { "$_" }
    if ($LASTEXITCODE -ne 0) {
        $output | Select-Object -Last 40 | ForEach-Object { Write-Log "    $_" }
        throw "$what failed (exit $LASTEXITCODE)"
    }
    return $output
}

try {
    if (-not (Test-Path (Join-Path $mingw 'cmake.exe'))) {
        throw "MSYS2 MinGW64 not found at $mingw (install cmake, ninja, gcc, sdl3 there)"
    }
    $env:PATH = "$mingw;$env:PATH"

    Invoke-Native git @('-C', $Repo, 'fetch', '--quiet', 'origin', 'master') 'git fetch' | Out-Null
    $sha = (Invoke-Native git @('-C', $Repo, 'rev-parse', 'origin/master') 'git rev-parse').Trim()

    $infoPath = Join-Path $out 'BUILD_INFO.txt'
    $apkPath = Join-Path $out 'templar-debug.apk'
    $apkInfoPath = Join-Path $out 'templar-debug.apk.txt'
    $winCurrent = -not $Force -and (Test-Path $infoPath) -and ((Get-Content $infoPath -TotalCount 1) -eq "commit $sha")
    $apkCurrent = -not $Android -or (-not $Force -and (Test-Path $apkInfoPath) -and ((Get-Content $apkInfoPath -TotalCount 1) -eq "commit $sha"))
    if ($winCurrent -and $apkCurrent) {
        exit 0   # already current: stay quiet
    }
    Write-Log "origin/master is $($sha.Substring(0, 9)); building"

    # Private worktree pinned to origin/master (detached, so no branch of yours moves).
    if (-not (Test-Path (Join-Path $src '.git'))) {
        if (Test-Path $src) { Remove-Item -Recurse -Force $src }
        Invoke-Native git @('-C', $Repo, 'worktree', 'prune') 'git worktree prune' | Out-Null
        Invoke-Native git @('-C', $Repo, 'worktree', 'add', '--detach', '--force', $src, $sha) 'git worktree add' | Out-Null
    } else {
        Invoke-Native git @('-C', $src, 'checkout', '--quiet', '--detach', '--force', $sha) 'git checkout' | Out-Null
        Invoke-Native git @('-C', $src, 'clean', '-fdq') 'git clean' | Out-Null
    }

    if (-not $winCurrent) {
        if (-not (Test-Path (Join-Path $bld 'build.ninja'))) {
            Invoke-Native cmake @('-S', $src, '-B', $bld, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release') 'cmake configure' | Out-Null
        }
        $t0 = Get-Date
        Invoke-Native cmake @('--build', $bld) 'build' | Out-Null
        Write-Log ('built in {0:n0}s' -f ((Get-Date) - $t0).TotalSeconds)

        # The files a standalone folder needs: the program, its data file, and the DLL closure that
        # lives in MinGW's bin (Windows' own DLLs aren't there, so they're left out naturally).
        $exe = Join-Path $bld 'templar.exe'
        $files = [ordered]@{ 'templar.exe' = $exe; 'ultima8.dat' = (Join-Path $bld 'ultima8.dat') }
        $queue = New-Object System.Collections.Queue
        $queue.Enqueue($exe)
        while ($queue.Count) {
            $bin = $queue.Dequeue()
            $imports = Invoke-Native objdump @('-p', $bin) "objdump $bin" |
                Where-Object { $_ -match 'DLL Name:\s*(\S+)' } | ForEach-Object { $Matches[1] }
            foreach ($dll in $imports) {
                $path = Join-Path $mingw $dll
                if (-not $files.Contains($dll) -and (Test-Path $path)) {
                    $files[$dll] = $path
                    $queue.Enqueue($path)
                }
            }
        }

        # Copy in place. If templar.exe is open the copy fails: leave BUILD_INFO alone so the next
        # run tries again.
        New-Item -ItemType Directory -Force $out | Out-Null
        $manifestPath = Join-Path $out '.autobuild-files'
        try {
            foreach ($name in $files.Keys) {
                Copy-Item -LiteralPath $files[$name] -Destination (Join-Path $out $name) -Force
            }
            $copied = $true
        } catch {
            Write-Log "build-latest is in use (is the game running?); will retry next run"
            $copied = $false
        }
        if ($copied) {
            if (Test-Path $manifestPath) {
                foreach ($old in Get-Content $manifestPath) {
                    if ($old -and -not $files.Contains($old)) {
                        Remove-Item -LiteralPath (Join-Path $out $old) -Force -ErrorAction SilentlyContinue
                    }
                }
            }
            Set-Content -Path $manifestPath -Value @($files.Keys) -Encoding utf8

            $subject = (Invoke-Native git @('-C', $src, 'log', '-1', '--format=%s (%cd)', '--date=format:%Y-%m-%d %H:%M') 'git log').Trim()
            Set-Content -Path $infoPath -Encoding utf8 -Value @(
                "commit $sha",
                "master: $subject",
                ('built:  {0:yyyy-MM-dd HH:mm}' -f (Get-Date)),
                "files:  $(@($files.Keys) -join ', ')"
            )
            Write-Log "build-latest updated: $subject"
        }
    }

    # Android debug APK with your game bundled (opt-in, local only). A failed build is logged and
    # retried when master moves, not every run.
    if (-not $apkCurrent) {
        $apkArgs = @('-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File',
            (Join-Path $src 'scripts\build_android_local.ps1'), '-NoDaemon', '-Out', $apkPath)
        $installed = ''
        if ($AndroidInstall) {
            $adbCmd = Get-Command adb -ErrorAction SilentlyContinue
            $adb = if ($adbCmd) { $adbCmd.Source } else { Join-Path $env:LOCALAPPDATA 'Android\Sdk\platform-tools\adb.exe' }
            $attached = @()
            if (Test-Path $adb) {
                $attached = @(Invoke-Native $adb @('devices') 'adb devices' | Where-Object { $_ -match '^\S+\s+device$' })
            }
            if ($attached.Count -eq 1) {
                $apkArgs += '-Install'
                $installed = ' and installed it'
            } else {
                Write-Log "templar-debug.apk won't be installed: $($attached.Count) devices attached"
            }
        }
        $t0 = Get-Date
        try {
            Invoke-Native powershell.exe $apkArgs 'Android build' | Out-Null
            Set-Content -Path $apkInfoPath -Encoding utf8 -Value @("commit $sha", ('built:  {0:yyyy-MM-dd HH:mm}' -f (Get-Date)))
            Write-Log ('built templar-debug.apk in {0:n0}s{1}' -f ((Get-Date) - $t0).TotalSeconds, $installed)
        } catch {
            Set-Content -Path $apkInfoPath -Encoding utf8 -Value @("commit $sha", 'FAILED: see build-auto\update.log')
            Write-Log "FAILED: $($_.Exception.Message)"
        }
    }
} catch {
    Write-Log "FAILED: $($_.Exception.Message)"
    exit 1
} finally {
    $lock.Close()
}
