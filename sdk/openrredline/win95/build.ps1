# SPDX-License-Identifier: MIT
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string] $OutputDirectory,
    [string] $WatcomBin
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
[void] [System.IO.Directory]::CreateDirectory($out)
if ($WatcomBin) {
    $WatcomBin = (Resolve-Path -LiteralPath $WatcomBin).Path
    $assembler = Join-Path $WatcomBin 'wasm.exe'
    $compiler = Join-Path $WatcomBin 'wcc386.exe'
    $linker = Join-Path $WatcomBin 'wlink.exe'
} else {
    $assembler = (Get-Command wasm.exe -CommandType Application).Source
    $compiler = (Get-Command wcc386.exe -CommandType Application).Source
    $linker = (Get-Command wlink.exe -CommandType Application).Source
}

Push-Location -LiteralPath $out
try {
    & $assembler '-zq' '-we' '-fo=ovpci.obj' (Join-Path $PSScriptRoot 'ovpci.asm')
    if ($LASTEXITCODE -ne 0) { throw "VxD assembly failed with exit code $LASTEXITCODE." }
    & $compiler '-zq' '-we' '-w4' '-3s' '-mf' '-s' '-zl' '-ot' '-fo=driver.obj' (Join-Path $PSScriptRoot 'driver.c')
    if ($LASTEXITCODE -ne 0) { throw "VxD compilation failed with exit code $LASTEXITCODE." }
    @(
        'format windows vxd dynamic'
        'option quiet, nodefaultlibs'
        'segment class DATA shared preload'
        'name OVPCI.VXD'
        'file ovpci.obj, driver.obj'
        'export OVPCI_DDB.1'
    ) | Set-Content -LiteralPath 'ovpci.lnk' -Encoding ascii
    & $linker '@ovpci.lnk'
    if ($LASTEXITCODE -ne 0) { throw "VxD link failed with exit code $LASTEXITCODE." }
    # VXDLDR requires the ordinal-one descriptor entry to be exported and shared.
    $driverPath = Join-Path $out 'OVPCI.VXD'
    $image = [System.IO.File]::ReadAllBytes($driverPath)
    $le = [BitConverter]::ToInt32($image, 0x3c)
    if ($image[$le] -ne 0x4c -or $image[$le + 1] -ne 0x45) { throw 'Expected an LE VxD.' }
    $entry = $le + [BitConverter]::ToInt32($image, $le + 0x5c)
    if ($image[$entry] -ne 1 -or $image[$entry + 1] -ne 3) { throw 'Expected one 32-bit VxD descriptor entry.' }
    $image[$entry + 4] = $image[$entry + 4] -bor 0x03
    # Microsoft VxDs align the first file-backed page to a sector boundary.
    $pageOffset = [BitConverter]::ToInt32($image, $le + 0x80)
    $padding = (512 - ($pageOffset % 512)) % 512
    if ($padding) {
        $padded = [byte[]]::new($image.Length + $padding)
        [Array]::Copy($image, 0, $padded, 0, $pageOffset)
        [Array]::Copy($image, $pageOffset, $padded, $pageOffset + $padding, $image.Length - $pageOffset)
        foreach ($field in 0x80, 0x88, 0x98, 0xb8) {
            $offset = [BitConverter]::ToInt32($image, $le + $field)
            if ($offset -ge $pageOffset) {
                [BitConverter]::GetBytes([int] ($offset + $padding)).CopyTo($padded, $le + $field)
            }
        }
        $image = $padded
    }
    [System.IO.File]::WriteAllBytes($driverPath, $image)
} finally {
    Pop-Location
}
