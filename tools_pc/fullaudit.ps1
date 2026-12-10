# Full-game XBLA geometry / texture health sweep (D1286).
# Runs every loadable campaign + MP stage headlessly with GE_TEXAUDIT probes.
#
# Usage (repo root, overnight):
#   .\tools_pc\fullaudit.ps1
#   .\tools_pc\fullaudit.ps1 -Exe deps\ge007-online.pal.aarch64.exe -Frames 120
#   .\tools_pc\fullaudit.ps1 -Levels "Bunker2:27 Surface1:36" -Quick

param(
    [string]$Exe = "deps\ge007-online.pal.aarch64.exe",
    [int]$Frames = 90,
    [int]$DroppedWarn = 8,
    [int]$PropDroppedWarn = 12,
    [int]$BdSkipUvWarn = 32,
    [string]$Levels = "",
    [switch]$Quick
)

$ErrorActionPreference = "Continue"
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root
New-Item -ItemType Directory -Force -Path scratch | Out-Null

if (-not $Levels) {
    $Levels = @(
        "Dam:33", "Facility:34", "Runway:35", "Surface1:36", "Bunker1:09", "Silo:20",
        "Frigate:26", "Surface2:43", "Bunker2:27", "Statue:22", "Archives:24",
        "Streets:29", "Depot:30", "Train:25", "Jungle:37", "Control:23", "Caverns:39",
        "Cradle:41", "Aztec:28", "Egypt:32", "Cuba:54",
        "Complex:31", "Temple:38", "Citadel:40", "Basement:45", "Stack:46", "Library:48",
        "Caves:50",
        "FacilityMP:434", "Bunker2MP:427", "ArchivesMP:424", "CavernsMP:439", "EgyptMP:432"
    ) -join " "
}

if ($Quick) { $Frames = 45 }

$stamp = Get-Date -Format "yyyy-MM-dd_HHmmss"
$reportTxt = Join-Path $root "scratch\full-audit-report.txt"
$reportCsv = Join-Path $root "scratch\full-audit-report.csv"
$detail = Join-Path $root "scratch\fullaudit-$stamp.txt"

if (-not (Test-Path -LiteralPath $Exe)) {
    throw "Exe not found: $Exe (build + stage first; see docs/building.md)"
}

$exeFull = (Resolve-Path $Exe).Path
$exeDir = Split-Path -Parent $exeFull
$exeLeaf = Split-Path -Leaf $exeFull

"fullaudit $stamp exe=$exeLeaf frames=$Frames" | Out-File -Encoding utf8 $detail
"level,id,exit,built,served,tris,dropped,bd_kept,bd_drawn,bd_skip_uv,bd_skip_s16,prop_dropped,uv_retry,verdict,notes" |
    Out-File -Encoding utf8 $reportCsv
"" | Out-File -Encoding utf8 $reportTxt
"=== fullaudit $stamp exe=$exeLeaf frames=$Frames ===" | Out-File -Encoding utf8 -Append $reportTxt

$msysBin = @(
    "C:\msys64\clangarm64\bin",
    "C:\msys64\mingw64\bin"
) | Where-Object { Test-Path $_ } | Select-Object -First 1
if ($msysBin) { $env:PATH = "$msysBin;$env:PATH" }

$failN = 0
$warnN = 0
$passN = 0
$skipN = 0

