# SPDX-License-Identifier: MIT
param(
    [Parameter(Mandatory=$true)][string]$BuildDirectory,
    [Parameter(Mandatory=$true)][string]$SdkDirectory,
    [Parameter(Mandatory=$true)][string]$NoticePackage,
    [Parameter(Mandatory=$true, HelpMessage='Path to the actual final build receipt, including all eleven native artifact hashes and byte lengths.')][string]$BaselineManifest,
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [Parameter(Mandatory=$true)][string]$SourceCommit,
    [string]$ReleaseId = 'v0.2.3-HIP-Runtime',
    [string]$GateReceipt,
    [string]$PythonExe = 'python'
)
$ErrorActionPreference = 'Stop'
if ($SourceCommit -notmatch '^[a-fA-F0-9]{40}$') { throw 'SourceCommit must be a full packaging commit SHA.' }
if ($ReleaseId -ne 'v0.2.3-HIP-Runtime') { throw 'This recipe is for v0.2.3-HIP-Runtime.' }
$arguments = @('-B', (Join-Path $PSScriptRoot 'create_portable_release.py'),
    '--build', $BuildDirectory, '--sdk', $SdkDirectory, '--notice-package', $NoticePackage,
    '--baseline-manifest', $BaselineManifest, '--output', $OutputDirectory,
    '--source-commit', $SourceCommit, '--release', $ReleaseId)
if ($GateReceipt) { $arguments += @('--gate-receipt', $GateReceipt) }
& $PythonExe @arguments
if ($LASTEXITCODE -ne 0) { throw 'Portable preparation failed; partial task output retained for review.' }
