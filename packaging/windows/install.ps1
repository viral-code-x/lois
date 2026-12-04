$ErrorActionPreference = "Stop"

$sourceDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$installDir = Join-Path $env:LOCALAPPDATA "Programs\LOIS"
$extensionKey = "HKCU:\Software\Classes\.is"
$programKey = "HKCU:\Software\Classes\LOIS.SourceFile"
$previousFile = Join-Path $installDir "previous-is-association.txt"

if (-not (Test-Path (Join-Path $sourceDir "lois.exe"))) {
    throw "lois.exe is missing from the package."
}

if (-not (Test-Path (Join-Path $sourceDir "LOIS.ico"))) {
    throw "LOIS.ico is missing from the package."
}

New-Item -ItemType Directory -Force -Path $installDir | Out-Null

# Preserve the previous .is association for uninstall.
if (-not (Test-Path $previousFile)) {
    $previous = ""

    if (Test-Path $extensionKey) {
        $previous = (Get-Item $extensionKey).GetValue("")
    }

    if ($previous -eq "LOIS.SourceFile") {
        $previous = ""
    }

    Set-Content -Path $previousFile -Value $previous -Encoding UTF8
}

Copy-Item (Join-Path $sourceDir "lois.exe") $installDir -Force
Copy-Item (Join-Path $sourceDir "LOIS.ico") $installDir -Force
Copy-Item (Join-Path $sourceDir "uninstall.ps1") $installDir -Force

# Add the installation directory to the current user's PATH.
$userPath = [Environment]::GetEnvironmentVariable("Path", "User")

$pathEntries = @()
if ($userPath) {
    $pathEntries = $userPath -split ";" | Where-Object { $_ }
}

$alreadyAdded = $pathEntries | Where-Object {
    $_.TrimEnd("\") -ieq $installDir.TrimEnd("\")
}

if (-not $alreadyAdded) {
    $newPath = if ($userPath) {
        "$userPath;$installDir"
    } else {
        $installDir
    }

    [Environment]::SetEnvironmentVariable("Path", $newPath, "User")
}

# Find VS Code. If unavailable, allow a custom editor or use Notepad.
$editorPath = $null

$editorCandidates = @(
    "$env:LOCALAPPDATA\Programs\Microsoft VS Code\Code.exe",
    "$env:ProgramFiles\Microsoft VS Code\Code.exe",
    "${env:ProgramFiles(x86)}\Microsoft VS Code\Code.exe"
)

foreach ($candidate in $editorCandidates) {
    if ($candidate -and (Test-Path $candidate)) {
        $editorPath = $candidate
        break
    }
}

if (-not $editorPath) {
    $customEditor = Read-Host "Enter your editor's full executable path, or press Enter for Notepad"

    if ($customEditor -and (Test-Path $customEditor)) {
        $editorPath = $customEditor
    }
}

if ($editorPath) {
    $editorCommand = '"' + $editorPath + '" "%1"'

    if ($editorPath -like "*\Microsoft VS Code\Code.exe") {
        $editorCommand = '"' + $editorPath + '" --reuse-window "%1"'
    }
} else {
    $editorCommand = 'notepad.exe "%1"'
}

# Register the LOIS source-file type and its icon.
New-Item -Path $programKey -Force | Out-Null
Set-Item -Path $programKey -Value "LOIS Source File"

New-Item -Path "$programKey\DefaultIcon" -Force | Out-Null
Set-Item -Path "$programKey\DefaultIcon" `
    -Value "`"$installDir\LOIS.ico`",0"

New-Item -Path "$programKey\shell\open\command" -Force | Out-Null
Set-Item -Path "$programKey\shell\open\command" -Value $editorCommand

New-Item -Path $extensionKey -Force | Out-Null
Set-Item -Path $extensionKey -Value "LOIS.SourceFile"

# Refresh the current PowerShell session's PATH.
$env:Path = "$env:Path;$installDir"

Write-Host ""
Write-Host "================================"
Write-Host "       LOIS INSTALLED"
Write-Host "================================"
Write-Host "Location: $installDir"
Write-Host "Command:  lois test.is"
Write-Host "File association: .is"
Write-Host ""
Write-Host "Close and reopen your terminal before using LOIS."
Write-Host "Windows may ask you to confirm the default .is app."
