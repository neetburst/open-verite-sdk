# SPDX-License-Identifier: MIT
[CmdletBinding()]
param(
    [ValidateSet('All', 'OpenSpeedy3D', 'OpenRRedline')]
    [string] $Target = 'All',

    [string] $OutputDirectory = (Join-Path $PSScriptRoot '../out/open-verite-sdk'),

    [string] $WatcomRoot,

    [string] $ToolchainBin,

    [switch] $RunWindowsSmoke
)

$ErrorActionPreference = 'Stop'
$outputRoot = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)

if ($Target -in 'All', 'OpenSpeedy3D') {
    $buildArguments = @{
        OutputDirectory = Join-Path $outputRoot 'openspeedy3d'
    }
    if ($WatcomRoot) {
        $buildArguments.WatcomRoot = $WatcomRoot
    }
    & (Join-Path $PSScriptRoot 'openspeedy3d/build.ps1') @buildArguments
}

if ($Target -in 'All', 'OpenRRedline') {
    $buildArguments = @{
        OutputDirectory = Join-Path $outputRoot 'openrredline'
        RunSmoke = $RunWindowsSmoke
    }
    if ($ToolchainBin) {
        $buildArguments.ToolchainBin = $ToolchainBin
    }
    & (Join-Path $PSScriptRoot 'openrredline/build.ps1') @buildArguments
}
