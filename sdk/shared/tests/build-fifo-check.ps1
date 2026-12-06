# SPDX-License-Identifier: MIT
<#
.SYNOPSIS
Build the RGB565 differential FIFO probes for both SDKs and optionally standalone RVUX.

.DESCRIPTION
Point SdkDirectory at the combined output from sdk/build.ps1. Run FIFOPROB.EXE in FreeDOS.
Pass RunWindows to execute the Windows probe after building it. Pass RvuxRoot and a local
ReferenceFirmware path to run the same packet stream on standalone RVUX. Reference firmware
is read from the supplied path. The probe checks 512 RGB565 pixels after each of six stages
and after a 75-word replay. Build and run the open firmware probe independently.

.EXAMPLE
$paths = @{
    SdkDirectory = './out/open-verite-sdk'
    OutputDirectory = './out/fifo-check'
    WatcomRoot = 'C:/OpenWatcom'
    ToolchainBin = 'C:/cross/mingw32/bin'
}
& ./sdk/shared/tests/build-fifo-check.ps1 @paths -RunWindows

.EXAMPLE
$paths = @{
    SdkDirectory = './out/open-verite-sdk'
    OutputDirectory = './out/fifo-check'
    WatcomRoot = 'C:/OpenWatcom'
    ToolchainBin = 'C:/cross/mingw32/bin'
    RvuxRoot = 'C:/src/RVUX'
    NativeCompilerBin = 'C:/msys64/ucrt64/bin'
    ReferenceFirmware = 'C:/reference/UCUBE1_1/SPD3D.UC'
}
& ./sdk/shared/tests/build-fifo-check.ps1 @paths
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string] $SdkDirectory,
    [Parameter(Mandatory)]
    [string] $OutputDirectory,
    [string] $WatcomRoot = $env:WATCOM,
    [Parameter(Mandatory)]
    [string] $ToolchainBin,
    [string] $RvuxRoot,
    [string] $RvuxBuild,
    [string] $NativeCompilerBin,
    [string] $ReferenceFirmware,
    [switch] $RunWindows
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

if (!$WatcomRoot) {
    throw 'Set WATCOM or pass -WatcomRoot.'
}
if ($ReferenceFirmware -and !$RvuxRoot) {
    throw 'Pass -RvuxRoot to build and run the local firmware check.'
}

$sdk = (Resolve-Path -LiteralPath $SdkDirectory).Path
$watcom = (Resolve-Path -LiteralPath $WatcomRoot).Path
$mingw = (Resolve-Path -LiteralPath $ToolchainBin).Path
$watcomBin = @('binnt64', 'binnt') | ForEach-Object { Join-Path $watcom $_ } |
    Where-Object { Test-Path -LiteralPath (Join-Path $_ 'wcc386.exe') -PathType Leaf } |
    Select-Object -First 1
if (!$watcomBin) {
    throw 'Open Watcom wcc386.exe was not found.'
}
$output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
$fixture = Join-Path $PSScriptRoot 'sdk_fifo.c'
$rvuxProbe = Join-Path $PSScriptRoot 'rvux_fifo.c'
$dos = Join-Path $sdk 'openspeedy3d'
$windows = Join-Path $sdk 'openrredline'
$oldPath = $env:PATH
$oldWatcom = $env:WATCOM
$oldInclude = $env:INCLUDE
[void] [System.IO.Directory]::CreateDirectory($output)

function Invoke-CheckTool {
    param([string] $Tool, [string[]] $ToolArguments)
    & $Tool @ToolArguments
    if ($LASTEXITCODE -ne 0) {
        throw "$Tool exited with code $LASTEXITCODE."
    }
}

if ($RvuxRoot) {
    $RvuxRoot = (Resolve-Path -LiteralPath $RvuxRoot).Path
    if (!$RvuxBuild) {
        $RvuxBuild = Join-Path $RvuxRoot 'build/ucrt64-static'
    }
    $RvuxBuild = (Resolve-Path -LiteralPath $RvuxBuild).Path
    if ($NativeCompilerBin) {
        $NativeCompilerBin = (Resolve-Path -LiteralPath $NativeCompilerBin).Path
    }
    if ($ReferenceFirmware) {
        $ReferenceFirmware = (Resolve-Path -LiteralPath $ReferenceFirmware).Path
    }
}

Push-Location -LiteralPath $output
try {
    $env:WATCOM = $watcom
    $env:INCLUDE = Join-Path $watcom 'h'
    $env:PATH = @($watcomBin, (Join-Path $watcom 'binw'), $oldPath) -join [IO.Path]::PathSeparator
    Invoke-CheckTool (Join-Path $watcomBin 'wcc386.exe') @(
        '-q', '-bt=dos', '-mf', '-3r', '-w4', '-we', "-i=$dos/include",
        '-fo=fifoprob.obj', $fixture
    )
    Invoke-CheckTool (Join-Path $watcomBin 'wcl386.exe') @(
        '-q', '-bt=dos', '-l=causeway', '-fe=fifoprob.exe', 'fifoprob.obj', (Join-Path $dos 'vlib.lib')
    )

    $env:PATH = @($mingw, $oldPath) -join [IO.Path]::PathSeparator
    Invoke-CheckTool (Join-Path $mingw 'i686-w64-mingw32-gcc.exe') @(
        '-std=c89', '-Wall', '-Wextra', '-Werror', '-O2', '-march=i386', '-fno-stack-protector', '-nostdlib',
        '-Wl,--entry,_openrredline_fifo_entry@0', '-Wl,--major-os-version,4,--minor-os-version,0',
        '-Wl,--major-subsystem-version,4,--minor-subsystem-version,0', '-I', (Join-Path $windows 'include'),
        $fixture, (Join-Path $windows 'libverite.dll.a'), '-luser32', '-lkernel32', '-o', 'win-fifo.exe'
    )
    Copy-Item -LiteralPath (Join-Path $windows 'verite.dll') -Destination . -Force
    if ($RunWindows) {
        Invoke-CheckTool './win-fifo.exe' @()
    }

    if ($RvuxRoot) {
        $env:PATH = if ($NativeCompilerBin) {
            @($NativeCompilerBin, $oldPath) -join [IO.Path]::PathSeparator
        } else {
            $oldPath
        }
        Invoke-CheckTool 'gcc.exe' @(
            '-std=c11', '-Wall', '-Wextra', '-Werror', '-I', (Join-Path $RvuxRoot 'native'),
            '-I', (Join-Path $RvuxRoot 'src/video/rendition/v2x00/include'),
            '-c', $rvuxProbe, '-o', 'rvux-fifo.o'
        )
        Invoke-CheckTool 'g++.exe' @(
            '-static', 'rvux-fifo.o', (Join-Path $RvuxBuild 'libverite_host.a'),
            (Join-Path $RvuxBuild 'rdv2x/librdv2x.a'), '-o', 'rvux-fifo.exe'
        )
        if ($ReferenceFirmware) {
            Invoke-CheckTool './rvux-fifo.exe' @($ReferenceFirmware)
        }
    }
} finally {
    $env:PATH = $oldPath
    $env:WATCOM = $oldWatcom
    $env:INCLUDE = $oldInclude
    Pop-Location
}

Write-Output $output
