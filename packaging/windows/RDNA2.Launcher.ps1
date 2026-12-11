# SPDX-License-Identifier: MIT
Set-StrictMode -Version 2
. (Join-Path $PSScriptRoot 'RDNA2.Cache.ps1')

function Get-Rdna2DataDirectory([string]$Root) {
 $full=[IO.Path]::GetFullPath($Root);$sha=[Security.Cryptography.SHA256]::Create()
 try{$id=([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($full.ToLowerInvariant())))).Replace('-','').Substring(0,12).ToLowerInvariant()}finally{$sha.Dispose()}
 $candidates=New-Object Collections.Generic.List[string];$candidates.Add((Join-Path $full 'user-data'))
 $local=[Environment]::GetFolderPath('LocalApplicationData');if($local){$candidates.Add((Join-Path (Join-Path $local 'RDNA2Runtime') $id))}
 $candidates.Add((Join-Path (Join-Path ([IO.Path]::GetTempPath()) 'RDNA2Runtime') $id))
 foreach($candidate in $candidates){
  try{
   [IO.Directory]::CreateDirectory($candidate)|Out-Null
   $probe=Join-Path $candidate ('.writable-'+[Guid]::NewGuid().ToString('N'))
   $stream=New-Object IO.FileStream($probe,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None,1,[IO.FileOptions]::DeleteOnClose)
   $stream.Dispose();return [IO.Path]::GetFullPath($candidate)
  }catch{}
 }
 throw 'No writable per-installation or per-user data folder is available.'
}
function Get-Rdna2MemoryArchiveDirectory([string]$DataDirectory) {
 if([string]::IsNullOrWhiteSpace($DataDirectory)){throw 'A writable persistent data directory is required for the memory archive.'}
 return [IO.Path]::GetFullPath((Join-Path ([IO.Path]::GetFullPath($DataDirectory)) 'memory-archive'))
}

