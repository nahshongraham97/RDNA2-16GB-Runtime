# SPDX-License-Identifier: MIT
param(
    [Parameter(Mandatory=$true)][string]$InputPackage,
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [Parameter(Mandatory=$true)][string]$SourceCommit,
    [string]$ReleaseId = 'v0.2.2-HIP-Runtime'
)

$ErrorActionPreference = 'Stop'
$source = [IO.Path]::GetFullPath($InputPackage)
$output = [IO.Path]::GetFullPath($OutputDirectory)
$repo = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$packageName = 'RDNA2-16GB-Windows-HIP-gfx1030-v0.2.2'
$destination = Join-Path $output $packageName
$zipPath = Join-Path $output ($packageName + '.zip')

if ($SourceCommit -notmatch '^[a-fA-F0-9]{40}$') { throw 'SourceCommit must be a full 40-character commit SHA.' }
if ($ReleaseId -ne 'v0.2.2-HIP-Runtime') { throw 'This curated package script is pinned to the v0.2.2 package layout.' }
if (!(Test-Path -LiteralPath $source -PathType Container)) { throw 'InputPackage must be the complete, hash-verified v0.2.1 package directory.' }
if ((Test-Path -LiteralPath $destination) -or (Test-Path -LiteralPath $zipPath)) { throw 'The output package or ZIP already exists; choose a fresh output directory.' }

# Validate the old package with this release's identity-check implementation;
# the v0.2.1 launcher predates the package identity helper.
. (Join-Path $PSScriptRoot 'RDNA2.Launcher.ps1')
$inputIdentity = Test-Rdna2PackageRuntime $source
if (!$inputIdentity.verified -or $inputIdentity.release -ne 'v0.2.1-HIP-Runtime') {
    throw 'The input is not the verified v0.2.1 runtime package.'
}

$null = [IO.Directory]::CreateDirectory($output)
$null = [IO.Directory]::CreateDirectory($destination)

function Copy-PackageFile([string]$From, [string]$To) {
    if (!(Test-Path -LiteralPath $From -PathType Leaf)) { throw "Required release file is missing: $From" }
    $parent = Split-Path -Parent $To
    if ($parent) { $null = [IO.Directory]::CreateDirectory($parent) }
    Copy-Item -LiteralPath $From -Destination $To
}

foreach ($directory in @('.kpack', 'bin', 'config', 'licenses', 'webui')) {
    $from = Join-Path $source $directory
    if (!(Test-Path -LiteralPath $from -PathType Container)) { throw "Required runtime directory is missing: $directory" }
    Copy-Item -LiteralPath $from -Destination $destination -Recurse
}

$rootRuntimeFiles = @(
    'AUTHORS', 'LICENSE', 'LICENSE-LAUNCHER.txt', 'THIRD_PARTY_NOTICES.md',
    'dependency-license-manifest.json'
)
foreach ($name in $rootRuntimeFiles) {
    Copy-PackageFile (Join-Path $source $name) (Join-Path $destination $name)
}

$launcherSource = Join-Path $PSScriptRoot ''
$launcherFiles = @(
    'README-FIRST.txt', 'RDNA2.Cache.ps1', 'RDNA2.Job.cs', 'RDNA2.Launcher.ps1',
    'Setup-Msty.cmd', 'Start-RDNA2.cmd', 'Start-RDNA2.ps1', 'refresh-policy.py'
)
foreach ($name in $launcherFiles) {
    Copy-PackageFile (Join-Path $launcherSource $name) (Join-Path $destination $name)
}

$presetDestination = Join-Path $destination 'presets'
$null = [IO.Directory]::CreateDirectory($presetDestination)
Copy-PackageFile (Join-Path $PSScriptRoot 'presets\models.json') (Join-Path $presetDestination 'models.json')

$mstyFiles = @(
    'Setup-Msty.ps1', 'Enable-Msty-Chat-Cache.ps1', 'Enable-Msty-Model-Autoload.ps1',
    'Enable-Msty-Tool-Guard.ps1', 'patch-chat-id.cjs', 'patch-model-selection-autoload.cjs',
    'patch-tool-guard.cjs', 'durable-chat-headers.js', 'tool-guard-bridge.cjs'
)
foreach ($name in $mstyFiles) {
    Copy-PackageFile (Join-Path $repo (Join-Path 'scripts\msty' $name)) (Join-Path $destination (Join-Path 'scripts\msty' $name))
}

