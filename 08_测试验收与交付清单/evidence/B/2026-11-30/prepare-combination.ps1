param(
    [Parameter(Mandatory)][string]$Repository,
    [Parameter(Mandatory)][string]$Destination,
    [string]$CRef = 'origin/feature/c-pet-reward-growth',
    [string]$DRef = 'origin/feature/D-music-settings'
)
$ErrorActionPreference = 'Stop'
if (Test-Path -LiteralPath $Destination) { throw 'Destination must be a new directory' }
$repositoryPath = (Resolve-Path -LiteralPath $Repository).Path
$mainSha = & git -C $repositoryPath rev-parse origin/main
$bSha = & git -C $repositoryPath rev-parse HEAD
& git -C $repositoryPath merge-base --is-ancestor $mainSha $bSha
if ($LASTEXITCODE) { throw 'Merge latest origin/main into B first' }
$ownership = Get-Content -Raw -LiteralPath (Join-Path $repositoryPath 'FocusGarden/Qt_UI_Implementation_Blueprint/FILE_OWNERSHIP.json') | ConvertFrom-Json
function Is-Owned([string]$Path, $Entries) {
    foreach ($entry in $Entries) {
        if ($Path -eq $entry -or ($entry.EndsWith('/') -and $Path.StartsWith($entry))) { return $true }
    }
    return $false
}
New-Item -ItemType Directory -Path $Destination | Out-Null
$archive = Join-Path $Destination 'source.zip'
& git -C $repositoryPath archive --format=zip -o $archive $bSha Qt_UI_Starter FocusGarden
if ($LASTEXITCODE) { throw 'B archive failed' }
Expand-Archive -LiteralPath $archive -DestinationPath $Destination
$manifest = @("main=$mainSha", "B_HEAD=$bSha")
foreach ($role in @('C', 'D')) {
    $memberRef = if ($role -eq 'C') { $CRef } else { $DRef }
    $sha = & git -C $repositoryPath rev-parse $memberRef
    $base = & git -C $repositoryPath merge-base $mainSha $sha
    $paths = @(& git -C $repositoryPath -c core.quotepath=false diff --name-only $base $sha -- Qt_UI_Starter)
    foreach ($path in $paths) {
        if (-not (Is-Owned $path $ownership.$role)) { throw "$role change outside ownership: $path" }
    }
    if ($paths.Count) {
        & git -C $repositoryPath archive --format=zip -o $archive $sha @paths
        if ($LASTEXITCODE) { throw "$role archive failed" }
        Expand-Archive -LiteralPath $archive -DestinationPath $Destination -Force
    }
    $manifest += @("$role=$sha merge-base=$base") + $paths
}
$working = @(& git -C $repositoryPath -c core.quotepath=false diff --name-only HEAD -- Qt_UI_Starter)
$working += @(& git -C $repositoryPath -c core.quotepath=false ls-files --others --exclude-standard -- Qt_UI_Starter/tests/b)
foreach ($path in ($working | Sort-Object -Unique)) {
    if (-not (Is-Owned $path $ownership.B)) { throw "B working change outside ownership: $path" }
    $source = Join-Path $repositoryPath $path
    $target = Join-Path $Destination $path
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $target) | Out-Null
    Copy-Item -LiteralPath $source -Destination $target -Force
    $manifest += "B_WORKING $path SHA256=$((Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash)"
}
$manifest | Set-Content -LiteralPath (Join-Path $Destination 'provenance.txt') -Encoding utf8
Remove-Item -LiteralPath $archive
