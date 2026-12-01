# Publishes the current development history's tree as one new commit on the
# public history.
#
# The development history (local `main`) also tracks internal documents that are
# never published: the implementation instructions, the plan, the development
# inventory and agent-facing files. The public history on GitHub is separate.
# Each publication is one snapshot commit on the local branch `public`, built
# from main's tree without those paths, and pushed to origin's `main`. The
# working tree and the index are not touched.
#
#   .\scripts\publish-snapshot.ps1 -Message "Spora 0.1.0 beta"         # snapshot only
#   .\scripts\publish-snapshot.ps1 -Message "Spora 0.1.0 beta" -Push   # snapshot and push

param(
    [Parameter(Mandatory = $true)]
    [string]$Message,
    [string]$Source = 'main',
    [switch]$Push
)

$ErrorActionPreference = 'Stop'

# Paths that stay in the development history only.
$internal = @('directions', 'PLAN.md', 'docs/DEVELOPMENT_INVENTORY.md', 'AGENTS.md', 'CLAUDE.md')

function Invoke-Git {
    $output = & git @args
    if ($LASTEXITCODE -ne 0) { throw "git $($args -join ' ') failed ($LASTEXITCODE)" }
    return $output
}

$root = Invoke-Git rev-parse --show-toplevel
Set-Location $root

$sourceCommit = Invoke-Git rev-parse --verify "$Source^{commit}"

# Build the public tree in a throwaway index so the real index stays as it is.
$tempIndex = [System.IO.Path]::GetTempFileName()
$previousIndex = $env:GIT_INDEX_FILE
try {
    $env:GIT_INDEX_FILE = $tempIndex
    Invoke-Git read-tree $sourceCommit | Out-Null
    foreach ($path in $internal) {
        Invoke-Git rm -r --cached --quiet --ignore-unmatch -- $path | Out-Null
    }
    $tree = Invoke-Git write-tree
}
finally {
    $env:GIT_INDEX_FILE = $previousIndex
    Remove-Item -LiteralPath $tempIndex -ErrorAction SilentlyContinue
}

# Refuse a tree that still contains an internal path.
$leaked = Invoke-Git ls-tree -r --name-only $tree | Where-Object {
    $name = $_
    $internal | Where-Object { $name -eq $_ -or $name.StartsWith("$_/") }
}
if ($leaked) { throw "Internal paths left in the public tree: $($leaked -join ', ')" }

$parent = & git rev-parse --verify --quiet refs/heads/public
if ($LASTEXITCODE -ne 0) { $parent = $null }

if ($parent -and (Invoke-Git rev-parse "$parent^{tree}") -eq $tree) {
    Write-Host "Nothing to publish: public already matches $Source."
}
else {
    $messageFile = [System.IO.Path]::GetTempFileName()
    try {
        [System.IO.File]::WriteAllText($messageFile, $Message + "`n", (New-Object System.Text.UTF8Encoding $false))
        $commitArgs = @('commit-tree', $tree, '-F', $messageFile)
        if ($parent) { $commitArgs += @('-p', $parent) }
        $commit = Invoke-Git @commitArgs
    }
    finally {
        Remove-Item -LiteralPath $messageFile -ErrorAction SilentlyContinue
    }

    if ($parent) { Invoke-Git update-ref refs/heads/public $commit $parent | Out-Null }
    else { Invoke-Git update-ref refs/heads/public $commit | Out-Null }

    Write-Host "public -> $commit (from $Source $sourceCommit)"
}

if ($Push) {
    Invoke-Git push origin refs/heads/public:refs/heads/main | Out-Null
    Write-Host 'Pushed public to origin/main.'
}