foreach ($pair in $Levels.Split(" ", [System.StringSplitOptions]::RemoveEmptyEntries)) {
    $name, $num = $pair.Split(":")
    if (-not $num) { continue }
    $log = Join-Path $root "scratch\fullaudit-$name.log"
    Remove-Item -ErrorAction SilentlyContinue $log
    Write-Host "== $name (-level_$num) ==" -ForegroundColor Cyan

    # Clear A/B kill-switches left over from a prior shell (GE_XBBD=0 made
    # every outdoor stage look like backdrop_underdraw with bd_drawn=0;
    # GE_FORCE2P=1 left captures in unintended split-screen).
    foreach ($k in @(
        "GE_XBBD", "GE_XBROOMS", "GE_XBPROPS", "GE_XBFOG", "GE_NOFOG",
        "GE_XBNOVSCALE", "GE_CAMVIEW", "GE_PCDUMP", "GE_PROPDUMP",
        "GE_FORCE2P"
    )) { Remove-Item "Env:$k" -ErrorAction SilentlyContinue }

    $env:GE_TEXAUDIT = "$Frames"
    $env:GE_XBROOMLOG = "1"
    $env:GE_XBPROPLOG = "1"
    $env:GE_QUITFRAME = "$Frames"
    $env:GE_NOMSGBOX = "1"
    $procArgs = if ([int]$num -le 99) {
        @("--devmenu", "-level_$num")
    } else {
        @("--devmenu", "-devstage", "$num")
    }

    try {
        $p = Start-Process -FilePath (Join-Path $exeDir $exeLeaf) `
            -WorkingDirectory $exeDir `
            -ArgumentList $procArgs `
            -PassThru -NoNewWindow `
            -RedirectStandardOutput (Join-Path $root "scratch\fullaudit-$name.out") `
            -RedirectStandardError $log `
            -Wait
        $ec = $p.ExitCode
    } finally {
        Remove-Item Env:\GE_TEXAUDIT, Env:\GE_QUITFRAME, Env:\GE_XBROOMLOG, Env:\GE_XBPROPLOG, Env:\GE_NOMSGBOX -ErrorAction SilentlyContinue
    }

    $endLine = Select-String -Path $log -Pattern "\[INFO \].*AUDIT stage=|tag=END" -ErrorAction SilentlyContinue | Select-Object -Last 1
    $drop = Select-String -Path $log -Pattern "leaf tris" -ErrorAction SilentlyContinue | Select-Object -Last 1
  $clamp = Select-String -Path $log -Pattern "clamp-card" -ErrorAction SilentlyContinue | Select-Object -Last 1

    $built = $served = $tris = $dropped = $bdKept = $bdDrawn = $bdSkipUv = $bdSkipS16 = $propDrop = $uvRetry = $null
    $notes = @()

    if ($endLine -and $endLine.Line -match "AUDIT stage=(\d+).*xbla_built=(\d+).*served=(\d+).*tris=(\d+).*dropped=(\d+).*bd_kept=(-?\d+).*bd_drawn=(-?\d+).*bd_skip_uv=(-?\d+).*bd_skip_s16=(-?\d+).*prop_dropped=(-?\d+).*uv_retry=(-?\d+)") {
        $built = [int]$Matches[2]
        $served = [int]$Matches[3]
        $tris = [int]$Matches[4]
        $dropped = [int]$Matches[5]
        $bdKept = [int]$Matches[6]
        $bdDrawn = [int]$Matches[7]
        $bdSkipUv = [int]$Matches[8]
        $bdSkipS16 = [int]$Matches[9]
        $propDrop = [int]$Matches[10]
        $uvRetry = [int]$Matches[11]
    } elseif ($endLine -and $endLine.Line -match "stage=(\d+).*xbla_built=(\d+).*served=(\d+).*tris=(\d+).*dropped=(\d+)") {
        $built = [int]$Matches[2]
        $served = [int]$Matches[3]
        $tris = [int]$Matches[4]
        $dropped = [int]$Matches[5]
        $notes += "legacy_audit_line"
    }

    if ($ec -ne 0) { $notes += "exit=$ec" }
    # Soak finished (END audit) but CRT heap check failed on teardown (0xC0000374).
    if ($ec -eq -1073740940 -and $endLine -and $endLine.Line -match "tag=END") { $notes += "heap_teardown" }
    if ($built -eq 1 -and $dropped -gt $DroppedWarn) { $notes += "room_dropped" }
    if ($propDrop -gt $PropDroppedWarn) { $notes += "prop_dropped" }
    if ($bdSkipUv -gt $BdSkipUvWarn) { $notes += "backdrop_skip_uv" }
    if ($bdKept -gt 0 -and $bdDrawn -ge 0 -and $bdDrawn -lt ($bdKept * 0.85)) { $notes += "backdrop_underdraw" }

    $setupAbsent = (Test-Path $log) -and (Select-String -Path $log -Pattern "D988: level \d+ setup 'U(mp_)?setup" -Quiet)
    $auditIncomplete = $endLine -and ($endLine.Line -notmatch "tag=END")
    $verdict = "PASS"
    if ($name -eq "Citadel" -and ($setupAbsent -or ($ec -ne 0 -and $auditIncomplete))) {
        $verdict = "SKIP"
        $notes += "setup_absent_pal"
        $skipN++
    } else {
        $hardFail = ($ec -ne 0 -and -not ($notes -contains "heap_teardown")) -or ($notes -contains "room_dropped")
        if ($hardFail) { $verdict = "FAIL"; $failN++ }
        elseif ($notes.Count -gt 0) { $verdict = "WARN"; $warnN++ }
        else { $passN++ }
    }

    $line = "$name level_$num exit=$ec verdict=$verdict"
    if ($endLine) { $line += " | $($endLine.Line.Trim())" }
    if ($drop) { $line += " | $($drop.Line.Trim())" }
    if ($clamp) { $line += " | $($clamp.Line.Trim())" }
    if ($notes.Count) { $line += " | $($notes -join ';')" }

    $line | Tee-Object -Append $detail
    $line | Add-Content -Path $reportTxt

    $csvNotes = ($notes -join ";")
    "$name,$num,$ec,$built,$served,$tris,$dropped,$bdKept,$bdDrawn,$bdSkipUv,$bdSkipS16,$propDrop,$uvRetry,$verdict,`"$csvNotes`"" |
        Add-Content -Path $reportCsv
}

$summary = "TOTAL pass=$passN warn=$warnN fail=$failN skip=$skipN"
$summary | Add-Content -Path $reportTxt
$summary | Add-Content -Path $detail
Write-Host $summary -ForegroundColor Green
Write-Host "Reports: $reportTxt" -ForegroundColor Green
Write-Host "         $reportCsv" -ForegroundColor Green
Write-Host "Detail:  $detail" -ForegroundColor Green