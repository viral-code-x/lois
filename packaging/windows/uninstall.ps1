$ErrorActionPreference = "Stop"

$installDir = Join-Path $env:LOCALAPPDATA "Programs\LOIS"
$extensionKey = "HKCU:\Software\Classes\.is"
$programKey = "HKCU:\Software\Classes\LOIS.SourceFile"
$previousFile = Join-Path $installDir "previous-is-association.txt"

# Restore the previous .is association if LOIS is still the default.
if (Test-Path $extensionKey) {
    $current = (Get-Item $extensionKey).GetValue("")

    if ($current -eq "LOIS.SourceFile") {
        $previous = ""

        if (Test-Path $previousFile) {
            $previous = (Get-Content $previousFile -Raw).Trim()
        }

        Set-Item -Path $extensionKey -Value $previous
    }
}

if (Test-Path $programKey) {
    Remove-Item $programKey -Recurse -Force
}

# Remove LOIS from the user's PATH.
$userPath = [Environment]::GetEnvironmentVariable("Path", "User")

if ($userPath) {
    $newEntries = $userPath -split ";" | Where-Object {
        $_ -and $_.TrimEnd("\") -ine $installDir.TrimEnd("\")
    }

    [Environment]::SetEnvironmentVariable(
        "Path",
        ($newEntries -join ";"),
        "User"
    )
}

if (Test-Path $installDir) {
    Remove-Item $installDir -Recurse -Force
}

Write-Host "LOIS has been uninstalled."
Write-Host "Reopen your terminal to refresh PATH."
