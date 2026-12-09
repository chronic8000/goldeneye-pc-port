#Requires -Version 5.1
<#
.SYNOPSIS
  Native Windows build for the GoldenEye 007 PC port (ARM64 / x64).

.DESCRIPTION
  Uses the MSYS2 clangarm64 (Windows ARM64) or mingw64 (x64) toolchain
  without going through bash/WSL. Equivalent to ./build-pc.sh but runs
  entirely in PowerShell so TMP/TEMP and PATH stay usable for the PE linker.

.PARAMETER RomId
  ntsc-final | pal-final | jpn-final  (default: ntsc-final)

.PARAMETER BuildDir
  CMake build directory (default: build-pc)

.PARAMETER MsysRoot
  MSYS2 install root (default: C:\msys64, or $env:GE_MSYS2_ROOT)

.EXAMPLE
  .\build-pc.ps1
  .\build-pc.ps1 pal-final
  .\build-pc.ps1 -RomId ntsc-final -BuildDir build-pc-arm64
#>
param(
    [ValidateSet('ntsc-final', 'pal-final', 'jpn-final')]
    [string]$RomId = 'ntsc-final',

    [string]$BuildDir = $(if ($env:BUILD_DIR) { $env:BUILD_DIR } else { 'build-pc' }),

    [string]$MsysRoot = $(if ($env:GE_MSYS2_ROOT) { $env:GE_MSYS2_ROOT } else { 'C:\msys64' })
)

$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot

function Find-ToolchainBin {
    param([string]$Root)
    $arch = $env:PROCESSOR_ARCHITECTURE
    $sub = if ($arch -eq 'ARM64') { 'clangarm64' } else { 'mingw64' }
    $candidates = @(
        (Join-Path $Root "$sub\bin"),
        (Join-Path $Root 'clangarm64\bin'),
        (Join-Path $Root 'mingw64\bin')
    )
    foreach ($bin in $candidates) {
        $cmake = Join-Path $bin 'cmake.exe'
        $cc = @(
            (Join-Path $bin 'clang.exe'),
            (Join-Path $bin 'gcc.exe')
        ) | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
        if ((Test-Path -LiteralPath $cmake) -and $cc) {
            return @{ Bin = $bin; Sub = (Split-Path (Split-Path $bin -Parent) -Leaf); CMake = $cmake; Cc = $cc }
        }
    }
    return $null
}

$tc = Find-ToolchainBin -Root $MsysRoot
if (-not $tc) {
    Write-Error @"
Could not find an MSYS2 MinGW/Clang toolchain under '$MsysRoot'.
Install MSYS2, then in a CLANGARM64 shell (Windows ARM64):
  pacman -S mingw-w64-clang-aarch64-toolchain mingw-w64-clang-aarch64-cmake `
            mingw-w64-clang-aarch64-SDL2 mingw-w64-clang-aarch64-zlib `
            mingw-w64-clang-aarch64-ninja mingw-w64-clang-aarch64-python
Or set GE_MSYS2_ROOT to your MSYS2 root.
"@
}

$usrBin = Join-Path $MsysRoot 'usr\bin'
$env:PATH = "$usrBin;$($tc.Bin);C:\Windows\System32;C:\Windows;C:\Windows\System32\Wbem"
$env:PATHEXT = '.COM;.EXE;.BAT;.CMD'
if (-not $env:ComSpec) { $env:ComSpec = 'C:\Windows\System32\cmd.exe' }
if (-not $env:SystemRoot) { $env:SystemRoot = 'C:\Windows' }
if (-not $env:windir) { $env:windir = 'C:\Windows' }

# Writable temp (never C:\Windows\)
$tmpdir = $null
foreach ($cand in @(
        (Join-Path $env:LOCALAPPDATA 'Temp'),
        (Join-Path $MsysRoot 'tmp'),
        (Join-Path $PSScriptRoot '.tmp')
    )) {
    try {
        if (-not (Test-Path $cand)) {
            New-Item -ItemType Directory -Force -Path $cand | Out-Null
        }
        $probe = Join-Path $cand 'ge007-tmp-write-test.tmp'
        'x' | Out-File -FilePath $probe -ErrorAction Stop
        Remove-Item $probe -ErrorAction SilentlyContinue
        $tmpdir = $cand
        break
    } catch {}
}
if (-not $tmpdir) {
    Write-Error 'No writable temp directory found for the PE linker.'
}
$env:TMP = $tmpdir
$env:TEMP = $tmpdir

Write-Host "==> Toolchain: $($tc.Bin) ($($tc.Sub))"
Write-Host "==> TMP/TEMP:  $tmpdir"
if (Get-Command git -ErrorAction SilentlyContinue) {
    $hash = git -C $PSScriptRoot rev-parse --short HEAD 2>$null
    if ($hash) { Write-Host "==> Provenance: --version will read $hash (git)" }
}

New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null

Write-Host "==> Configuring PC port (ROMID=$RomId)"
& $tc.CMake -S . -B $BuildDir "-DROMID=$RomId"
if ($LASTEXITCODE -ne 0) {
    Write-Error "cmake configure failed (rc=$LASTEXITCODE)"
}

Write-Host '==> Building'
& $tc.CMake --build $BuildDir -j
if ($LASTEXITCODE -ne 0) {
    Write-Error "cmake --build failed (rc=$LASTEXITCODE)"
}

$exe = Get-ChildItem -Path $BuildDir -Filter 'ge007.*.exe' -File -ErrorAction SilentlyContinue |
    Sort-Object LastWriteTime -Descending |
    Select-Object -First 1

Write-Host '==> Done.'
if ($exe) {
    Write-Host "    Binary: $($exe.FullName)"
} else {
    Write-Host "    Binary: $BuildDir\ge007.*"
}
Write-Host '    Put your ROM in .\data\ (see README) and run the binary.'
Write-Host '    Optional XBLA HD: copy/junction the Bean dump into .\added-content\'
Write-Host '    then set Mod.XblaHd=1 and/or Video.TexturePack=xbla in ge007.ini'
