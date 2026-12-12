$ErrorActionPreference = 'Stop'

$proj = Split-Path -Parent $PSScriptRoot
$temp = Join-Path $proj "temp"
New-Item -ItemType Directory -Force -Path $temp | Out-Null

# Keep ALL temporary files inside project temp/ (never on C:)
$env:TMP  = $temp
$env:TEMP = $temp
$env:DEVKITPRO = "/opt/devkitpro"
$env:PATH = "C:\devkitPro\devkitA64\bin;C:\devkitPro\tools\bin;C:\devkitPro\msys2\usr\bin;$env:PATH"

# Ensure temp/icon.jpg exists and is up-to-date from icon.png
$pngPath = Join-Path $proj "icon.png"
$jpgPath = Join-Path $temp "icon.jpg"
if ((Test-Path $pngPath) -and (-not (Test-Path $jpgPath) -or (Get-Item $pngPath).LastWriteTime -gt (Get-Item $jpgPath).LastWriteTime)) {
    Add-Type -AssemblyName System.Drawing
    $srcImg = [System.Drawing.Image]::FromFile($pngPath)
    $bmp = New-Object System.Drawing.Bitmap 256, 256, ([System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.Clear([System.Drawing.Color]::Black)
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.DrawImage($srcImg, 0, 0, 256, 256)
    $g.Dispose()
    $srcImg.Dispose()
    $jpegCodec = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq 'image/jpeg' }
    $encParams = New-Object System.Drawing.Imaging.EncoderParameters 1
    $encParams.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter ([System.Drawing.Imaging.Encoder]::Quality, [long]95)
    $bmp.Save($jpgPath, $jpegCodec, $encParams)
    $bmp.Dispose()
    Write-Output "Regenerated $jpgPath"
}

$encodeScript = Join-Path $PSScriptRoot "encode_startup.ps1"
if (Test-Path -LiteralPath $encodeScript) {
    & $encodeScript
    if ($LASTEXITCODE -ne 0) {
        throw "encode_startup.ps1 failed with exit code $LASTEXITCODE"
    }
}

Push-Location $proj
try {
    & make -j4 @args
    if ($LASTEXITCODE -ne 0) {
        throw "make failed with exit code $LASTEXITCODE"
    }
    $nacp = Join-Path $temp "miside_nx.nacp"
    $elf  = Join-Path $temp "miside_nx.elf"
    $outDir = Join-Path $proj "miside_nx"
    New-Item -ItemType Directory -Force -Path $outDir | Out-Null
    $nro  = Join-Path $outDir "miside_nx.nro"
    if ((Test-Path $nacp) -and (Test-Path $elf)) {
        # Ensure exact UTF-8 bytes for author "Bánh Mì" (immune to PS 5.1 script encoding)
        $nacpBytes = [System.IO.File]::ReadAllBytes($nacp)
        $authorBytes = [byte[]](0x42, 0xC3, 0xA1, 0x6E, 0x68, 0x20, 0x4D, 0xC3, 0xAC)
        for ($i = 0; $i -lt 16; $i++) {
            $off = $i * 0x300 + 0x200
            [Array]::Clear($nacpBytes, $off, 0x100)
            [Array]::Copy($authorBytes, 0, $nacpBytes, $off, $authorBytes.Length)
        }
        [System.IO.File]::WriteAllBytes($nacp, $nacpBytes)
        & elf2nro $elf $nro "--icon=$jpgPath" "--nacp=$nacp"
        if ($LASTEXITCODE -ne 0) {
            throw "elf2nro failed with exit code $LASTEXITCODE"
        }
        $tempNro = Join-Path $temp "miside_nx.nro"
        if (Test-Path $tempNro) { Remove-Item $tempNro -Force }
    }
    if (Test-Path $nro) {
        $sz = (Get-Item $nro).Length / 1MB
        Write-Output ("BUILD OK: {0} ({1:N2} MB)" -f $nro, $sz)
    }
} finally {
    Pop-Location
}
