param(
    [Parameter(Mandatory)][string]$DllPath,
    [Parameter(Mandatory)][string]$OutDir
)

$ErrorActionPreference = 'Stop'
$scripts = Join-Path $PSScriptRoot '..\scripts'
$package = & (Join-Path $scripts 'package-npp-ai-plugin.ps1') -DllPath $DllPath -OutDir $OutDir
$smokeScript = Join-Path $scripts 'smoke-package-install.ps1'
$verified = & $smokeScript -ZipPath $package.ZipPath -OutDir (Join-Path $OutDir 'verified')
$dllHash = (Get-FileHash -LiteralPath $DllPath -Algorithm SHA256).Hash
if ($verified.DllSha256 -ne $dllHash) {
    throw 'Smoke test did not report the source DLL hash.'
}

# A ZIP and its SHA-256 can agree while its DLL provenance does not.
$fixtureDir = New-Item -ItemType Directory -Path (Join-Path $OutDir 'dll-mismatch')
$fixtureZip = Join-Path $fixtureDir.FullName (Split-Path $package.ZipPath -Leaf)
Copy-Item -LiteralPath $package.ZipPath -Destination $fixtureZip
$manifest = Get-Content -LiteralPath $package.ManifestPath -Raw | ConvertFrom-Json
$manifest.dllSha256 = '0' * 64
$fixtureManifest = Join-Path $fixtureDir.FullName (Split-Path $package.ManifestPath -Leaf)
$manifest | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $fixtureManifest
try {
    & $smokeScript -ZipPath $fixtureZip -OutDir (Join-Path $fixtureDir.FullName 'smoke')
    throw 'Smoke unexpectedly accepted a mismatched DLL hash.'
} catch {
    if ($_.Exception.Message -notlike 'Package DLL SHA-256 mismatch.*') { throw }
}

Write-Output "PASS: package layout and DLL SHA-256 verified, mismatched DLL hash rejected."
$verified
