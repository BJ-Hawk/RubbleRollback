# SPDX-License-Identifier: GPL-3.0-only
param([Parameter(Mandatory=$true)][string]$SdkInclude)
$ErrorActionPreference = 'Stop'
$version = '0.9.4'
$baseName = "RubbleRollback-$version"
$build = Join-Path $PSScriptRoot 'build'
$releases = Join-Path $PSScriptRoot 'releases'
$staging = Join-Path $build "package-$([guid]::NewGuid().ToString('N'))"
$zip = Join-Path $staging "$baseName.zip"
$verify = Join-Path $staging 'verified'
$plugin = 'plugins/RubbleRollback.asi'

& "$PSScriptRoot\build.ps1" -SdkInclude $SdkInclude
$null = New-Item -ItemType Directory -Path $staging
$null = New-Item -ItemType Directory -Force -Path $releases

# Keep the installable folder separate from the complete plugin source.
$files = [ordered]@{}
$files[$plugin] = Join-Path $build 'RubbleRollback.asi'
foreach ($file in 'hydraulics.rc','pump.wav','valve.wav') {
    $files["src/$file"] = Join-Path $PSScriptRoot "src/$file"
}
foreach ($name in 'INSTALL.txt','LICENSE','THIRD-PARTY-NOTICES.md','build.ps1','package.ps1') {
    $files[$name] = Join-Path $PSScriptRoot $name
}
foreach ($dir in 'src','tests') {
    $items = Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot $dir) -File | Sort-Object Name
    foreach ($item in $items) {
        if ($item.Extension -in '.cpp','.hpp') { $files["$dir/$($item.Name)"] = $item.FullName }
    }
}

Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [IO.Compression.ZipFile]::Open($zip, [IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($name in $files.Keys) {
        $entry = $archive.CreateEntry($name)
        $entry.LastWriteTime = [DateTimeOffset]::new(2000,1,1,0,0,0,[TimeSpan]::Zero)
        $source = [IO.File]::OpenRead($files[$name])
        try {
            $output = $entry.Open()
            try { $source.CopyTo($output) } finally { $output.Dispose() }
        } finally { $source.Dispose() }
    }
} finally {
    $archive.Dispose()
}

[IO.Compression.ZipFile]::ExtractToDirectory($zip, $verify)
foreach ($name in $files.Keys) {
    $expected = (Get-FileHash -LiteralPath $files[$name]).Hash
    if ((Get-FileHash -LiteralPath (Join-Path $verify $name)).Hash -ne $expected) {
        throw "Archive mismatch for $name"
    }
}
& "$build\asi_host.exe" (Join-Path $verify $plugin)
if ($LASTEXITCODE -ne 0) { throw 'Packaged ASI failed its lifecycle test' }
$hash = (Get-FileHash -LiteralPath $zip).Hash.ToLowerInvariant()
$asiHash = (Get-FileHash -LiteralPath $files[$plugin]).Hash.ToLowerInvariant()
$checksums = "$hash  $baseName.zip" + [char]10 + "$asiHash  $plugin" + [char]10
[IO.File]::WriteAllText((Join-Path $staging 'SHA256SUMS.txt'), $checksums, [Text.Encoding]::ASCII)
Copy-Item -LiteralPath $zip, (Join-Path $staging 'SHA256SUMS.txt') -Destination $releases
Write-Host "Verified $($files.Count) files in $releases\$baseName.zip"
Write-Host $checksums
