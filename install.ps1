<#
.SYNOPSIS
Installs bao, or a newer version of it, on Windows, into %USERPROFILE%\.bao. On Linux and macOS: install.sh.

.DESCRIPTION
  irm https://raw.githubusercontent.com/eider-lang/eider-bao/main/install.ps1 | iex

With options:

  & ([scriptblock]::Create((irm https://raw.githubusercontent.com/eider-lang/eider-bao/main/install.ps1))) -Version 0.0.14 -ModifyPath

It writes only to that directory, and with -ModifyPath to your PATH. To remove bao, delete the directory.

.PARAMETER Version
That version instead of the newest.
.PARAMETER Dir
There instead of %USERPROFILE%\.bao (or BAO_INSTALL).
.PARAMETER ModifyPath
Adds bao to your PATH; without it the script only says how.
#>
[CmdletBinding()]
param([string]$Version = '', [string]$Dir = '', [switch]$ModifyPath)

# It throws and never exits, which would close the window of whoever ran it with iex.
function Install-Bao {
  $ErrorActionPreference = 'Stop'
  function Fail($text) { throw "install.ps1: $text" }
  if ($env:OS -ne 'Windows_NT') { Fail 'this script is for Windows; on Linux and macOS use install.sh' }
  $arch = if ($env:PROCESSOR_ARCHITEW6432) { $env:PROCESSOR_ARCHITEW6432 } else { $env:PROCESSOR_ARCHITECTURE }
  if ($arch -ne 'AMD64') { Fail "there is no bao for Windows on $arch, only on x86-64" }
  # Windows has both since version 1803 of Windows 10.
  $curl = "$env:SystemRoot\System32\curl.exe"; $tar = "$env:SystemRoot\System32\tar.exe"
  foreach ($tool in $curl, $tar) { if (-not (Test-Path -LiteralPath $tool)) { Fail "$tool is needed, which Windows 10 version 1803 and newer ones have" } }

  $releases = if ($env:BAO_RELEASES) { $env:BAO_RELEASES } else { 'https://github.com/eider-lang/eider-bao/releases' }
  $at = if ($Dir) { $Dir } elseif ($env:BAO_INSTALL) { $env:BAO_INSTALL } else { Join-Path $env:USERPROFILE '.bao' }
  $at = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($at)
  $wanted = $Version -replace '^v', ''
  $from = if ($wanted) { "$releases/download/v$wanted" } else { "$releases/latest/download" }
  $name = 'bao-windows-x86_64'; $bin = Join-Path $at 'bin'; $bao = Join-Path $bin 'bao.exe'; $doc = Join-Path $at 'doc'
  # In the directory itself, so that the last step only renames.
  $new = Join-Path $at ('new.' + [guid]::NewGuid().ToString('n'))
  [void](New-Item -ItemType Directory -Force $bin, $new)
  try {
    Write-Host "Downloading bao$(if ($wanted) { " $wanted" }) for Windows on x86_64"
    & $curl -fsSL --retry 3 -o "$new\SHA256SUMS" "$from/SHA256SUMS"
    if ($LASTEXITCODE) { Fail "could not download $from/SHA256SUMS$(if ($wanted) { "; is there a version ${wanted}?" })" }
    & $curl -fsSL --retry 3 -o "$new\$name.tar.gz" "$from/$name.tar.gz"
    if ($LASTEXITCODE) { Fail "could not download $from/$name.tar.gz" }
    $sum = Get-Content -LiteralPath "$new\SHA256SUMS" | Where-Object { $_ -match "^([0-9a-f]{64}) [ *]$([regex]::Escape($name))\.tar\.gz$" } | ForEach-Object { $Matches[1] }
    if (-not $sum) { Fail "SHA256SUMS does not name $name.tar.gz" }
    # Not with Get-FileHash, which a PowerShell 5.1 that PowerShell 7 started may not find.
    $stream = [IO.File]::OpenRead("$new\$name.tar.gz")
    try { $got = [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash($stream)).Replace('-', '').ToLower() } finally { $stream.Dispose() }
    if ($got -ne $sum) { Fail 'the download is damaged: its checksum is not the published one' }
    & $tar -xzf "$new\$name.tar.gz" -C $new
    if ($LASTEXITCODE) { Fail "could not unpack $name.tar.gz" }

    # Before anything is replaced.
    $ErrorActionPreference = 'Continue'
    $said = (& "$new\$name\bao.exe" -v 2>&1 | Out-String).Trim(); $code = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
    if ($code) { Fail "bao does not start on this system (code $code): $said" }

    # A virus scanner can hold a file that is new or has just run for a while.
    function Move-Soon($what, $to) {
      for ($i = 0; ; $i++) {
        try { Move-Item -LiteralPath $what $to; return } catch { if ($i -eq 50 -or -not (Test-Path -LiteralPath $what)) { throw } }
        Start-Sleep -Milliseconds 200
      }
    }
    # The file of a bao that is running cannot be replaced or removed, but it can have another name until the next time.
    Get-ChildItem -LiteralPath $bin -Filter 'bao.exe.old.*' | Remove-Item -Force -ErrorAction SilentlyContinue
    $old = "$bao.old.$([guid]::NewGuid().ToString('n'))"; $had = Test-Path -LiteralPath $bao
    if ($had) { Move-Soon $bao $old }
    try { Move-Soon "$new\$name\bao.exe" $bao } catch { if ($had) { Move-Soon $old $bao }; throw }
    if ($had) { Remove-Item -LiteralPath $old -Force -ErrorAction SilentlyContinue }
    if (Test-Path -LiteralPath $doc) { Remove-Item -LiteralPath $doc -Recurse -Force }
    Move-Soon "$new\$name" $doc
    Write-Host "Installed bao $said as $bao"
  } finally {
    Remove-Item -LiteralPath $new -Recurse -Force -ErrorAction SilentlyContinue
  }

  if (($env:Path -split ';').TrimEnd('\') -contains $bin) { return }
  if ($ModifyPath) {
    # As it is written there, with its %NAMES%.
    $key = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey('Environment', $true)
    $path = [string]$key.GetValue('Path', '', 'DoNotExpandEnvironmentNames')
    if (($path -split ';') -notcontains $bin) { $key.SetValue('Path', (@($path.TrimEnd(';'), $bin) | Where-Object { $_ }) -join ';', 'ExpandString') }
    $key.Dispose()
    [Environment]::SetEnvironmentVariable('BAO_INSTALLED', $null, 'User') # tells other programs that there is something new
    $env:Path += ";$bin"
    Write-Host "Added $bin to your PATH; windows that are open already do not know it yet"
  } else {
    Write-Host "`nTo run it as ``bao``, add $bin to your PATH: run this again with -ModifyPath, or for this window only:`n"
    Write-Host "  `$env:Path += ';$bin'"
  }
}

Install-Bao