function Test-Rdna2PackageRuntime([string]$Root) {
 $rootPath=[IO.Path]::GetFullPath($Root)
 $manifestPath=Join-Path $rootPath 'package-manifest.json'
 $provenancePath=Join-Path $rootPath 'build-provenance.json'
 $hasManifest=Test-Path -LiteralPath $manifestPath -PathType Leaf
 $hasProvenance=Test-Path -LiteralPath $provenancePath -PathType Leaf
 if(!$hasManifest -and !$hasProvenance){return [pscustomobject]@{verified=$false;release='unversioned-local-build';release_commit=''}}
 if(!$hasManifest -or !$hasProvenance){throw 'Release package metadata is incomplete; refusing to launch a potentially stale or mixed runtime.'}
 try{
  $manifest=Get-Content -LiteralPath $manifestPath -Raw|ConvertFrom-Json
  $provenance=Get-Content -LiteralPath $provenancePath -Raw|ConvertFrom-Json
 }catch{throw ('Release package metadata could not be parsed: '+$_.Exception.Message)}
 if($manifest.schema -ne 1 -or [string]::IsNullOrWhiteSpace([string]$manifest.release) -or
    $provenance.release -ne $manifest.release -or
    [string]$manifest.packaging_source_commit -notmatch '^[a-fA-F0-9]{40}$' -or
    [string]$provenance.release_commit -notmatch '^[a-fA-F0-9]{40}$' -or
    [string]$manifest.packaging_source_commit -ine [string]$provenance.release_commit){
  throw 'Release package identity does not match build provenance; refusing to launch.'
 }
 $required=@('bin/llama-server.exe','bin/llama-server-impl.dll','bin/llama.dll','bin/ggml-base.dll','bin/ggml-hip.dll')
 $nativeRows=@($manifest.files|Where-Object{([string]$_.path -match '^bin/[^/]+\.(exe|dll)$')})
 foreach($relative in $required){
  if(@($nativeRows|Where-Object{[string]$_.path -ceq $relative}).Count -ne 1){throw "Release package manifest is missing a unique runtime entry: $relative"}
 }
 foreach($entry in $nativeRows){
  $relative=[string]$entry.path
  if($relative -match '(^|/)\.\.?(/|$)' -or [string]$entry.sha256 -notmatch '^[a-fA-F0-9]{64}$' -or [long]$entry.bytes -lt 1){
   throw "Invalid runtime entry in package manifest: $relative"
  }
  $nativePath=Join-Path $rootPath ($relative.Replace('/','\'))
  if(!(Test-Path -LiteralPath $nativePath -PathType Leaf)){throw "Release runtime file is missing: $relative"}
  $file=Get-Item -LiteralPath $nativePath
  if([long]$file.Length -ne [long]$entry.bytes){throw "Release runtime size differs from its manifest: $relative"}
  $hash=(Get-FileHash -LiteralPath $nativePath -Algorithm SHA256).Hash.ToLowerInvariant()
  if($hash -cne ([string]$entry.sha256).ToLowerInvariant()){throw "Release runtime hash differs from its manifest: $relative"}
 }
 return [pscustomobject]@{verified=$true;release=[string]$manifest.release;release_commit=[string]$provenance.release_commit;native_file_count=$nativeRows.Count}
}

function ConvertTo-Rdna2Hashtable($Value) {
 if($null -eq $Value){return $null}
 if($Value -is [Collections.IDictionary]){$out=@{};foreach($key in $Value.Keys){$out[$key]=ConvertTo-Rdna2Hashtable $Value[$key]};return $out}
 if($Value -is [pscustomobject]){$out=@{};foreach($property in $Value.PSObject.Properties){$out[$property.Name]=ConvertTo-Rdna2Hashtable $property.Value};return $out}
 if($Value -is [array]){return ,@($Value|ForEach-Object{ConvertTo-Rdna2Hashtable $_})}
 return $Value
}
function Get-Rdna2Presets([string]$Root) {
 $catalog=Get-Content -LiteralPath (Join-Path $Root 'presets\models.json') -Raw|ConvertFrom-Json
 $rows=@($catalog.models)
 if($catalog.schema -ne 3 -or [int]$catalog.model_count -ne $rows.Count -or $rows.Count -lt 1){throw 'The package preset catalog is missing or has an unsupported schema.'}
 $seen=[Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
 foreach($entry in $rows){
  if(!$seen.Add([string]$entry.model_id) -or $entry.model_id -notmatch '(?i)^[^/\\\x00-\x1f]+\.gguf$' -or $entry.ini.'cache-type-k' -ne 'q8_0' -or $entry.ini.'cache-type-v' -ne 'q8_0' -or
     $entry.ini.temp -ne '0.4' -or $entry.request.temperature -ne 0.4 -or
     $entry.request.max_tokens -ne 32768 -or $entry.ini.threads -ne '8' -or
     $entry.ini.'threads-batch' -ne '8' -or $entry.ini.b -ne '512' -or
     $entry.ini.ub -ne '64' -or $entry.ini.'load-mode' -ne 'dio' -or
     $entry.ini.'ctx-checkpoints' -ne '32' -or $entry.ini.'checkpoint-min-step' -ne '8192' -or
     $entry.ini.'n-predict' -ne '32768' -or $entry.request.parallel_tool_calls -ne $false -or
     [int]$entry.ini.c -lt 1 -or [int]$entry.ini.c -gt 750000 -or [int]$entry.ini.'n-gpu-layers' -lt 0 -or
     [int]$entry.ini.'n-gpu-layers' -gt 99){throw "Invalid q8-KV release preset: $($entry.model_id)"}
  if($entry.PSObject.Properties.Name -contains 'native_context_length'){
   if([long]$entry.native_context_length -lt 1 -or [long]$entry.ini.c -gt [long]$entry.native_context_length){throw "Preset exceeds its native context: $($entry.model_id)"}
  }
  if($entry.ini.PSObject.Properties.Name -contains 'lazy-mode'){
   if($entry.ini.'lazy-mode' -notin @('on','auto','off')){throw 'Invalid lazy-mode'}
  }
  if($entry.ini.PSObject.Properties.Name -contains 'ple'){
   if([string]$entry.ini.ple -notmatch '^@MODEL_ROOT@/[^/\\,\x00-\x1f]+$' -or $entry.ini.'lazy-mode' -ne 'on'){throw 'Invalid PLE companion preset'}
  }
  if([bool]$entry.vision -ne ($entry.ini.PSObject.Properties.Name -contains 'mmproj')){throw "Vision/projector mismatch: $($entry.model_id)"}
 }
 return $rows
}
function Get-Rdna2DisplayName([string]$Id) {
 if($Id -like 'empero-ai_Qwythos*'){return 'Qwythos v2 9B Q8_0'}
 if($Id -like 'Qwen3.5-9B-Claude-3xMerge*'){return 'Qwen3.5 9B 3xMerge Heretic Q8_0 (vision)'}
 if($Id -like 'Qwythos-9B-Claude-Mythos-5-1M-uncensored-heretic*'){return 'Qwythos Mythos 1M Heretic Q8_0 (vision)'}
 if($Id -like 'B1-9B*'){return 'B1 9B Q8_0'}
 if($Id -like 'DeepSeek-V4-Pro-Qwen3.5-9B-Tema_Q*'){return 'DeepSeek Tema_Q Abliterated 9B Q8_0'}
 if($Id -like 'DeepSeek-V4-Pro-Qwen3.5-9B-UNCENSORED*'){return 'DeepSeek Uncensored Heretic 9B Q8_0'}
 return [IO.Path]::GetFileNameWithoutExtension($Id)
}
function New-Rdna2Settings {return @{schema=2;lastPreset='';models=@{};limits=@{MaxSystemRamBytes=14000000000;MinFreeRamMiB=2048};GpuIndex='0';Port=8080}}
function Read-Rdna2Settings([string]$File) {
 if(!(Test-Path -LiteralPath $File)){return New-Rdna2Settings}
 $settings=ConvertTo-Rdna2Hashtable (Get-Content -LiteralPath $File -Raw|ConvertFrom-Json)
 if($settings.schema -eq 1 -and $settings.models -is [Collections.IDictionary] -and $settings.limits -is [Collections.IDictionary]){
  $old=[double]$settings.limits.MaxSystemRamMiB
  if([double]::IsNaN($old) -or $old -lt 512 -or $old -gt 6144){throw 'Invalid version 1 RAM limit in settings file.'}
  $settings.limits.MaxSystemRamBytes=if($old -eq 6144){[int64]14000000000}else{[int64][math]::Round($old*1MB)}
  [void]$settings.limits.Remove('MaxSystemRamMiB');$settings.schema=2
  Write-Rdna2Settings $File $settings
 }
 if($settings.schema -ne 2 -or !($settings.models -is [Collections.IDictionary])){throw 'Invalid settings file. Rename it to reset local configuration.'}
 Test-Rdna2Limits $settings.limits|Out-Null
 if([string]$settings.GpuIndex -notmatch '^\d{1,2}$' -or [int]$settings.Port -lt 1024 -or [int]$settings.Port -gt 65535){throw 'Invalid saved GPU index or port.'}
 return $settings
}
function Write-Rdna2Settings([string]$File,$Settings) {
 $dir=Split-Path -Parent $File;New-Item -ItemType Directory -Force -Path $dir|Out-Null
 $temp=$File+'.new';[IO.File]::WriteAllBytes($temp,[Text.UTF8Encoding]::new($false).GetBytes(($Settings|ConvertTo-Json -Depth 16)))
 $null=[Text.Encoding]::UTF8.GetString([IO.File]::ReadAllBytes($temp))|ConvertFrom-Json
 if(Test-Path -LiteralPath $File){Copy-Item -LiteralPath $File -Destination ($File+'.previous') -Force}
 Move-Item -LiteralPath $temp -Destination $File -Force
}
function Test-Rdna2Limits($Limits) {
 $max=[double]$Limits.MaxSystemRamBytes;$min=[double]$Limits.MinFreeRamMiB
 if([double]::IsNaN($max) -or [double]::IsNaN($min) -or $max -lt (512*1MB) -or $max -gt 14000000000 -or $min -lt 2048 -or $min -gt 1048576){throw 'Limits must keep system RAM usage at or below 14,000,000,000 bytes and at least 2048 MiB free.'}
 return $true
}
function Test-Rdna2Budget([double]$FreeMiB,[double]$AggregateMiB,$Limits,[double]$CommitHeadroomMiB=[double]::PositiveInfinity) {
 Test-Rdna2Limits $Limits|Out-Null
 if([double]::IsNaN($FreeMiB) -or [double]::IsNaN($AggregateMiB) -or [double]::IsInfinity($FreeMiB) -or [double]::IsInfinity($AggregateMiB) -or $FreeMiB -lt 0 -or $AggregateMiB -lt 0){return 'Resource telemetry unavailable'}
 if([double]::IsNaN($CommitHeadroomMiB) -or $CommitHeadroomMiB -lt 192){return 'System commit headroom below 192 MiB'}
 if($FreeMiB -lt [double]$Limits.MinFreeRamMiB){return 'Free system RAM reserve reached'}
 if(($AggregateMiB*1MB) -gt [double]$Limits.MaxSystemRamBytes){return 'System RAM usage limit reached'}
 return ''
}
function Test-Rdna2File([string]$File,[string]$Expected,[switch]$Template) {
 if([string]::IsNullOrWhiteSpace($File) -or $File.IndexOfAny([char[]]"`r`n`0") -ge 0 -or !(Test-Path -LiteralPath $File -PathType Leaf)){throw "File is missing: $Expected"}
 if($Template){if((Get-Item -LiteralPath $File).Length -gt 1MB){throw 'The Jinja template exceeds the size limit.'};return $true}
 if(![string]::Equals([IO.Path]::GetFileName($File),$Expected,[StringComparison]::OrdinalIgnoreCase)){throw "This preset expects the filename: $Expected"}
 $stream=[IO.File]::Open($File,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::ReadWrite)
 try{$bytes=New-Object byte[] 4;if($stream.Length -lt 24 -or $stream.Read($bytes,0,4) -ne 4 -or [Text.Encoding]::ASCII.GetString($bytes) -ne 'GGUF'){throw "Not a valid GGUF header: $Expected"}}finally{$stream.Dispose()}
 return $true
}
function Test-Rdna2ModelPaths($Preset,$Paths) {
 Test-Rdna2File $Paths.model $Preset.model_id|Out-Null
 if($Preset.vision){$expected=[IO.Path]::GetFileName(([string]$Preset.ini.mmproj).Replace('/','\'));Test-Rdna2File $Paths.projector $expected|Out-Null}
 if($Preset.ini.PSObject.Properties.Name -contains 'chat-template-file'){Test-Rdna2File $Paths.template 'GLM OpenAI-tools Jinja template' -Template|Out-Null}
 if($Preset.ini.PSObject.Properties.Name -contains 'ple'){$expected=([string]$Preset.ini.ple).Substring(13);Test-Rdna2File $Paths.ple $expected|Out-Null}
 return $true
}
function Select-Rdna2File([string]$Title,[string]$Expected,[switch]$Template,[switch]$ConsoleOnly) {
 if(!$ConsoleOnly){try{Add-Type -AssemblyName System.Windows.Forms;$dialog=New-Object Windows.Forms.OpenFileDialog;$dialog.Title=$Title;$dialog.FileName=$Expected;$dialog.Filter=$(if($Template){'Jinja templates|*.jinja;*.j2;*.txt|All files|*.*'}else{'GGUF files|*.gguf|All files|*.*'});$dialog.CheckFileExists=$true;if($dialog.ShowDialog() -eq 'OK'){return $dialog.FileName};return $null}catch{Write-Host 'File picker unavailable. Use a file or folder path below.'}}
 while($true){$value=(Read-Host "$Title - enter a full file path, folder to browse, or blank to cancel").Trim('"');if(!$value){return $null};if(Test-Path -LiteralPath $value -PathType Container){$files=@(Get-ChildItem -LiteralPath $value -File|Where-Object{if($Template){$_.Extension -in @('.jinja','.j2','.txt')}else{$_.Extension -eq '.gguf'}});for($i=0;$i -lt $files.Count;$i++){Write-Host "[$($i+1)] $($files[$i].Name)"};$pick=Read-Host 'File number';$number=0;if([int]::TryParse($pick,[ref]$number) -and $number -gt 0 -and $number -le $files.Count){return $files[$number-1].FullName}}elseif(Test-Path -LiteralPath $value -PathType Leaf){return [IO.Path]::GetFullPath($value)}else{Write-Host 'That file or folder does not exist.'}}
}
function Set-Rdna2ModelPaths($Preset,$Settings,[switch]$ConsoleOnly,[switch]$Replace) {
 $id=$Preset.model_id;$paths=@{model='';projector='';template='';ple=''}
 if(!$Replace -and $Settings.models.ContainsKey($id)){$paths=$Settings.models[$id]}
 $needed=@(@{key='model';expected=$id;title='Choose model GGUF';template=$false})
  if($Preset.vision){$needed+=@{key='projector';expected=[IO.Path]::GetFileName(([string]$Preset.ini.mmproj).Replace('/','\'));title='Choose the matching vision projector';template=$false}}
 if($Preset.ini.PSObject.Properties.Name -contains 'chat-template-file'){$needed+=@{key='template';expected='glm4-openai-tools.jinja';title='Choose the compatible GLM OpenAI-tools Jinja template';template=$true}}
 if($Preset.ini.PSObject.Properties.Name -contains 'ple'){$needed+=@{key='ple';expected=([string]$Preset.ini.ple).Substring(13);title='Choose the matching PLE tensor companion';template=$false}}
 foreach($item in $needed){$ok=$false;try{Test-Rdna2File $paths[$item.key] $item.expected -Template:$item.template|Out-Null;$ok=$true}catch{};if(!$ok){Write-Host $item.expected;$chosen=Select-Rdna2File $item.title $item.expected -Template:$item.template -ConsoleOnly:$ConsoleOnly;if(!$chosen){throw 'Selection cancelled. Saved configuration was not changed.'};$paths[$item.key]=$chosen;Test-Rdna2File $chosen $item.expected -Template:$item.template|Out-Null}}
 Test-Rdna2ModelPaths $Preset $paths|Out-Null;$Settings.models[$id]=$paths;return $paths
}
function ConvertTo-Rdna2Argument([string]$Value) {
 if($Value.IndexOfAny([char[]]"`r`n`0") -ge 0){throw 'Invalid command argument'}
 if($Value -notmatch '[\s"]'){return $Value}
 $escaped=[regex]::Replace($Value,'(\\*)"','$1$1\"');$escaped=[regex]::Replace($escaped,'(\\+)$','$1$1');return '"'+$escaped+'"'
}
function New-Rdna2Arguments($Preset,$Paths,[int]$Port,[string]$WebRoot,[string]$UiConfig,[string]$DataDirectory='') {
 Test-Rdna2ModelPaths $Preset $Paths|Out-Null
 $preserveReasoning=[bool](Get-Rdna2CacheValue $Preset 'preserve_historical_reasoning' $false)
 if($preserveReasoning){$Paths.template=New-Rdna2ReasoningTemplate -Root $PSScriptRoot -Preset $Preset -Paths $Paths -DataDirectory $DataDirectory}
 if($Port -lt 1024 -or $Port -gt 65535){throw 'Invalid localhost port'}
 $aliases=@{c='ctx-size';b='batch-size';ub='ubatch-size';np='parallel';temp='temp'}
 $values=New-Object Collections.Generic.List[string]
 foreach($property in $Preset.ini.PSObject.Properties){$key=$property.Name;$value=[string]$property.Value;if($key -eq 'model'){$value=$Paths.model}elseif($key -eq 'mmproj'){$value=$Paths.projector}elseif($key -eq 'chat-template-file'){$value=$Paths.template}elseif($key -eq 'ple'){$value=$Paths.ple};if($aliases.ContainsKey($key)){$key=$aliases[$key]};$values.Add('--'+$key);$values.Add($value)}
 if($preserveReasoning -and !($Preset.ini.PSObject.Properties.Name -contains 'chat-template-file')){$values.Add('--chat-template-file');$values.Add([string]$Paths.template)}
 foreach($value in @('--host','127.0.0.1','--port',[string]$Port,'--alias',$Preset.model_id,'--jinja','--n-predict','32768','--image-max-tokens','512','--webui','--path',$WebRoot,'--ui-config-file',$UiConfig)){$values.Add([string]$value)}
 return ,$values.ToArray()
}
function New-Rdna2UiConfig($Preset) {return @{max_tokens=32768;temperature=[double]$Preset.request.temperature;top_p=0.95;top_k=20;min_p=0;repeat_penalty=1;presence_penalty=0;frequency_penalty=0;customJson='{"parallel_tool_calls":false}';titleGenerationUseLLM=$false}}
function Get-Rdna2FreePort([int]$First) {
 for($port=$First;$port -le [math]::Min(65535,$First+30);$port++){$listener=$null;try{$listener=New-Object Net.Sockets.TcpListener([Net.IPAddress]::Loopback,$port);$listener.Start();return $port}catch{}finally{if($listener){$listener.Stop()}}};throw 'No free localhost port was found.'
}
function Get-Rdna2GpuSystemMiB([int[]]$ProcessIds,$Category) {
 $total=0.0;$instances=$Category.GetInstanceNames()
 foreach($processId in $ProcessIds){foreach($instance in $instances){if($instance -notmatch ('^pid_'+$processId+'_')){continue};$counter=$null;try{$counter=New-Object Diagnostics.PerformanceCounter('GPU Process Memory','Shared Usage',$instance,$true);$total+=$counter.NextValue()/1MB}finally{if($counter){$counter.Dispose()}}}}
 return $total
}
function Start-Rdna2Runtime([string]$Root,$Preset,$Paths,$Settings,[switch]$NoBrowser) {
 $exe=Join-Path $Root 'bin\llama-server.exe';if(!(Test-Path -LiteralPath $exe)){throw 'Packaged bin\llama-server.exe is missing. Extract the complete Windows release archive.'}
 $data=Get-Rdna2DataDirectory $Root;$memoryArchive=Get-Rdna2MemoryArchiveDirectory $data;$logs=Join-Path $data 'logs';$tmp=Join-Path $data 'tmp';$webRoot=Join-Path $data 'webui';foreach($dir in @($data,$memoryArchive,$logs,$tmp,$webRoot)){New-Item -ItemType Directory -Force -Path $dir|Out-Null}
 foreach($asset in @('index.html','app.js','style.css')){Copy-Item -LiteralPath (Join-Path (Join-Path $Root 'webui') $asset) -Destination (Join-Path $webRoot $asset) -Force}
 $env:TEMP=$tmp;$env:TMP=$tmp
 if(!('RDNA2Portable.OwnedJob' -as [type])){Add-Type -Path (Join-Path $Root 'RDNA2.Job.cs')}
 $freeCounter=New-Object Diagnostics.PerformanceCounter('Memory','Available MBytes','',$true)
 $commitCounter=New-Object Diagnostics.PerformanceCounter('Memory','Committed Bytes','',$true)
 $commitLimitCounter=New-Object Diagnostics.PerformanceCounter('Memory','Commit Limit','',$true)
 try{$gpuCategory=New-Object Diagnostics.PerformanceCounterCategory('GPU Process Memory');$null=$gpuCategory.GetInstanceNames()}catch{$freeCounter.Dispose();$commitCounter.Dispose();$commitLimitCounter.Dispose();throw 'GPU Process Memory counters are unavailable. The launcher cannot safely monitor GPU allocations in system RAM. Check the AMD driver and Windows performance counters.'}
 $available=[double]$freeCounter.NextValue();$reason=Test-Rdna2Budget $available 0 $Settings.limits;if($reason){$freeCounter.Dispose();$commitCounter.Dispose();$commitLimitCounter.Dispose();throw "$reason. Close memory-heavy applications before loading a model."}
 $port=Get-Rdna2FreePort ([int]$Settings.Port);$uri="http://127.0.0.1:$port/";$ui=New-Rdna2UiConfig $Preset;$uiFile=Join-Path $data 'ui-config.json';$ui|ConvertTo-Json|Set-Content -LiteralPath $uiFile -Encoding UTF8
 $public=@{model=$Preset.model_id;label=(Get-Rdna2DisplayName $Preset.model_id);vision=[bool]$Preset.vision;context=[int]$Preset.ini.c;max_tokens=32768;temperature=[double]$Preset.request.temperature;cacheTypeK=[string]$Preset.ini.'cache-type-k';cacheTypeV=[string]$Preset.ini.'cache-type-v';automaticSSD=$true;systemRamCapGB=[math]::Round([double]$Settings.limits.MaxSystemRamBytes/1e9,2);freeRamFloorGB=[math]::Round([double]$Settings.limits.MinFreeRamMiB*1MB/1e9,2)}
 $argumentsList=New-Rdna2Arguments $Preset $Paths $port $webRoot $uiFile $data
 @{executable=$exe;workingDirectory=(Join-Path $Root 'bin');arguments=$argumentsList;apiBase=($uri+'v1');modelAlias=$Preset.model_id;automaticSSD=$true;memoryArchiveDirectory=$memoryArchive;systemRamCapGB=[math]::Round([double]$Settings.limits.MaxSystemRamBytes/1e9,2);freeRamFloorGB=[math]::Round([double]$Settings.limits.MinFreeRamMiB*1MB/1e9,2)}|ConvertTo-Json -Depth 8|Set-Content -LiteralPath (Join-Path $data 'last-launch-arguments.json') -Encoding UTF8
 $stamp=[DateTime]::UtcNow.ToString('yyyyMMddTHHmmssZ');$resourceFile=Join-Path $logs "$stamp-resources.csv";'Time,CPUPercentWholeMachine,NativeResidentMiB,GpuSystemRamMiB,SystemRamAggregateMiB,AvailableMiB,CommitHeadroomMiB,Action'|Set-Content -LiteralPath $resourceFile
 $saved=@{};$environment=Get-Content -LiteralPath (Join-Path $Root 'config\runtime-env.json') -Raw|ConvertFrom-Json
 $changes=@{};foreach($property in $environment.environment.PSObject.Properties){$changes[$property.Name]=[string]$property.Value}
 foreach($entry in [Environment]::GetEnvironmentVariables('Process').Keys){if([string]$entry -like 'LLAMA_ARG_*'){$changes[[string]$entry]=$null}}
 foreach($property in $environment.environment.PSObject.Properties){$changes[$property.Name]=[string]$property.Value}
 $changes.HIP_VISIBLE_DEVICES=[string]$Settings.GpuIndex;$changes.HSA_OVERRIDE_GFX_VERSION=$null;$changes.PATH=(Join-Path $Root 'bin')+';'+$env:PATH
 $changes.LLAMA_MEMORY_ARCHIVE_DIR=$memoryArchive
 . (Join-Path $Root 'RDNA2.Cache.ps1')
 $cacheEnvironment=@{};foreach($property in $environment.environment.PSObject.Properties){$cacheEnvironment[$property.Name]=$changes[$property.Name]};$cacheEnvironment.HIP_VISIBLE_DEVICES=[string]$Settings.GpuIndex;$cacheEnvironment.HSA_OVERRIDE_GFX_VERSION=''
 $cache=New-Rdna2CachePolicy -Root $Root -Preset $Preset -Paths $Paths -Settings $Settings -Environment $cacheEnvironment -DataDirectory $data
 if(!$cache.Enabled){$freeCounter.Dispose();$commitCounter.Dispose();$commitLimitCounter.Dispose();throw ('Automatic SSD policy setup failed: '+$cache.Reason)}
 $public|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $webRoot 'launcher-config.json') -Encoding UTF8
 $changes.MSTY_AUTO_SSD_CACHE_POLICY=$cache.PolicyPath;$changes.MSTY_AUTO_SSD_CACHE_DISABLED=$null
 $publicEnvironment=@{};foreach($property in $environment.environment.PSObject.Properties){$publicEnvironment[$property.Name]=$changes[$property.Name]};$publicEnvironment.HIP_VISIBLE_DEVICES=[string]$Settings.GpuIndex;$publicEnvironment.LLAMA_MEMORY_ARCHIVE_DIR=$memoryArchive;$publicEnvironment.MSTY_AUTO_SSD_CACHE_POLICY=$cache.PolicyPath;$publicEnvironment.MSTY_AUTO_SSD_CACHE_DISABLED='UNSET';$publicEnvironment.HSA_OVERRIDE_GFX_VERSION='UNSET';$publicEnvironment|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $data 'last-launch-environment.json') -Encoding UTF8
 $job=$null;$process=$null
 try{
  foreach($key in $changes.Keys){$saved[$key]=[Environment]::GetEnvironmentVariable($key,'Process');[Environment]::SetEnvironmentVariable($key,$changes[$key],'Process')}
  $job=New-Object RDNA2Portable.OwnedJob([uint64]255)
  try{$process=Start-Process -FilePath $exe -ArgumentList (($argumentsList|ForEach-Object{ConvertTo-Rdna2Argument $_}) -join ' ') -WorkingDirectory (Join-Path $Root 'bin') -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $logs "$stamp-server.stdout.log") -RedirectStandardError (Join-Path $logs "$stamp-server.stderr.log");$null=$process.Handle;$process.ProcessorAffinity=[IntPtr]255;$process.PriorityClass='BelowNormal';$job.Assign($process.Handle)}catch{if($process -and !$process.HasExited){$process.Kill()};throw}
  foreach($key in $saved.Keys){[Environment]::SetEnvironmentVariable($key,$saved[$key],'Process')};$saved.Clear()
  Write-Host "Loading $(Get-Rdna2DisplayName $Preset.model_id)...";Write-Host 'Automatic SSD cache is ENABLED for eligible prefixes. Models remain local.';Write-Host "SSD cache directory: $($cache.CacheDirectory)";Write-Host ('Limits: 8 logical CPUs; system RAM cap {0:N2} GB; free minimum {1:N2} GB.' -f ([double]$Settings.limits.MaxSystemRamBytes/1e9),([double]$Settings.limits.MinFreeRamMiB*1MB/1e9));Write-Host 'Press S to stop the model and return to the preset menu.'
  $watch=[Diagnostics.Stopwatch]::StartNew();$lastSample=0L;$previousCpu=0.0;$previousTime=0.0;$ready=$false;$gpu=0.0
  while(!$process.HasExited){
   $free=[double]$freeCounter.NextValue();$commitHeadroom=([double]$commitLimitCounter.NextValue()-[double]$commitCounter.NextValue())/1MB;$ids=@($job.ProcessIds());$resident=0.0;$cpu=0.0
   foreach($processId in $ids){$owned=$null;try{$owned=[Diagnostics.Process]::GetProcessById($processId);$owned.Refresh();$resident+=$owned.WorkingSet64/1MB;$cpu+=$owned.TotalProcessorTime.TotalSeconds}catch{}finally{if($owned){$owned.Dispose()}}}
   $launcher=[Diagnostics.Process]::GetCurrentProcess();$resident+=$launcher.WorkingSet64/1MB;$launcher.Dispose()
   if($watch.ElapsedMilliseconds-$lastSample -ge 1000){$gpu=Get-Rdna2GpuSystemMiB $ids $gpuCategory;$now=$watch.Elapsed.TotalSeconds;$cpuPercent=if($now-$previousTime -gt 0){[math]::Max(0,100*($cpu-$previousCpu)/($now-$previousTime)/[Environment]::ProcessorCount)}else{0};$previousCpu=$cpu;$previousTime=$now;$lastSample=$watch.ElapsedMilliseconds
    "$([DateTime]::UtcNow.ToString('o')),$cpuPercent,$resident,$gpu,$($resident+$gpu),$free,$commitHeadroom,"|Add-Content -LiteralPath $resourceFile
    if(!$ready){try{$health=Invoke-WebRequest -Uri ($uri+'health') -UseBasicParsing -TimeoutSec 1;if($health.StatusCode -eq 200){$ready=$true;Write-Host "Ready: $uri";Write-Host "API base URL: $($uri)v1";Write-Host "Model alias: $($Preset.model_id)";if(!$NoBrowser){Start-Process $uri}}}catch{}}
   }
   $reason=Test-Rdna2Budget $free $resident $Settings.limits $commitHeadroom
   if($reason){"$([DateTime]::UtcNow.ToString('o')),0,$resident,$gpu,$($resident+$gpu),$free,$commitHeadroom,$reason"|Add-Content -LiteralPath $resourceFile;Write-Host "$reason. Stopping only this launcher's native job.";break}
   if(!$ready -and $watch.Elapsed.TotalSeconds -gt 180){throw 'Model startup timed out. See the server stderr log; no settings were lowered.'}
   try{if([Console]::KeyAvailable -and [Console]::ReadKey($true).Key -eq 'S'){break}}catch{}
   Start-Sleep -Milliseconds 250;$process.Refresh()
  }
  if($process.HasExited -and $process.ExitCode -ne 0){Write-Host 'The native server exited. Check its stderr log for missing VC++ runtime, model/template mismatch or GPU allocation errors.'}
 }finally{foreach($key in $saved.Keys){[Environment]::SetEnvironmentVariable($key,$saved[$key],'Process')};if($job){$job.Dispose()};if($process){try{$null=$process.WaitForExit(5000)}catch{};$process.Dispose()};$freeCounter.Dispose();$commitCounter.Dispose();$commitLimitCounter.Dispose()}
}
