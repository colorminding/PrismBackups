$ErrorActionPreference = 'Stop'
$root = Join-Path ([IO.Path]::GetTempPath()) ("prism-test-" + [guid]::NewGuid())
$source = Join-Path $root "Test Instance"
$dest = Join-Path $root "Restore"
$zip = Join-Path $root "Backup.zip.partial"
$tar = Join-Path $env:SystemRoot "System32\tar.exe"
try {
    [IO.Directory]::CreateDirectory($source) | Out-Null
    [IO.Directory]::CreateDirectory($dest) | Out-Null
    $files = @('instance.cfg','mmc-pack.json','saves/Test World/level.dat','.minecraft/mods/example.jar','config/test.txt')
    foreach ($file in $files) {
        $path = Join-Path $source $file
        [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path)) | Out-Null
        [IO.File]::WriteAllText($path, $file)
    }
    & $tar --format=zip -cf $zip -C $source .
    if ($LASTEXITCODE) { throw 'Archive creation failed' }
    & $tar -xf $zip -C $dest
    if ($LASTEXITCODE) { throw 'Extraction failed' }
    foreach ($file in $files) {
        if ([IO.File]::ReadAllText((Join-Path $dest $file)) -cne $file) { throw "Mismatch in $file" }
    }
    Write-Output 'Archive round trip passed'
} finally {
    if ((Split-Path $root -Leaf) -match '^prism-test-[a-f0-9-]{36}$' -and (Split-Path $root -Parent) -eq [IO.Path]::GetTempPath().TrimEnd('\')) {
        Remove-Item -LiteralPath $root -Recurse -Force
    }
}
