# SPDX-License-Identifier: MIT
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string] $OutputDirectory,

    [string] $ToolchainBin,
    [string] $WatcomBin,

    [switch] $RunSmoke,
    [switch] $RunBoardSmoke
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$compilerName = 'i686-w64-mingw32-gcc.exe'
if ($ToolchainBin) {
    $compiler = Join-Path (Resolve-Path -LiteralPath $ToolchainBin).Path $compilerName
} else {
    $command = Get-Command -Name $compilerName -CommandType Application -ErrorAction SilentlyContinue
    if (-not $command) {
        throw "Set -ToolchainBin to the directory containing $compilerName or add it to PATH."
    }
    $compiler = $command.Source
}

$target = & $compiler '-dumpmachine'
if ($LASTEXITCODE -ne 0 -or $target -ne 'i686-w64-mingw32') {
    throw "Expected an i686-w64-mingw32 compiler at $compiler."
}

function Invoke-Compiler {
    param([string[]] $CompilerArguments)

    & $compiler @CompilerArguments
    if ($LASTEXITCODE -ne 0) {
        throw "OpenRRedline build failed with compiler exit code $LASTEXITCODE."
    }
}

$include = Join-Path $PSScriptRoot 'include'
$sdkRoot = Split-Path -Parent $PSScriptRoot
$sharedInclude = Join-Path $sdkRoot 'shared/include'
$compileFlags = @(
    '-std=c89', '-Wall', '-Wextra', '-Werror', '-O2', '-march=i386',
    '-fno-stack-protector', '-I', $include, '-I', $sharedInclude
)
$linkFlags = @(
    '-nostdlib',
    '-Wl,--no-insert-timestamp',
    '-Wl,--major-os-version,4,--minor-os-version,0',
    '-Wl,--major-subsystem-version,4,--minor-subsystem-version,0'
)
$dllFlags = $linkFlags + @('-shared', '-Wl,--entry,0')

$outputPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
if ($WatcomBin) {
    $WatcomBin = (Resolve-Path -LiteralPath $WatcomBin).Path
}
[void] [System.IO.Directory]::CreateDirectory($outputPath)
$originalPath = $env:PATH
Push-Location -LiteralPath $outputPath
try {
    # GCC's helper executables can load libraries from the toolchain's bin directory.
    $env:PATH = "$(Split-Path -Parent $compiler);$originalPath"
    Invoke-Compiler ($compileFlags + $dllFlags + @(
        '-Wl,--entry,_openrredline_error_entry@12',
        (Join-Path $PSScriptRoot 'src/verite/scaffold.c'),
        (Join-Path $PSScriptRoot 'src/verite/error.c'),
        (Join-Path $PSScriptRoot 'src/verite/fifo.c'),
        (Join-Path $PSScriptRoot 'src/verite/board.c'),
        (Join-Path $PSScriptRoot 'src/verite/board_pci.c'),
        (Join-Path $PSScriptRoot 'src/verite/board_draw.c'),
        (Join-Path $PSScriptRoot 'src/affine.c'),
        (Join-Path $PSScriptRoot 'src/verite/offscreen.c'),
        (Join-Path $PSScriptRoot 'src/verite/exports.def'),
        (Join-Path $sdkRoot 'shared/src/raster.c'),
        (Join-Path $sdkRoot 'shared/src/primitive.c'),
        '-lkernel32', '-luser32', '-lgdi32',
        '-Wl,--out-implib,libverite.dll.a', '-o', 'verite.dll'
    ))
    Invoke-Compiler ($compileFlags + $dllFlags + @(
        '-Wl,--entry,_openrredline_redline_entry@12',
        (Join-Path $PSScriptRoot 'src/redline/scaffold.c'),
        (Join-Path $PSScriptRoot 'src/redline/error.c'),
        (Join-Path $PSScriptRoot 'src/redline/offscreen.c'),
        (Join-Path $PSScriptRoot 'src/affine.c'),
        (Join-Path $PSScriptRoot 'src/redline/exports.def'),
        (Join-Path $sdkRoot 'shared/src/primitive.c'),
        'libverite.dll.a', '-lkernel32', '-Wl,--out-implib,libredline.dll.a', '-o', 'redline.dll'
    ))
    Invoke-Compiler ($compileFlags + $linkFlags + @(
        '-Wl,--entry,_openrredline_smoke_entry@0',
        (Join-Path $PSScriptRoot 'tests/link_smoke.c'),
        'libredline.dll.a', 'libverite.dll.a', '-lkernel32',
        '-o', 'openrredline-smoke.exe'
    ))
    Invoke-Compiler ($compileFlags + $linkFlags + @(
        '-Wl,--entry,_openrredline_triangle_entry@0',
        (Join-Path $PSScriptRoot 'tests/triangle_smoke.c'),
        'libredline.dll.a', 'libverite.dll.a', '-lkernel32',
        '-o', 'openrredline-triangle.exe'
    ))
    Invoke-Compiler ($compileFlags + $linkFlags + @(
        '-Wl,--entry,_openrredline_texture_entry@0',
        (Join-Path $PSScriptRoot 'tests/texture_smoke.c'),
        'libredline.dll.a', 'libverite.dll.a', '-lkernel32',
        '-o', 'openrredline-texture.exe'
    ))
    Invoke-Compiler ($compileFlags + $linkFlags + @(
        '-Wl,--entry,_openrredline_depth_entry@0',
        (Join-Path $sdkRoot 'shared/tests/sdk_depth.c'),
        'libredline.dll.a', 'libverite.dll.a', '-lkernel32',
        '-o', 'openrredline-depth.exe'
    ))
    Invoke-Compiler ($compileFlags + $linkFlags + @(
        '-Wl,--entry,_openrredline_alpha_entry@0',
        (Join-Path $sdkRoot 'shared/tests/sdk_alpha.c'),
        'libredline.dll.a', 'libverite.dll.a', '-lkernel32',
        '-o', 'openrredline-alpha.exe'
    ))

    Invoke-Compiler ($compileFlags + $linkFlags + @(
        '-Wl,--entry,_openrredline_async_entry@0',
        (Join-Path $sdkRoot 'shared/tests/sdk_async.c'),
        'libredline.dll.a', 'libverite.dll.a', '-lkernel32',
        '-o', 'openrredline-async.exe'
    ))

    Invoke-Compiler ($compileFlags + $linkFlags + @(
        '-Wl,--entry,_openrredline_effects_entry@0',
        (Join-Path $sdkRoot 'shared/tests/sdk_effects.c'),
        'libredline.dll.a', 'libverite.dll.a', '-lkernel32',
        '-o', 'openrredline-effects.exe'
    ))

    Invoke-Compiler ($compileFlags + $linkFlags + @(
        '-Wl,--entry,_openrredline_presentation_entry@0',
        (Join-Path $PSScriptRoot 'tests/presentation_smoke.c'),
        'libredline.dll.a', 'libverite.dll.a', '-lkernel32', '-luser32', '-lgdi32',
        '-o', 'openrredline-presentation.exe'
    ))

    Invoke-Compiler ($compileFlags + $linkFlags + @(
        '-Wl,--entry,_openrredline_verite_entry@0',
        (Join-Path $PSScriptRoot 'tests/verite_smoke.c'),
        'libredline.dll.a', 'libverite.dll.a', '-lkernel32', '-lgdi32',
        '-o', 'openrredline-verite.exe'
    ))

    Invoke-Compiler ($compileFlags + $linkFlags + @(
        '-Wl,--entry,_openrredline_drawing_entry@0',
        (Join-Path $PSScriptRoot 'tests/drawing_smoke.c'),
        'libredline.dll.a', 'libverite.dll.a', '-lkernel32',
        '-o', 'openrredline-drawing.exe'
    ))
    Invoke-Compiler ($compileFlags + $linkFlags + @(
        '-Wl,--entry,_openrredline_board_entry@0',
        (Join-Path $PSScriptRoot 'tests/board_smoke.c'),
        'libredline.dll.a', 'libverite.dll.a', '-lkernel32', '-o', 'openrredline-board.exe'
    ))
    if ($WatcomBin) {
        & (Join-Path $PSScriptRoot 'win95/build.ps1') -OutputDirectory $outputPath -WatcomBin $WatcomBin
        Invoke-Compiler ($compileFlags + $linkFlags + @(
            '-Wl,--entry,_ovpci_probe_entry@0',
            (Join-Path $PSScriptRoot 'win95/pci_probe.c'),
            (Join-Path $PSScriptRoot 'src/verite/board_pci.c'),
            '-lkernel32', '-luser32', '-o', 'OVPROBE.EXE'
        ))
    }

    $packagedHeaders = Join-Path $outputPath 'include/openrredline'
    [void] [System.IO.Directory]::CreateDirectory($packagedHeaders)
    Copy-Item -LiteralPath (Join-Path $include 'openrredline/redline.h'),
        (Join-Path $include 'openrredline/verite.h') -Destination $packagedHeaders
    Copy-Item -LiteralPath (Join-Path $sdkRoot 'LICENSE') -Destination $outputPath

    if ($RunSmoke) {
        foreach ($probe in @('smoke', 'triangle', 'texture', 'depth', 'alpha', 'async', 'effects', 'presentation', 'verite', 'drawing')) {
            & (Join-Path $outputPath "openrredline-$probe.exe")
            if ($LASTEXITCODE -ne 0) {
                throw "OpenRRedline $probe probe failed with exit code $LASTEXITCODE."
            }
        }
    }
    if ($RunBoardSmoke) {
        & './openrredline-board.exe'
        if ($LASTEXITCODE -ne 0) {
            throw "OpenRRedline board probe failed with exit code $LASTEXITCODE."
        }
    }
} finally {
    $env:PATH = $originalPath
    Pop-Location
}

Write-Output $outputPath
