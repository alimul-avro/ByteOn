$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$cmakeText = Get-Content (Join-Path $root "CMakeLists.txt") -Raw
$versionMatch = [regex]::Match($cmakeText, "project[(]ByteOn VERSION ([0-9]+[.][0-9]+[.][0-9]+)")
if (-not $versionMatch.Success) { throw "Could not read project version from CMakeLists.txt" }
$version = $versionMatch.Groups[1].Value
$buildDir = Join-Path $root "build"
$distDir = Join-Path $root "dist"
$stageDir = Join-Path $distDir "ByteOn-x64"
$setupStageDir = Join-Path $buildDir "setup_stage"

Write-Host "=== 1. Building ByteOn binaries ==="
cmd /c "`"$root\scripts\build.cmd`""
if ($LASTEXITCODE -ne 0) { throw "Base build failed" }

Write-Host "=== 2. Running ByteOnTests ==="
& (Join-Path $buildDir "ByteOnTests.exe")
if ($LASTEXITCODE -ne 0) { throw "ByteOnTests failed" }

Write-Host "=== 3. Staging dist/ByteOn-x64 ==="
if (Test-Path $stageDir) { Remove-Item -Recurse -Force $stageDir }
New-Item -ItemType Directory -Force -Path $stageDir | Out-Null
Copy-Item (Join-Path $buildDir "ByteOn.exe") $stageDir
Copy-Item (Join-Path $root "LICENSE") $stageDir
Copy-Item (Join-Path $root "THIRD_PARTY_NOTICES.md") $stageDir
Copy-Item (Join-Path $root "README.md") $stageDir
Copy-Item -Recurse (Join-Path $root "branding") (Join-Path $stageDir "branding")

Write-Host "=== 4. Creating Portable ZIP ==="
$portableStage = Join-Path $buildDir "portable_stage"
if (Test-Path $portableStage) { Remove-Item -Recurse -Force $portableStage }
Copy-Item -Recurse $stageDir $portableStage
"portable" | Set-Content (Join-Path $portableStage "portable.flag") -Encoding ASCII
$zipPath = Join-Path $distDir "ByteOn-${version}-win64-portable.zip"
if (Test-Path $zipPath) { Remove-Item -Force $zipPath }
Compress-Archive -Path "$portableStage\*" -DestinationPath $zipPath -CompressionLevel Optimal

Write-Host "=== 5. Packing LZMS Setup Payload & Building ByteOnSetup.exe ==="
if (Test-Path $setupStageDir) { Remove-Item -Recurse -Force $setupStageDir }
Copy-Item -Recurse $stageDir $setupStageDir
Copy-Item (Join-Path $buildDir "ByteOnUninstall.exe") $setupStageDir

$payloadBin = Join-Path $buildDir "payload.bin"
& (Join-Path $buildDir "ByteOnPacker.exe") $setupStageDir $payloadBin
if ($LASTEXITCODE -ne 0) { throw "ByteOnPacker failed" }

$buildSetupCmd = @"
@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cmake -B "$buildDir" -S "$root" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBYTEON_BUILD_SETUP=ON
if errorlevel 1 exit /b 1
cmake --build "$buildDir" --target ByteOnSetup --parallel
exit /b %errorlevel%
"@
$tmpCmd = Join-Path $buildDir "build_setup.cmd"
$buildSetupCmd | Set-Content $tmpCmd -Encoding ASCII
cmd /c $tmpCmd
if ($LASTEXITCODE -ne 0) { throw "ByteOnSetup build failed" }

$setupOut = Join-Path $distDir "ByteOn-${version}-win64-setup.exe"
Copy-Item (Join-Path $buildDir "ByteOnSetup.exe") $setupOut -Force

Write-Host "=== 6. Generating SHA-256 Checksums ==="
$sumsPath = Join-Path $distDir "SHA256SUMS.txt"
$items = @(
    (Get-Item (Join-Path $stageDir "ByteOn.exe")),
    (Get-Item $zipPath),
    (Get-Item $setupOut)
)
$lines = foreach ($it in $items) {
    $h = (Get-FileHash $it.FullName -Algorithm SHA256).Hash.ToLower()
    "$h  $($it.Name)"
}
$lines | Set-Content $sumsPath -Encoding UTF8

Write-Host "=== Release Packaging Complete ==="
Get-ChildItem $distDir | Format-Table Name, Length -AutoSize
Get-Content $sumsPath
