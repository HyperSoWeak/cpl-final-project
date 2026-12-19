param(
    [ValidateSet("build", "run", "clean")]
    [string]$Action = "build"
)

$ErrorActionPreference = "Stop"

# Ensure UTF-8 output in Windows Terminal / PowerShell
try {
    chcp 65001 | Out-Null
    [Console]::OutputEncoding = [System.Text.Encoding]::UTF8
} catch {}

$BuildDir = "build"

if ($Action -eq "clean") {
    if (Test-Path $BuildDir) { Remove-Item -Recurse -Force $BuildDir }
    Write-Host "Cleaned $BuildDir/"
    exit 0
}

New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null

$SrcFiles = Get-ChildItem -Path "src" -Filter "*.cpp" -Recurse | ForEach-Object { $_.FullName }

function Compile-Cpp {
    param(
        [string[]]$Inputs,
        [string]$OutputExe
    )

    if (Get-Command g++ -ErrorAction SilentlyContinue) {
        & g++ -std=c++23 -Wall -Wextra -Wpedantic -Iinclude @Inputs -o $OutputExe
    } elseif (Get-Command cl -ErrorAction SilentlyContinue) {
        & cl /nologo /std:c++latest /W4 /EHsc /utf-8 /Iinclude @Inputs "/Fe:$OutputExe"
    } else {
        Write-Error "找不到 g++ 或 cl 編譯器。請先安裝 MinGW-w64 / MSYS2 或在 Visual Studio Developer PowerShell 中執行。"
        exit 1
    }

    # $ErrorActionPreference does not apply to native executables, so check the exit code explicitly.
    if ($LASTEXITCODE -ne 0) {
        throw "編譯失敗：$OutputExe"
    }
}

switch ($Action) {
    default {
        Compile-Cpp -Inputs $SrcFiles -OutputExe "$BuildDir/app.exe"
        Write-Host "Built $BuildDir/app.exe"
        if ($Action -eq "run") {
            & ".\$BuildDir\app.exe"
        }
    }
}
