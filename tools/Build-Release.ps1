# SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
# Stage firmware and the matching offline Workbench. Keep device tests separate from releases.
[CmdletBinding()]
param(
    [string]$Version,
    [string]$Toolchain = 'D:\FM1\build\tools\pi32',
    [string]$SourceUrl = 'https://github.com/PaoloQuaranta/SEQ-1',
    [switch]$HardwareTest
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))

. (Join-Path $PSScriptRoot 'Seq1-Brand.ps1')
if (!$Version) { $Version = Get-Seq1Version }

# The frozen SDK binaries keep their original optimization. The PI32 clang
# driver supports argument overrides for the application units compiled by
# the SDK script. Select size optimization without modifying the SDK kit.
$oldClangOverride = $env:CCC_OVERRIDE_OPTIONS
try {
    $env:CCC_OVERRIDE_OPTIONS = '#x-O2 +-Oz'
    & (Join-Path $root 'sdk/Build.ps1') -Package -Toolchain $Toolchain -SourceUrl $SourceUrl
} finally {
    $env:CCC_OVERRIDE_OPTIONS = $oldClangOverride
}

# Record the effective compiler arguments for reproducing this build.
$commandsPath = Join-Path $root 'build/dx7/compile_commands.json'
$commands = Get-Content -LiteralPath $commandsPath -Raw | ConvertFrom-Json
foreach ($command in $commands) {
    $command.arguments = @($command.arguments | Where-Object { $_ -ne '-O2' }) + '-Oz'
}
[IO.File]::WriteAllText($commandsPath, (ConvertTo-Json -InputObject @($commands) -Depth 6), [Text.UTF8Encoding]::new($false))

$outDir = Join-Path $root $(if ($HardwareTest) { 'build/hw-test' } else { 'build/release' })
[IO.Directory]::CreateDirectory($outDir) | Out-Null

$fwSrc   = Join-Path $root 'build/dx7/generated/FM1_OFFICIAL_OPEN.fwsc'
$htmlSrc = Join-Path $root 'build/official-web/FM1-Official-Open-Source.html'

$fwName   = "SEQ-1_$Version.fwsc"
$htmlName = "SEQ-1_${Version}_Workbench.html"

Copy-Item -LiteralPath $fwSrc   -Destination (Join-Path $outDir $fwName)   -Force
Copy-Item -LiteralPath $htmlSrc -Destination (Join-Path $outDir $htmlName) -Force
Copy-Item -LiteralPath $htmlSrc -Destination (Join-Path $outDir 'index.html') -Force

$utf8 = New-Object Text.UTF8Encoding $false
$sums = @($fwName, $htmlName, 'index.html') | ForEach-Object {
    $h = (Get-FileHash -LiteralPath (Join-Path $outDir $_) -Algorithm SHA256).Hash.ToLowerInvariant()
    "$h  $_"
}
[IO.File]::WriteAllText((Join-Path $outDir 'SHA256SUMS.txt'), ($sums -join "`n") + "`n", $utf8)

Write-Host ""
Write-Host "SEQ-1 $Version staged in: $outDir"
Get-ChildItem -LiteralPath $outDir | Select-Object Name, Length | Format-Table -AutoSize
