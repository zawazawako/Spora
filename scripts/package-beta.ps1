# Stages the Release binaries and documents into release/v<version>/ and zips one
# archive per format. Mirrors VoxChord/scripts/package-beta.ps1 so the two
# products in the series are packaged the same way.
#
#   .\scripts\package-beta.ps1                      # test hand-off, version 0.1.0
#   .\scripts\package-beta.ps1 -Stage beta -Force   # restage as a beta
#
# -Stage names the archives. It defaults to 'test' because 0.1.0 has not passed
# its performance gate; pass -Stage beta only once that is signed off.

param(
    [string]$Version = '0.1.0',
    [string]$Stage = 'test',
    [switch]$Force
)

$ErrorActionPreference = 'Stop'

$root = Split-Path $PSScriptRoot -Parent
$artifacts = Join-Path $root 'build/Spora_artefacts/Release'
$exe = Join-Path $artifacts 'Standalone/Spora.exe'
$bundle = Join-Path $artifacts 'VST3/Spora.vst3'
$dll = Join-Path $bundle 'Contents/x86_64-win/Spora.vst3'

# Refuse to package anything that is not the Release build of this version: a
# stale or Debug binary is indistinguishable by name alone. The developer name
# is shared with Stolon, whose script checks it the same way.
foreach ($binary in @($exe, $dll)) {
    if (-not (Test-Path -LiteralPath $binary)) {
        throw "Missing Release binary: $binary. Build the Release configuration first."
    }

    $info = (Get-Item -LiteralPath $binary).VersionInfo

    if ($info.FileVersion -ne $Version -or $info.ProductName -ne 'Spora' -or $info.CompanyName -ne 'Halican DSP') {
        throw "Unexpected binary metadata: $binary ($($info.FileVersion), $($info.ProductName), $($info.CompanyName))"
    }
}

# README ships with every archive. The legal documents are an obligation of the
# licences Spora links against, so their absence is reported loudly; the script
# still stages without them so in-house test builds are not blocked. Anything
# else is merely nice to have and is reported as information.
$requiredDocs = @('README.md')
$legalDocs = @('LICENSE', 'THIRD_PARTY_NOTICES.md')
$optionalDocs = @('RELEASE_NOTES.md')

foreach ($doc in $requiredDocs) {
    if (-not (Test-Path -LiteralPath (Join-Path $root $doc))) {
        throw "Missing required document: $doc"
    }
}

$present = { param($list) @($list | Where-Object { Test-Path -LiteralPath (Join-Path $root $_) }) }
$absent = { param($list) @($list | Where-Object { -not (Test-Path -LiteralPath (Join-Path $root $_)) }) }

$missingLegal = & $absent $legalDocs
$missingOptional = & $absent $optionalDocs
$docs = @($requiredDocs + (& $present $legalDocs) + (& $present $optionalDocs))

$destination = Join-Path $root "release/v$Version"

if (Test-Path -LiteralPath $destination) {
    if (-not $Force) { throw "Staging directory already exists: $destination (pass -Force to replace it)" }
    Remove-Item -LiteralPath $destination -Recurse -Force
}

New-Item -ItemType Directory -Path "$destination/standalone", "$destination/vst3" | Out-Null
Copy-Item -LiteralPath $exe -Destination "$destination/standalone/Spora.exe"

# The VST3 bundle is a directory; hosts will not load a bare DLL.
Copy-Item -LiteralPath $bundle -Destination "$destination/vst3/Spora.vst3" -Recurse

foreach ($format in @('standalone', 'vst3')) {
    foreach ($doc in $docs) {
        Copy-Item -LiteralPath (Join-Path $root $doc) -Destination "$destination/$format/$doc"
    }

    if ($format -eq 'standalone') { $label = 'Standalone' } else { $label = 'VST3' }

    Compress-Archive -Path "$destination/$format/*" `
        -DestinationPath "$destination/Spora-v$Version-$Stage-Windows-$label.zip"
}

Get-ChildItem -LiteralPath $destination -Filter '*.zip' | Get-FileHash -Algorithm SHA256 |
    ForEach-Object { "$($_.Hash.ToLower())  $([IO.Path]::GetFileName($_.Path))" } |
    Set-Content -LiteralPath "$destination/SHA256SUMS.txt" -Encoding ASCII

Get-ChildItem -LiteralPath $destination -File | Select-Object Name, Length

if ($missingLegal.Count -gt 0) {
    Write-Warning ("Not ready to distribute outside the project. Missing: " +
        ($missingLegal -join ', ') + ". Spora links JUCE and the VST3 SDK, whose " +
        "licences require their notices to ship with the binaries.")
}

if ($missingOptional.Count -gt 0) {
    Write-Host ("Not packaged (optional): " + ($missingOptional -join ', '))
}
