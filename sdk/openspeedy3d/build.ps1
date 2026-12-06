# SPDX-License-Identifier: MIT
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string] $OutputDirectory,

    [string] $WatcomRoot = $env:WATCOM
)

$ErrorActionPreference = 'Stop'

if ([string]::IsNullOrWhiteSpace($WatcomRoot)) {
    throw 'Set WATCOM or pass -WatcomRoot with the Open Watcom installation directory.'
}

$watcom = (Resolve-Path -LiteralPath $WatcomRoot).Path
$toolDirectory = foreach ($directory in @('binnt64', 'binnt')) {
    $candidate = Join-Path $watcom $directory
    if ((Test-Path -LiteralPath (Join-Path $candidate 'wcc386.exe') -PathType Leaf) -and
        (Test-Path -LiteralPath (Join-Path $candidate 'wlib.exe') -PathType Leaf) -and
        (Test-Path -LiteralPath (Join-Path $candidate 'wcl386.exe') -PathType Leaf) -and
        (Test-Path -LiteralPath (Join-Path $candidate 'wlink.exe') -PathType Leaf)) {
        $candidate
        break
    }
}
if (!$toolDirectory) {
    throw "Open Watcom's Windows DOS build tools were not found in '$watcom'."
}

function Invoke-Watcom {
    param([string] $Tool, [string[]] $ToolArguments)

    & (Join-Path $toolDirectory "$Tool.exe") @ToolArguments
    if ($LASTEXITCODE -ne 0) {
        throw "$Tool exited with code $LASTEXITCODE."
    }
}

$outputPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
$sdkRoot = Split-Path -Parent $PSScriptRoot
$includeDirectory = Join-Path $PSScriptRoot 'include'
$sharedInclude = Join-Path $sdkRoot 'shared/include'
$librarySources = @(
    (Join-Path $PSScriptRoot 'src/scaffold.c')
    (Join-Path $PSScriptRoot 'src/vlib.c')
    (Join-Path $PSScriptRoot 'src/platform.c')
    (Join-Path $PSScriptRoot 'src/presentation.c')
    (Join-Path $sdkRoot 'shared/src/raster.c')
    (Join-Path $sdkRoot 'shared/src/primitive.c')
)
$compileFlags = @('-q', '-bt=dos', '-mf', '-3r', '-w4', '-we', "-i=$includeDirectory")
$savedWatcom = $env:WATCOM
$savedInclude = $env:INCLUDE
$savedPath = $env:PATH
$dosTools = Join-Path $watcom 'binw'
if (!(Test-Path -LiteralPath (Join-Path $dosTools 'cwstub.exe') -PathType Leaf)) {
    throw "Open Watcom's CauseWay stub is required at '$dosTools/cwstub.exe'."
}

New-Item -ItemType Directory -Force -Path $outputPath | Out-Null
Push-Location -LiteralPath $outputPath
try {
    $env:WATCOM = $watcom
    $env:INCLUDE = Join-Path $watcom 'h'
    $env:PATH = @($toolDirectory, $dosTools, $savedPath) -join [IO.Path]::PathSeparator

    $libraryObjects = @()
    foreach ($source in $librarySources) {
        $object = [IO.Path]::GetFileNameWithoutExtension($source) + '.obj'
        Invoke-Watcom 'wcc386' ($compileFlags + @("-i=$sharedInclude", "-fo=$object", $source))
        $libraryObjects += "+$object"
    }
    Invoke-Watcom 'wlib' (@('-q', '-b', '-c', '-n', '-fo', 'vlib.lib') + $libraryObjects)
    Copy-Item -LiteralPath 'vlib.lib' -Destination 'vlibr.lib' -Force
    foreach ($probe in @('sdkprobe', 'triangle', 'texture', 'depth', 'alpha', 'async', 'effects', 'platfrm', 'coverage')) {
        $source = if ($probe -in 'depth', 'alpha', 'async', 'effects') {
            Join-Path $sdkRoot "shared/tests/sdk_$probe.c"
        } else {
            Join-Path $PSScriptRoot "tests/$probe.c"
        }
        Invoke-Watcom 'wcc386' ($compileFlags + @("-fo=$probe.obj", $source))
        Invoke-Watcom 'wcl386' @('-q', '-bt=dos', '-l=causeway', "-fe=$probe.exe", "$probe.obj", 'vlib.lib')
    }
}
finally {
    $env:WATCOM = $savedWatcom
    $env:INCLUDE = $savedInclude
    $env:PATH = $savedPath
    Pop-Location
}

$publicInclude = Join-Path $outputPath 'include'
New-Item -ItemType Directory -Force -Path $publicInclude | Out-Null
foreach ($directory in @('openspeedy3d', 'spd3d', 'vlib')) {
    Copy-Item -LiteralPath (Join-Path $includeDirectory $directory) -Destination $publicInclude -Recurse -Force
}
Copy-Item -LiteralPath (Join-Path $sdkRoot 'LICENSE') -Destination $outputPath -Force

Write-Host "Built OpenSpeedy3D in $outputPath"
