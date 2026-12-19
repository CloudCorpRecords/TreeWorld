[CmdletBinding()]
param(
    [switch] $CheckOnly,
    [ValidateSet('Development','Shipping')] [string] $Configuration = 'Development',
    [string] $EngineRoot = $(if ($env:UE_ROOT) { $env:UE_ROOT } else { 'C:\UE\UE_5.9' })
)
$ErrorActionPreference = 'Stop'
$uat = Join-Path $EngineRoot 'Engine\Build\BatchFiles\RunUAT.bat'
$project = Join-Path $PSScriptRoot 'TreeWorld.uproject'
$ini = Join-Path $PSScriptRoot 'Config\DefaultGame.ini'
foreach ($file in $uat,$project,$ini) {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing file: $file" }
}
$levels = @(Select-String -LiteralPath $ini -Pattern '^\+MapsToCook=\(FilePath="/Game/([^"]+)"\)' |
    ForEach-Object { $_.Matches[0].Groups[1].Value })
if ($levels -notcontains 'Map/Small_City_LVL') { throw 'Small City missing from cook list.' }
foreach ($level in $levels) {
    $map = Join-Path $PSScriptRoot "Content/$level.umap"
    if (!(Test-Path -LiteralPath $map -PathType Leaf)) { throw "Missing map: $map" }
}
# The editor and cook share the project's disk for DDC, staging, and temporary files.
# This is a conservative local guard, not an estimate of the final install size.
$drive = [System.IO.DriveInfo]::new([System.IO.Path]::GetPathRoot($project))
$free = [math]::Round($drive.AvailableFreeSpace / 1GB,1)
Write-Host "UE tools and $($levels.Count) maps found. $free GiB free on $($drive.Name)"
if ($drive.AvailableFreeSpace -lt 60GB) {
    Write-Warning 'Windows cook skipped. Free at least 60 GiB on the project drive first; a full cook may need more.'
    exit 2
}
if ($CheckOnly) { exit 0 }
if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) {
    throw 'Save and close Unreal Editor before building to avoid competing for memory.'
}
$archive = Join-Path $PSScriptRoot "Saved\Builds\$Configuration"
& $uat BuildCookRun "-project=$project" -noP4 -platform=Win64 "-clientconfig=$Configuration" `
    -build -cook -stage -pak -iostore -compressed -archive "-archivedirectory=$archive" -unattended -utf8output
if ($LASTEXITCODE -ne 0) { throw "Windows build failed (UAT exit $LASTEXITCODE)." }
if (!(Test-Path -LiteralPath "$archive\Windows\TreeWorld.exe")) { throw "Check packaged output in $archive." }
Write-Host "Windows executable: $archive\Windows\TreeWorld.exe"
