$ErrorActionPreference = "Stop"

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    throw "找不到 cl.exe。请在 Visual Studio 的“x64 Native Tools PowerShell”中运行此脚本。"
}

$source = Join-Path $PSScriptRoot "main.cpp"
$outDir = Join-Path $PSScriptRoot "build"
New-Item -ItemType Directory -Path $outDir -Force | Out-Null

Push-Location $outDir
try {
    cl.exe /nologo /std:c++17 /EHsc /W4 /DUNICODE /D_UNICODE $source /Fe:FolderPickerNativeTest.exe /link ole32.lib shell32.lib comctl32.lib
    if ($LASTEXITCODE -ne 0) {
        throw "编译失败，退出代码：$LASTEXITCODE"
    }
    Write-Host ""
    Write-Host "编译成功：$outDir\FolderPickerNativeTest.exe" -ForegroundColor Green
}
finally {
    Pop-Location
}
