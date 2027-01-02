[CmdletBinding()]
param(
    [string]$SourceModPath = $env:SOURCEMOD_PATH
)

$ErrorActionPreference = 'Stop'
$projectRoot = $PSScriptRoot
$buildScript = Join-Path $projectRoot 'build.ps1'
$versionSource = Join-Path $projectRoot 'src/modules/state.inc'
$changelogPath = Join-Path $projectRoot 'CHANGELOG.md'
$pluginPath = Join-Path $projectRoot 'build/l4d_checkpoint_keeper.smx'
$configPath = Join-Path $projectRoot 'configs/l4d_checkpoint_keeper.cfg'
$messagesPath = Join-Path $projectRoot 'configs/cpk_messages.cfg'
$outputPath = $null
$stagingPath = $null

$versionSourceText = Get-Content -LiteralPath $versionSource -Raw
if ($versionSourceText -notmatch '(?m)^#define PLUGIN_VERSION "([0-9]+\.[0-9]+\.[0-9]+)"\s*$') {
    throw "Could not read a numeric PLUGIN_VERSION from $versionSource."
}
$version = $Matches[1]

$changelogText = Get-Content -LiteralPath $changelogPath -Raw
if ($changelogText -notmatch ('(?m)^## ' + [regex]::Escape($version) + '\s*$')) {
    throw "CHANGELOG.md has no section for plugin version $version."
}

& $buildScript -SourceModPath $SourceModPath -WarningsAsErrors
if (-not (Test-Path -LiteralPath $pluginPath -PathType Leaf)) {
    throw "The build completed without producing $pluginPath."
}
if (-not (Test-Path -LiteralPath $configPath -PathType Leaf)) {
    throw "The release config was not found at $configPath."
}
if (-not (Test-Path -LiteralPath $messagesPath -PathType Leaf)) {
    throw "The player-message template file was not found at $messagesPath."
}

$outputDirectory = Join-Path $projectRoot 'build'
New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null
$outputPath = Join-Path $outputDirectory "l4d_checkpoint_keeper-$version.zip"
$stagingPath = Join-Path ([System.IO.Path]::GetTempPath()) ("lck-package-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $stagingPath | Out-Null

try {
    $payload = @(
        @{ Source = $pluginPath; Destination = 'addons/sourcemod/plugins/l4d_checkpoint_keeper.smx' },
        @{ Source = $configPath; Destination = 'cfg/sourcemod/l4d_checkpoint_keeper.cfg' },
        @{ Source = $messagesPath; Destination = 'addons/sourcemod/configs/cpk_messages.cfg' },
        @{ Source = (Join-Path $projectRoot 'CHANGELOG.md'); Destination = 'CHANGELOG.md' },
        @{ Source = (Join-Path $projectRoot 'L4D2防崩溃数据丢失插件-设计文档.md'); Destination = 'L4D2防崩溃数据丢失插件-设计文档.md' },
        @{ Source = (Join-Path $projectRoot 'LICENSE'); Destination = 'LICENSE' },
        @{ Source = (Join-Path $projectRoot 'NOTICE.md'); Destination = 'NOTICE.md' },
        @{ Source = (Join-Path $projectRoot 'README.md'); Destination = 'README.md' }
    )

    foreach ($item in $payload) {
        if (-not (Test-Path -LiteralPath $item.Source -PathType Leaf)) {
            throw "A release file is missing: $($item.Source)"
        }
        $destination = Join-Path $stagingPath $item.Destination
        $destinationDirectory = Split-Path -Parent $destination
        New-Item -ItemType Directory -Force -Path $destinationDirectory | Out-Null
        Copy-Item -LiteralPath $item.Source -Destination $destination
    }

    $stagedDocs = Join-Path $stagingPath 'docs'
    New-Item -ItemType Directory -Path $stagedDocs | Out-Null
    Get-ChildItem -LiteralPath (Join-Path $projectRoot 'docs') -File | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $stagedDocs $_.Name)
    }

    if (Test-Path -LiteralPath $outputPath) {
        Remove-Item -LiteralPath $outputPath -Force
    }
    Compress-Archive -Path (Join-Path $stagingPath '*') -DestinationPath $outputPath -CompressionLevel Optimal
}
finally {
    if ($stagingPath -and (Test-Path -LiteralPath $stagingPath)) {
        $tempRoot = [System.IO.Path]::GetFullPath([System.IO.Path]::GetTempPath()).TrimEnd([System.IO.Path]::DirectorySeparatorChar) + [System.IO.Path]::DirectorySeparatorChar
        $resolvedStagingPath = [System.IO.Path]::GetFullPath($stagingPath)
        if (-not $resolvedStagingPath.StartsWith($tempRoot, [System.StringComparison]::OrdinalIgnoreCase)) {
            throw "Refusing to remove a staging directory outside the temporary path: $resolvedStagingPath"
        }
        Remove-Item -LiteralPath $resolvedStagingPath -Recurse -Force
    }
}

Get-Item -LiteralPath $outputPath | Select-Object FullName, Length, LastWriteTime
