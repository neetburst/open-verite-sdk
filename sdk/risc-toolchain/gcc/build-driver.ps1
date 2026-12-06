# SPDX-License-Identifier: MIT
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $SourceDirectory,
    [Parameter(Mandatory)] [string] $OutputDirectory,
    [string] $HostGcc = 'i686-w64-mingw32-gcc'
)

$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath $SourceDirectory).Path
$compiler = (Get-Command $HostGcc -CommandType Application).Source
$machine = & $compiler -dumpmachine
if ($LASTEXITCODE -ne 0 -or $machine -notmatch '^i[3-6]86-.*-mingw32$') {
    throw 'The Windows GCC 2.7.2.1 driver requires a 32-bit MinGW host compiler.'
}
if ((Get-Content -Raw -LiteralPath (Join-Path $source 'version.c')) -notmatch 'version_string\s*=\s*"2\.7\.2\.1"') {
    throw 'Expected an unpacked GCC 2.7.2.1 source tree.'
}
foreach ($config in 'config.h', 'specs.h', 'multilib.h') {
    if (Test-Path -LiteralPath (Join-Path $source $config)) {
        throw "Use an unconfigured GCC source tree. Found source-local $config."
    }
}

$output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
$generated = Join-Path $output 'gcc-driver-config'
$driverConfig = Join-Path $PSScriptRoot 'driver'
New-Item -ItemType Directory -Force -Path $generated | Out-Null
'#define MULTILIB_SELECT ". ;"' | Set-Content -Encoding ascii -LiteralPath (Join-Path $generated 'multilib.h')
'/* The driver uses its built-in language specs. */' | Set-Content -Encoding ascii -LiteralPath (Join-Path $generated 'specs.h')

$driver = Join-Path $output 'verite-local-elf-gcc.exe'
$compilerDirectory = Split-Path -Parent $compiler
$previousPath = $env:PATH
try {
    $env:PATH = "$compilerDirectory;$previousPath"
    & $compiler -std=gnu89 -w "-I$driverConfig" "-I$generated" "-I$source" `
        (Join-Path $source 'gcc.c') (Join-Path $source 'obstack.c') (Join-Path $source 'version.c') `
        (Join-Path $driverConfig 'win32-driver.c') -o $driver
    if ($LASTEXITCODE -ne 0) { throw 'GNU GCC driver build failed.' }
} finally {
    $env:PATH = $previousPath
}

$target = & $driver -dumpmachine
$version = & $driver -dumpversion
if ($LASTEXITCODE -ne 0 -or $target -ne 'verite-local-elf' -or $version -ne '2.7.2.1') {
    throw 'Unexpected GCC driver target or version.'
}
Write-Host "Built GNU GCC $version driver for $target at $driver"
