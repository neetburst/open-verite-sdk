# SPDX-License-Identifier: MIT
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string] $SourceDirectory,

    [Parameter(Mandatory)]
    [string] $OutputDirectory,

    [string] $HostCc = 'gcc'
)

$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath $SourceDirectory).Path
$version = Get-Content -Raw -LiteralPath (Join-Path $source 'version.c')
if ($version -notmatch 'version_string\s*=\s*"2\.7\.2\.1"') {
    throw 'This bootstrap expects the upstream GCC 2.7.2.1 source tree.'
}

$output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
New-Item -ItemType Directory -Force -Path $output | Out-Null
$suffix = if ($IsWindows) { '.exe' } else { '' }
$executable = Join-Path $output "verite-cpp$suffix"
$config = Join-Path $PSScriptRoot 'cpp'
$units = 'cccp.c', 'cexp.c', 'version.c' | ForEach-Object { Join-Path $source $_ }
& $HostCc -std=gnu89 -O2 -Wno-attributes -Wno-implicit-function-declaration `
    -Wno-int-conversion -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast `
    "-I$config" @units -o $executable
if ($LASTEXITCODE -ne 0) {
    throw "Host compiler exited with code $LASTEXITCODE."
}

Write-Host "Built GNU CPP 2.7.2.1 in $executable"
