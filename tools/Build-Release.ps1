# SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
# Builds SEQ-1 hardware firmware + branded WebMIDI Workbench and stages clean release files in build/release/.
[CmdletBinding()]
param(
    [string]$Version = 'v0.3.1',
    [string]$Toolchain = 'D:\FM1\build\tools\pi32',
    [string]$SourceUrl = 'https://github.com/PaoloQuaranta/SEQ-1'
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))

& (Join-Path $root 'sdk/Build.ps1') -Package -Toolchain $Toolchain -SourceUrl $SourceUrl

$outDir = Join-Path $root 'build/release'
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
Write-Host "SEQ-1 $Version Release staged in: $outDir"
Get-ChildItem -LiteralPath $outDir | Select-Object Name, Length | Format-Table -AutoSize
