$ErrorActionPreference = "Stop"

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    throw "cl.exe not found. Run this script in a Visual Studio Developer Command Prompt."
}

$source = Join-Path $PSScriptRoot "main.cpp"
$outDir = Join-Path $PSScriptRoot "build"
New-Item -ItemType Directory -Path $outDir -Force | Out-Null

Push-Location $outDir
try {
    cl.exe /nologo /std:c++17 /EHsc /W4 /utf-8 /DUNICODE /D_UNICODE $source /Fe:FolderPickerNativeTest.exe /link ole32.lib shell32.lib comctl32.lib
    if ($LASTEXITCODE -ne 0) {
        throw "Compilation failed. Exit code: $LASTEXITCODE"
    }
    Write-Host ""
    Write-Host "Build succeeded: $outDir\FolderPickerNativeTest.exe" -ForegroundColor Green
}
finally {
    Pop-Location
}