$provenancePath = Join-Path $source 'build-provenance.json'
$provenance = Get-Content -LiteralPath $provenancePath -Raw | ConvertFrom-Json
function Set-ProvenanceProperty($Object, [string]$Name, $Value) {
    if ($Object.PSObject.Properties[$Name]) { $Object.$Name = $Value }
    else { $Object | Add-Member -NotePropertyName $Name -NotePropertyValue $Value }
}
Set-ProvenanceProperty $provenance 'release' $ReleaseId
Set-ProvenanceProperty $provenance 'release_commit' $SourceCommit.ToLowerInvariant()
Set-ProvenanceProperty $provenance 'package_source_commit' $SourceCommit.ToLowerInvariant()
Set-ProvenanceProperty $provenance 'package_name' $packageName
Set-ProvenanceProperty $provenance 'base_package' 'v0.2.1-HIP-Runtime'
Set-ProvenanceProperty $provenance 'binary_origin' 'Runtime binaries reused unchanged from the verified v0.2.1 package.'
Set-ProvenanceProperty $provenance 'build_origin' 'Existing verified v0.2.1 runtime package; no binary rebuild in this packaging update.'
Set-ProvenanceProperty $provenance 'preset_catalog_model_count' 32
Set-ProvenanceProperty $provenance 'preset_settings_carried_forward_unchanged' $false
Set-ProvenanceProperty $provenance 'launcher_files_carried_forward_unchanged' $false
Set-ProvenanceProperty $provenance 'clean_full_build_or_gpu_rerun' $false
Set-ProvenanceProperty $provenance 'qualification_scope' 'Launcher/preset/package checks only; no new all-model inference or GPU qualification. Runtime binaries are unchanged from v0.2.1.'
foreach ($row in $provenance.rebuilt_runtime_artifacts) {
    $row.origin = 'Built from the recorded local HIP build; source commit remains recorded in build_source_commit.'
}
$provenanceJson = ConvertTo-Json -InputObject $provenance -Depth 20
$utf8 = New-Object System.Text.UTF8Encoding($false)
[IO.File]::WriteAllText((Join-Path $destination 'build-provenance.json'), $provenanceJson + "`n", $utf8)

$rows = @()
foreach ($file in (Get-ChildItem -LiteralPath $destination -Recurse -File | Sort-Object FullName)) {
    $relative = $file.FullName.Substring($destination.Length + 1).Replace('\', '/')
    $rows += [pscustomobject]@{
        path = $relative
        bytes = [long]$file.Length
        sha256 = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    }
}
$manifest = [ordered]@{
    schema = 1
    package = $packageName
    release = $ReleaseId
    packaging_source_commit = $SourceCommit.ToLowerInvariant()
    base_package = 'v0.2.1-HIP-Runtime'
    curated_contents = $true
    models_or_projectors_included = $false
    preset_catalog_model_count = 32
    file_count_excluding_package_manifest = $rows.Count
    files = $rows
}
$manifestJson = ConvertTo-Json -InputObject $manifest -Depth 12
[IO.File]::WriteAllText((Join-Path $destination 'package-manifest.json'), $manifestJson + "`n", $utf8)

. (Join-Path $PSScriptRoot 'RDNA2.Launcher.ps1')
$packageIdentity = Test-Rdna2PackageRuntime $destination
if (!$packageIdentity.verified -or $packageIdentity.release -ne $ReleaseId -or $packageIdentity.release_commit -ne $SourceCommit.ToLowerInvariant()) {
    throw 'The curated package failed its runtime identity check.'
}
$catalog = Get-Rdna2Presets $destination
if ($catalog.Count -ne 32) { throw "Expected 32 presets in the finished package; found $($catalog.Count)." }
if (@($catalog | Where-Object vision).Count -ne 22 -or
    @($catalog | Where-Object { $_.ini.c -eq '131072' }).Count -ne 1 -or
    @($catalog | Where-Object { $_.ini.c -eq '262144' }).Count -ne 28 -or
    @($catalog | Where-Object { $_.ini.c -eq '500000' }).Count -ne 3) {
    throw 'The finished preset catalog does not match the reviewed 32-model context/projector counts.'
}
$forbiddenPackagePaths = @($rows | Where-Object { $_.path -match '^(benchmarks|docs|historical|tests)/' -or $_.path -match '^scripts/(?!msty/)' })
if ($forbiddenPackagePaths.Count) { throw 'The curated package contains source reports or test-only content.' }

Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($destination, $zipPath, [IO.Compression.CompressionLevel]::Optimal, $false)
$hash = (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
[IO.File]::WriteAllText(($zipPath + '.sha256'), ($hash + '  ' + [IO.Path]::GetFileName($zipPath) + "`n"), $utf8)

[pscustomobject]@{
    package_directory = $destination
    zip = $zipPath
    sha256 = $hash
    release = $ReleaseId
    source_commit = $SourceCommit.ToLowerInvariant()
    model_presets = $catalog.Count
    packaged_files = $rows.Count + 1
    runtime_file_count = $packageIdentity.native_file_count
} | ConvertTo-Json -Compress
