[CmdletBinding()]
param(
    [string]$SourceModPath = $env:SOURCEMOD_PATH,
    [switch]$WarningsAsErrors
)

$ErrorActionPreference = 'Stop'
$projectRoot = $PSScriptRoot

if ([string]::IsNullOrWhiteSpace($SourceModPath)) {
    $candidate = Join-Path $projectRoot 'sourcemod'
    if (Test-Path -LiteralPath (Join-Path $candidate 'scripting')) {
        $SourceModPath = $candidate
    }
}

if ([string]::IsNullOrWhiteSpace($SourceModPath)) {
    throw '请提供 -SourceModPath，或设置 SOURCEMOD_PATH 环境变量。'
}

$SourceModPath = (Resolve-Path -LiteralPath $SourceModPath).Path
$scriptingPath = Join-Path $SourceModPath 'scripting'
$compiler = Join-Path $scriptingPath 'spcomp64.exe'
if (-not (Test-Path -LiteralPath $compiler)) {
    $compiler = Join-Path $scriptingPath 'spcomp.exe'
}
if (-not (Test-Path -LiteralPath $compiler)) {
    throw "找不到 SourcePawn 编译器：$scriptingPath"
}

$sourcePath = Join-Path $projectRoot 'src/l4d_checkpoint_keeper.sp'
$outputDirectory = Join-Path $projectRoot 'build'
$outputPath = Join-Path $outputDirectory 'l4d_checkpoint_keeper.smx'
New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null

$includeDirectory = Join-Path $scriptingPath 'include'
$projectIncludeDirectory = Join-Path $projectRoot 'src/include'
$arguments = @('-i', $projectIncludeDirectory, '-i', $includeDirectory, '-o', $outputPath, $sourcePath)
if ($WarningsAsErrors) {
    $arguments = @('-E') + $arguments
}

Push-Location $scriptingPath
try {
    & $compiler @arguments
    if ($LASTEXITCODE -ne 0) {
        throw "SourcePawn 编译失败，退出码 $LASTEXITCODE。"
    }
}
finally {
    Pop-Location
}

Get-Item -LiteralPath $outputPath | Select-Object FullName, Length, LastWriteTime
