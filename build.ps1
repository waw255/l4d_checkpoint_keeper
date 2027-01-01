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

$outputDirectory = Join-Path $projectRoot 'build'
$outputPath = Join-Path $outputDirectory 'l4d_checkpoint_keeper.smx'
New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null

# spcomp stores the input paths in the SMX debug tables. Use only relative
# paths so stack traces retain filenames without publishing server directories.
$arguments = @('-i', 'src/include', '-i', 'include', '-o', $outputPath, 'src/l4d_checkpoint_keeper.sp')
if ($WarningsAsErrors) {
    $arguments = @('-E') + $arguments
}

$stageName = 'lck-compile-' + [guid]::NewGuid().ToString('N')
$stage = New-Item -ItemType Directory -Path (Join-Path $outputDirectory $stageName)
try {
    Copy-Item -LiteralPath (Join-Path $projectRoot 'src') -Destination $stage.FullName -Recurse
    Copy-Item -LiteralPath (Join-Path $scriptingPath 'include') -Destination $stage.FullName -Recurse
    Push-Location -LiteralPath $stage.FullName
    try {
        & $compiler @arguments
        if ($LASTEXITCODE -ne 0) {
            throw "SourcePawn 编译失败，退出码 $LASTEXITCODE。"
        }
    }
    finally {
        Pop-Location
    }
}
finally {
    $resolvedStage = (Resolve-Path -LiteralPath $stage.FullName).ProviderPath
    $buildRoot = (Resolve-Path -LiteralPath $outputDirectory).ProviderPath
    if ((Split-Path -Parent $resolvedStage) -ne $buildRoot -or (Split-Path -Leaf $resolvedStage) -ne $stageName) {
        throw "Refusing to remove an unexpected compiler staging directory: $resolvedStage"
    }
    Remove-Item -LiteralPath $resolvedStage -Recurse -Force
}

Get-Item -LiteralPath $outputPath | Select-Object FullName, Length, LastWriteTime
