# Downloads the CC0 Poly Haven surfaces and props used by the Killian Court hero view.
# Files land in SourceAssets/PolyHaven/<asset id>/ ; a credits file records source, author and licence.
param([string]$Dest = (Join-Path $PSScriptRoot '..\SourceAssets\PolyHaven'))
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$textures = [ordered]@{
    sandstone_blocks_08 = '4k'   # Building 10 ashlar
    beige_wall_002      = '2k'   # dressed stone: columns, dome, mouldings
    snow_02             = '4k'   # lawn snow
    asphalt_snow        = '2k'   # plowed paths
    bark_platanus       = '2k'   # tree bark
    granite_tile        = '2k'   # steps and plinths
    red_brick_03        = '2k'   # Cambridge brick: dorms, row houses
    concrete_wall_008   = '2k'   # modern labs and garages
}
$maps = 'Diffuse', 'nor_dx', 'Rough', 'AO', 'Displacement'
$models = 'street_lamp_01', 'modular_street_seating', 'vintage_suitcase', 'crowbar_01', 'baseball_bat', 'machete', 'wooden_axe', 'service_pistol', 'ammo_box', 'medical_box'
New-Item -ItemType Directory -Force $Dest | Out-Null
$credits = @()
function Get-Json($url) { (Invoke-WebRequest -UseBasicParsing $url -TimeoutSec 60).Content | ConvertFrom-Json }
function Save-File($url, $path) {
    if (Test-Path $path) { return }
    New-Item -ItemType Directory -Force (Split-Path $path) | Out-Null
    Invoke-WebRequest -UseBasicParsing $url -OutFile $path -TimeoutSec 300
}
foreach ($id in $textures.Keys) {
    $res = $textures[$id]
    $files = Get-Json "https://api.polyhaven.com/files/$id"
    foreach ($map in $maps) {
        $entry = $files.$map.$res
        if (!$entry) { continue }
        $fmt = if ($entry.jpg) { 'jpg' } else { 'png' }
        Save-File $entry.$fmt.url (Join-Path $Dest "$id\$($id)_$($map)_$res.$fmt")
    }
    $info = Get-Json "https://api.polyhaven.com/info/$id"
    $credits += "$id | texture $res | authors: $(($info.authors.PSObject.Properties.Name) -join ', ') | https://polyhaven.com/a/$id | CC0"
}
foreach ($id in $models) {
    $files = Get-Json "https://api.polyhaven.com/files/$id"
    $g = $files.gltf.'2k'.gltf
    Save-File $g.url (Join-Path $Dest "$id\$id.gltf")
    foreach ($p in $g.include.PSObject.Properties) { Save-File $p.Value.url (Join-Path $Dest "$id\$($p.Name)") }
    $info = Get-Json "https://api.polyhaven.com/info/$id"
    $credits += "$id | model 2k glTF | authors: $(($info.authors.PSObject.Properties.Name) -join ', ') | https://polyhaven.com/a/$id | CC0"
}
$header = "Poly Haven assets (CC0 1.0, no attribution required; credited anyway). Downloaded $(Get-Date -Format yyyy-MM-dd)."
Set-Content -Encoding utf8 (Join-Path $Dest 'CREDITS.txt') (@($header, '') + $credits)
Get-ChildItem $Dest -Recurse -File | Measure-Object Length -Sum | ForEach-Object { "files=$($_.Count) MB=$([Math]::Round($_.Sum/1MB,1))" }
