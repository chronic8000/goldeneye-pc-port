# XBLA texture / room-build smoke audit (D1280).
# Runs each level headlessly, collects log lines for dropped tris and clamp cards.
#
# Usage (from repo root):
#   .\tools_pc\texaudit.ps1
#   .\tools_pc\texaudit.ps1 -Levels "Dam:33" -Frames 90
#   .\tools_pc\texaudit.ps1 -Exe deps\ge007-online.pal.aarch64.exe

param(
    [string]$Exe = "deps\ge007-online.pal.aarch64.exe",
    [string]$Levels = "Dam:33 Facility:34 Runway:35 Surface1:36 Bunker1:09 Silo:20 Frigate:26 Surface2:43 Bunker2:27 Statue:22 Archives:24 Streets:29 Depot:30 Train:25 Jungle:37 Control:23 Caverns:39 Cradle:41 Aztec:28 Egypt:32 Cuba:54",
    [int]$Frames = 90,
    [int]$DroppedWarn = 8
)

$ErrorActionPreference = "Continue"
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root
New-Item -ItemType Directory -Force -Path scratch | Out-Null
$stamp = Get-Date -Format "yyyy-MM-dd_HHmmss"
$report = Join-Path $root "scratch\texaudit-$stamp.txt"
$summary = Join-Path $root "scratch\texaudit-report.txt"

if (-not (Test-Path -LiteralPath $Exe)) {
    throw "Exe not found: $Exe (cwd=$root)"
}

$exeFull = (Resolve-Path $Exe).Path
$exeDir = Split-Path -Parent $exeFull
$exeLeaf = Split-Path -Leaf $exeFull

"texaudit $stamp exe=$Exe frames=$Frames" | Out-File -Encoding utf8 $report
"" | Out-File -Encoding utf8 -Append $summary
"=== texaudit $stamp ===" | Out-File -Encoding utf8 -Append $summary

foreach ($pair in $Levels.Split(" ", [System.StringSplitOptions]::RemoveEmptyEntries)) {
    $name, $num = $pair.Split(":")
    if (-not $num) { continue }
    $log = Join-Path $root "scratch\texaudit-$name.log"
    Remove-Item -ErrorAction SilentlyContinue $log
    Write-Host "== $name (-level_$num) ==" -ForegroundColor Cyan

    # --devmenu is port-only (filtered from N64 tokens). Work from exe dir so data/ DLLs resolve.
    # Capture stderr via Start-Process: SDL apps write logs there; PowerShell `*>` often yields empty files.
    # Clear leftover 2P / A/B switches so solo audits stay 1P fullscreen.
    foreach ($k in @("GE_FORCE2P", "GE_XBBD", "GE_XBROOMS", "GE_XBPROPS", "GE_XBONLYROOMS")) {
        Remove-Item "Env:$k" -ErrorAction SilentlyContinue
    }
    $env:GE_TEXAUDIT = "$Frames"
    $env:GE_XBROOMLOG = "1"
    $env:GE_XBPROPLOG = "1"
    $env:GE_QUITFRAME = "$Frames"
    $env:GE_NOMSGBOX = "1"
    try {
        $p = Start-Process -FilePath (Join-Path $exeDir $exeLeaf) `
            -WorkingDirectory $exeDir `
            -ArgumentList @("--devmenu", "-level_$num") `
            -PassThru -NoNewWindow `
            -RedirectStandardOutput (Join-Path $root "scratch\texaudit-$name.out") `
            -RedirectStandardError $log `
            -Wait
        $ec = $p.ExitCode
    } finally {
        Remove-Item Env:\GE_TEXAUDIT, Env:\GE_QUITFRAME, Env:\GE_XBROOMLOG, Env:\GE_XBPROPLOG, Env:\GE_NOMSGBOX -ErrorAction SilentlyContinue
    }

    $drop = Select-String -Path $log -Pattern "rooms served|leaf tris" -ErrorAction SilentlyContinue | Select-Object -Last 1
    $clamp = Select-String -Path $log -Pattern "clamp-card" -ErrorAction SilentlyContinue | Select-Object -Last 1
    $stageVs = Select-String -Path $log -Pattern "stage vtx write scale" -ErrorAction SilentlyContinue | Select-Object -Last 1
    $endAudit = Select-String -Path $log -Pattern "devmenu: END " -ErrorAction SilentlyContinue | Select-Object -Last 1
    $badRatios = @()
    if (Test-Path $log) {
        $badRatios = @(Select-String -Path $log -Pattern "ratio " -ErrorAction SilentlyContinue | Where-Object {
            if ($_.Line -match "ratio\s+([0-9.]+)\s+([0-9.]+)\s+([0-9.]+)") {
                $xs = @([double]$Matches[1], [double]$Matches[2], [double]$Matches[3])
                ($xs | Where-Object { $_ -lt 0.85 -or $_ -gt 1.15 }).Count -gt 0
            } else { $false }
        })
    }
    $line = "$name level_$num exit=$ec"
    if ($endAudit) { $line += " | $($endAudit.Line.Trim())" }
    if ($drop) { $line += " | $($drop.Line.Trim())" }
    if ($stageVs) { $line += " | $($stageVs.Line.Trim())" }
    if ($clamp) { $line += " | $($clamp.Line.Trim())" }
    if ($badRatios.Count -gt 0) {
        $line += " | BAD_RATIO x$($badRatios.Count) RED"
    }
    $dropN = 0
    if ($drop -and $drop.Line -match "(\d+) dropped") { $dropN = [int]$Matches[1] }
    if ($dropN -gt $DroppedWarn) { if ($line -notmatch " RED$") { $line += " RED" } }
    $line | Tee-Object -Append $report
    $line | Add-Content -Path $summary
    if ($badRatios.Count -gt 0) {
        $badRatios | ForEach-Object { "  $($_.Line.Trim())" | Add-Content -Path $report }
    }
}

Write-Host "Report: $report" -ForegroundColor Green
Get-Content $report
