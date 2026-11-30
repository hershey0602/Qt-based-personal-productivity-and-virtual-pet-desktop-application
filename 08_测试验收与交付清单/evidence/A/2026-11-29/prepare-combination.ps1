param([Parameter(Mandatory)][string]$Repository,[Parameter(Mandatory)][string]$Destination)
$ErrorActionPreference='Stop'
if(Test-Path -LiteralPath $Destination){throw 'Destination must be new'}
New-Item -ItemType Directory -Path $Destination | Out-Null
$baseline='0fd268e10db7d7748b9bfbdcf29c02fdbbc15d74'
$members=@('ce0d975bff87062b31d448896a962798d44a85e3','c626280bd18cba6e4d9c64f18a88c549a2b7fa01','86211ebc37f1b03762cbbbeca5dab61224cb8cee')
$aFiles=@('Qt_UI_Starter/CMakeLists.txt','Qt_UI_Starter/src/AppComposition.cpp','Qt_UI_Starter/src/AppComposition.h','Qt_UI_Starter/tests/test_shell.cpp')
$archive=Join-Path $Destination 'source.zip'
& git -C $Repository archive --format=zip -o $archive $baseline Qt_UI_Starter FocusGarden
if($LASTEXITCODE){throw 'baseline archive failed'}
Expand-Archive -LiteralPath $archive -DestinationPath $Destination -Force
$manifest=@("main=$baseline")
foreach($member in $members){
 $base=& git -C $Repository merge-base $baseline $member
 $paths=@(& git -C $Repository -c core.quotepath=false diff --name-only $base $member -- Qt_UI_Starter)
 if($paths | Where-Object {$_ -in $aFiles}){throw 'Member delta overlaps A files'}
 & git -C $Repository archive --format=zip -o $archive $member @paths
 if($LASTEXITCODE){throw 'member archive failed'}
 Expand-Archive -LiteralPath $archive -DestinationPath $Destination -Force
 $manifest+=@("member=$member merge-base=$base")+$paths
}
foreach($path in $aFiles){Copy-Item -LiteralPath (Join-Path $Repository $path) -Destination (Join-Path $Destination $path) -Force}
Remove-Item -LiteralPath $archive
$manifest | Set-Content -LiteralPath (Join-Path $Destination 'provenance.txt') -Encoding utf8
