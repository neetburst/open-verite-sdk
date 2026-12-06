# SPDX-License-Identifier: MIT
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $ToolchainDirectory,
    [Parameter(Mandatory)] [string] $OutputDirectory,
    [switch] $Win95Pci
)

$ErrorActionPreference = 'Stop'
$toolDirectory = (Resolve-Path -LiteralPath $ToolchainDirectory).Path
$output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
$suffix = if ($IsWindows) { '.exe' } else { '' }
$driver = Join-Path $toolDirectory "verite-local-elf-gcc$suffix"
$linker = Join-Path $toolDirectory "ld$suffix"

function Invoke-Tool {
    param([string] $Program, [string[]] $ToolArguments)
    & $Program @ToolArguments
    if ($LASTEXITCODE -ne 0) {
        throw "$(Split-Path -Leaf $Program) exited with code $LASTEXITCODE."
    }
}

New-Item -ItemType Directory -Force -Path $output | Out-Null
$layout = Join-Path $output 'layout.ld'
$defines = if ($Win95Pci) { @('-DVUC_WIN95_PCI') } else { @() }
Invoke-Tool $driver (@("-B$toolDirectory/", '-x', 'assembler-with-cpp', '-E', '-P', '-nostdinc',
    (Join-Path $PSScriptRoot 'layout.ld.S'), '-o', $layout) + $defines)
$objects = foreach ($unit in 'dispatch', 'fill') {
    $object = Join-Path $output "$unit.o"
    Invoke-Tool $driver (@("-B$toolDirectory/", '-nostdinc', '-c', (Join-Path $PSScriptRoot "$unit.S"), '-o', $object) + $defines)
    $object
}
$image = Join-Path $output $(if ($Win95Pci) { 'open-verite-pci.uc' } else { 'open-verite.uc' })
$pendingImage = Join-Path $output "open-verite-$PID.uc.tmp"
try {
    Invoke-Tool $linker (@('-s', '-T', $layout, '-o', $pendingImage) + $objects)
    Move-Item -LiteralPath $pendingImage -Destination $image -Force
} finally {
    if (Test-Path -LiteralPath $pendingImage) {
        Remove-Item -LiteralPath $pendingImage -Force
    }
}
Write-Host "Built $image"
