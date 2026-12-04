param(
    [string]$ZipPath = "",
    [string]$OutDir = "",
    [switch]$RequirePluginsAdminReady
)

$ErrorActionPreference = "Stop"

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if ([string]::IsNullOrWhiteSpace($ZipPath)) {
    $manifestCandidates = Get-ChildItem -Path (Join-Path $repoRoot "dist") -Filter "*.plugin-admin.json" -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTimeUtc -Descending
    if (-not $manifestCandidates) {
        throw "No package manifest found under dist. Run scripts/package-npp-ai-plugin.ps1 first."
    }

    $manifest = Get-Content $manifestCandidates[0].FullName -Raw | ConvertFrom-Json
    $ZipPath = $manifest.zipPath
} else {
    $manifest = $null
}

$zipItem = Get-Item $ZipPath
if (-not $manifest) {
    $manifestName = "$($zipItem.BaseName).plugin-admin.json"
    $manifestFile = Join-Path $zipItem.DirectoryName $manifestName
    if (Test-Path $manifestFile) {
        $manifest = Get-Content $manifestFile -Raw | ConvertFrom-Json
    }
}

if (-not $manifest) {
    throw "Package manifest not found for $ZipPath."
}

if ($RequirePluginsAdminReady -and -not $manifest.pluginsAdminReady) {
    throw "Package is not Plugins Admin ready: $($manifest.pluginsAdminReadiness)"
}

$computedHash = (Get-FileHash $zipItem.FullName -Algorithm SHA256).Hash.ToUpperInvariant()
if ($computedHash -ne $manifest.sha256) {
    throw "Package SHA-256 mismatch. Manifest=$($manifest.sha256) Computed=$computedHash"
}

# Check the archive itself before extraction so duplicate and unexpected paths
# cannot disappear during installation on a case-insensitive filesystem.
Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [System.IO.Compression.ZipFile]::OpenRead($zipItem.FullName)
try {
    $actualFiles = @($archive.Entries | ForEach-Object { $_.FullName.Replace("\", "/") } |
        Where-Object { -not $_.EndsWith("/") })
} finally {
    $archive.Dispose()
}
$folder = $manifest.folderName
$expectedFiles = @(
    "$folder.dll",
    "doc/$folder/README.md",
    "doc/$folder/README_zh-TW.md",
    "doc/$folder/LICENSE"
)
$missingFiles = @($expectedFiles | Where-Object { $actualFiles -cnotcontains $_ })
$unexpectedFiles = @($actualFiles | Where-Object { $expectedFiles -cnotcontains $_ })
if ($actualFiles.Count -ne $expectedFiles.Count -or $missingFiles.Count -or $unexpectedFiles.Count) {
    throw "Package file allowlist mismatch. Expected=$($expectedFiles.Count) Actual=$($actualFiles.Count) Missing=[$($missingFiles -join ', ')] Unexpected=[$($unexpectedFiles -join ', ')]"
}

if ([string]::IsNullOrWhiteSpace($OutDir)) {
    $OutDir = Join-Path $repoRoot "dist\smoke-install"
}

$smokeRoot = Join-Path $OutDir "$($manifest.folderName)-$($manifest.version)-$($manifest.platform)"
$extractRoot = Join-Path $smokeRoot "zip-root"
$pluginInstallRoot = Join-Path $smokeRoot "Notepad++\plugins\$($manifest.folderName)"

if (Test-Path $smokeRoot) {
    throw "Smoke output already exists. Use a fresh OutDir to preserve previous evidence."
}

New-Item -ItemType Directory -Force -Path $extractRoot | Out-Null
Expand-Archive -Path $zipItem.FullName -DestinationPath $extractRoot -Force

$rootDllPath = Join-Path $extractRoot "$($manifest.folderName).dll"
if (-not (Test-Path $rootDllPath)) {
    throw "Package root DLL is missing: $rootDllPath"
}

$dllHash = (Get-FileHash -LiteralPath $rootDllPath -Algorithm SHA256).Hash
if ($dllHash -ne $manifest.dllSha256) {
    throw "Package DLL SHA-256 mismatch. Manifest=$($manifest.dllSha256) Computed=$dllHash"
}

$pdbFiles = Get-ChildItem -Path $extractRoot -Filter "*.pdb" -Recurse -ErrorAction SilentlyContinue
if ($pdbFiles) {
    $pdbList = ($pdbFiles | ForEach-Object { $_.FullName }) -join [Environment]::NewLine
    throw "Package contains PDB files:`n$pdbList"
}

$docRoot = Join-Path $extractRoot "doc\$($manifest.folderName)"
$requiredDocs = @("README.md", "README_zh-TW.md", "LICENSE")
foreach ($requiredDoc in $requiredDocs) {
    $docPath = Join-Path $docRoot $requiredDoc
    if (-not (Test-Path $docPath)) {
        throw "Package doc is missing: $docPath"
    }
}

New-Item -ItemType Directory -Force -Path $pluginInstallRoot | Out-Null
Copy-Item $rootDllPath (Join-Path $pluginInstallRoot "$($manifest.folderName).dll") -Force

[pscustomobject]@{
    ZipPath = $zipItem.FullName
    Sha256 = $computedHash
    DllSha256 = $dllHash
    PluginsAdminReady = [bool]$manifest.pluginsAdminReady
    PluginsAdminReadiness = $manifest.pluginsAdminReadiness
    ExtractRoot = $extractRoot
    PluginInstallRoot = $pluginInstallRoot
    RootDllPresent = $true
    PdbPresent = $false
    RequiredDocsPresent = $true
}
