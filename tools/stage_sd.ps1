param(
    [string]$OutDir = "g:\!Project\!port\misede\miside_nx",
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'
$proj = Split-Path -Parent $PSScriptRoot
$temp = Join-Path $proj "temp"
$env:TMP = $temp
$env:TEMP = $temp

$apk = Join-Path $proj "miside_1.3-apkvision.apk"
$nro = Join-Path $proj "miside_nx\miside_nx.nro"

if (-not (Test-Path $apk)) { throw "APK not found: $apk" }
if (-not (Test-Path $nro)) { throw "NRO not found: $nro (run tools/build.ps1 first)" }

Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [System.IO.Compression.ZipFile]::OpenRead($apk)

$libs = @(
    "lib/arm64-v8a/libmain.so",
    "lib/arm64-v8a/libunity.so",
    "lib/arm64-v8a/libil2cpp.so",
    "lib/arm64-v8a/lib_burst_generated.so",
    "lib/arm64-v8a/libc++_shared.so"
)

$entries = @()
foreach ($e in $zip.Entries) {
    if ($e.Name -eq "") { continue } # directory
    if ($e.FullName -in $libs) {
        $dest = Join-Path $OutDir $e.Name
        $entries += [PSCustomObject]@{ Entry = $e; Dest = $dest; Size = [int64]$e.Length }
    } elseif ($e.FullName -like "assets/*") {
        $rel = $e.FullName -replace '/', '\'
        $dest = Join-Path $OutDir $rel
        $entries += [PSCustomObject]@{ Entry = $e; Dest = $dest; Size = [int64]$e.Length }
    }
}

$totalBytes = ($entries | Measure-Object -Property Size -Sum).Sum
Write-Output ("Target SD dir : {0}" -f $OutDir)
Write-Output ("Files to stage: {0} (+ miside_nx.nro), total ~{1:N2} MB" -f $entries.Count, ($totalBytes / 1MB))

if ($DryRun) {
    Write-Output "[DryRun] Sample files:"
    $entries | Select-Object -First 10 | ForEach-Object { Write-Output ("  {0} -> {1}" -f $_.Entry.FullName, $_.Dest) }
    $zip.Dispose()
    return
}

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$destNro = Join-Path $OutDir "miside_nx.nro"
if ([System.IO.Path]::GetFullPath($nro) -ne [System.IO.Path]::GetFullPath($destNro)) {
    Copy-Item -Path $nro -Destination $destNro -Force
}

$i = 0
foreach ($item in $entries) {
    $i++
    $dir = Split-Path -Parent $item.Dest
    if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
    if ((Test-Path $item.Dest) -and ((Get-Item $item.Dest).Length -eq $item.Entry.Length)) {
        continue
    }
    [System.IO.Compression.ZipFileExtensions]::ExtractToFile($item.Entry, $item.Dest, $true)
    if ($i % 15 -eq 0 -or $i -eq $entries.Count) {
        Write-Output ("  Extracted {0}/{1}: {2}" -f $i, $entries.Count, $item.Entry.FullName)
    }
}

$zip.Dispose()

$bootCfg = Join-Path $OutDir "assets\bin\Data\boot.config"
if (Test-Path $bootCfg) {
    $cfgText = [System.IO.File]::ReadAllText($bootCfg)
    $origText = $cfgText
    $cfgText = $cfgText -replace 'gfx-threading-mode=4', 'gfx-threading-mode=0'
    if ($cfgText -match 'memorysetup-main-allocator-mimalloc-enabled=1') {
        $cfgText = $cfgText -replace 'memorysetup-main-allocator-mimalloc-enabled=1', 'memorysetup-main-allocator-mimalloc-enabled=0'
    } elseif ($cfgText -notmatch 'memorysetup-main-allocator-mimalloc-enabled=0') {
        if (-not $cfgText.EndsWith("`n")) { $cfgText += "`n" }
        $cfgText += "memorysetup-main-allocator-mimalloc-enabled=0`n"
    }
    if ($cfgText -ne $origText) {
        [System.IO.File]::WriteAllText($bootCfg, $cfgText, (New-Object System.Text.UTF8Encoding($false)))
        Write-Output "Patched boot.config (gfx-threading-mode=0, mimalloc=0)."
    }
}

Write-Output "STAGING COMPLETE! Copy '$OutDir' to 'sdmc:/switch/miside_nx' and launch via Title Override (hold R on a game)."
