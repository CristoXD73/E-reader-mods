<# : Windows runs this part. Everything below is PowerShell, which is part of Windows 10 and 11.
@echo off
set "KOBO_SELF=%~f0"
powershell -NoProfile -ExecutionPolicy Bypass -Command "Invoke-Expression ([IO.File]::ReadAllText($env:KOBO_SELF))"
exit /b
#>
# Installs Android with Audible on a Kobo Clara Colour. Double-click this file.
# Needs, in the same folder or in Downloads: Kobo-Android-files.zip (from the same release) and an Audible app file (.apk) you got yourself.
# Changes nothing in the Kobo's own system: it only adds the folders .adds\android9 and the menu file .adds\nm\audible.
# Android's storage (.adds\android9\data9.img: your sign-in and downloads) is kept when it is there already.
$ErrorActionPreference = 'Stop'
$Host.UI.RawUI.WindowTitle = 'Kobo Clara Colour: Android with Audible'
function Close-Window($code) { Write-Host ''; Read-Host 'Press Enter to close this window' | Out-Null; exit $code }
function Fail($msg) { Write-Host ''; Write-Host "*** $msg" -ForegroundColor Red; Close-Window 1 }
Add-Type -AssemblyName System.IO.Compression.FileSystem
Write-Host 'Android with Audible for the Kobo Clara Colour: installer for Windows'
Write-Host '====================================================================='

try {
# 1. The files from the release
$here = Split-Path -Parent $env:KOBO_SELF
$dl = try { (New-Object -ComObject Shell.Application).NameSpace('shell:Downloads').Self.Path } catch { $null }
$places = @($here, $dl, (Join-Path $env:USERPROFILE 'Downloads')) | Where-Object { $_ -and (Test-Path -LiteralPath $_) } | Select-Object -Unique
$zipFile = $places | ForEach-Object { Get-ChildItem -LiteralPath $_ -Filter 'Kobo-Android-files*.zip' -File -ErrorAction SilentlyContinue } |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $zipFile) { Fail 'Kobo-Android-files.zip was not found. Download it from the release page into Downloads (or next to this installer), then run this again.' }
try { $zip = [IO.Compression.ZipFile]::OpenRead($zipFile.FullName) } catch { Fail "$($zipFile.Name) is damaged or not finished downloading. Download it again." }
Write-Host "Files: $($zipFile.FullName)"

# 2. The Kobo
function Find-Kobo { Get-PSDrive -PSProvider FileSystem -ErrorAction SilentlyContinue | Where-Object { $_.Root -and (Test-Path -LiteralPath (Join-Path $_.Root '.kobo\version')) } | Select-Object -First 1 }
$drive = Find-Kobo
if (-not $drive) {
    Write-Host ''; Write-Host 'Connect the Kobo with its USB cable and tap "Connect" on its screen. Waiting for it...'
    while (-not $drive) { Start-Sleep -Seconds 2; $drive = Find-Kobo }
    Start-Sleep -Seconds 2
}
$K = $drive.Root
$V = ([IO.File]::ReadAllText((Join-Path $K '.kobo\version'))).Trim()
if (-not $V.EndsWith('393')) { Fail "The Kobo at $K is not a Kobo Clara Colour (its code is $($V.Substring($V.Length - 3))). This only works on the Clara Colour." }
Write-Host "Kobo: Clara Colour, firmware $(($V -split ',')[2]), at $K"
if (-not (Test-Path -LiteralPath (Join-Path $K '.adds\nm'))) {
    Fail "NickelMenu is not on this Kobo. It adds the Audible button to the Kobo's menu.`n    Install it first (https://pgaskin.net/NickelMenu/), let the Kobo restart, then run this again." }

# 3. The Audible app
$A = Join-Path $K '.adds\android9'
$keep = Test-Path -LiteralPath (Join-Path $A 'data9.img')
$apk = $places | ForEach-Object { Get-ChildItem -LiteralPath $_ -Filter '*.apk' -File -ErrorAction SilentlyContinue } |
    Where-Object { $_.Name -match 'audible' } | Sort-Object LastWriteTime -Descending | Select-Object -First 1 | ForEach-Object { $_.FullName }
if (-not $apk) {
    Add-Type -AssemblyName System.Windows.Forms
    $pick = New-Object System.Windows.Forms.OpenFileDialog
    $pick.Title = 'Choose the Audible app file (.apk)'; $pick.Filter = 'Android app (*.apk)|*.apk'; $pick.InitialDirectory = $dl
    if ($pick.ShowDialog() -eq 'OK') { $apk = $pick.FileName }
}
if (-not $apk) {
    if (-not $keep) { Fail 'The Audible app file (.apk) is needed for a new install.' }
    Write-Host 'No Audible app file: only the Android files are updated, the Audible on the Kobo stays.'
} else {
    try { $az = [IO.Compression.ZipFile]::OpenRead($apk); $names = $az.Entries | ForEach-Object { $_.FullName }; $az.Dispose() }
    catch { Fail "$(Split-Path -Leaf $apk) is not an Android app file." }
    if ($names -notcontains 'AndroidManifest.xml') { Fail "$(Split-Path -Leaf $apk) is not an Android app file." }
    if (($names -like 'lib/*') -and -not ($names -like 'lib/armeabi-v7a/*')) {
        Fail "$(Split-Path -Leaf $apk) has no version for the Kobo's processor (armeabi-v7a). Get the file that lists armeabi-v7a." }
    Write-Host "Audible app: $apk"
}

# 4. Room
$dataName = '.adds/android9/data9.img'
$files = $zip.Entries | Where-Object { $_.Name -and -not ($keep -and $_.FullName -eq $dataName) }
$need = ($files | Measure-Object -Property Length -Sum).Sum
if ($apk) { $need += (Get-Item -LiteralPath $apk).Length }
$old = Join-Path $A 'system9.img'; if (Test-Path -LiteralPath $old) { $need -= (Get-Item -LiteralPath $old).Length }
$free = (New-Object IO.DriveInfo($K)).AvailableFreeSpace
if ($free -lt $need + 50MB) { Fail "Not enough room on the Kobo: $([int]($need/1MB)) MB needed, $([int]($free/1MB)) MB free. Delete some books and try again." }

# 5. Copy
Write-Host ''
if ($keep) { Write-Host 'Android is on this Kobo already: its storage (your sign-in and downloads) is kept, the rest is updated.' }
Write-Host 'Copying to the Kobo. This takes a few minutes; do not unplug it...'
$i = 0
foreach ($e in $files) {
    $i++; Write-Progress -Activity 'Copying to the Kobo' -Status $e.Name -PercentComplete (100 * $i / $files.Count)
    $to = Join-Path $K ($e.FullName -replace '/', '\')
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $to))
    try { [IO.Compression.ZipFileExtensions]::ExtractToFile($e, $to, $true) } catch { Fail "Copying $($e.Name) failed: $($_.Exception.Message). Check the cable and the room on the Kobo, then run this again." }
}
Write-Progress -Activity 'Copying to the Kobo' -Completed
if ($apk) {
    [void][IO.Directory]::CreateDirectory((Join-Path $A 'install'))
    try { Copy-Item -LiteralPath $apk -Destination (Join-Path $A 'install\audible.apk') -Force } catch { Fail 'Copying the Audible app failed.' }
}

# 6. Check
Write-Host 'Checking the copies...'
$bad = @()
foreach ($line in [IO.File]::ReadAllLines((Join-Path $A 'files.sha256'))) {
    if ($line -notmatch '^([0-9a-f]{64}) [ *](.+)$') { continue }
    $f = Join-Path $A $matches[2]
    if (-not (Test-Path -LiteralPath $f) -or (Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash -ne $matches[1].ToUpper()) { $bad += $matches[2] }
}
if ($bad) { Fail "These files did not copy correctly: $($bad -join ', '). Run this again." }
if (-not $keep) {
    $d = $zip.Entries | Where-Object { $_.FullName -eq $dataName }
    if ((Get-Item -LiteralPath (Join-Path $A 'data9.img')).Length -ne $d.Length) { Fail 'data9.img did not copy correctly. Run this again.' }
}
if ($apk -and (Get-FileHash -LiteralPath $apk).Hash -ne (Get-FileHash -LiteralPath (Join-Path $A 'install\audible.apk')).Hash) { Fail 'The Audible app did not copy correctly. Run this again.' }
$zip.Dispose()
Write-Host 'All files are on the Kobo and correct.' -ForegroundColor Green

# 7. Done
try { (New-Object -ComObject Shell.Application).NameSpace(17).ParseName($K.TrimEnd('\')).InvokeVerb('Eject'); Start-Sleep -Seconds 3 } catch { }
if (Test-Path -LiteralPath (Join-Path $K '.kobo\version')) { Write-Host 'Eject the Kobo ("Safely Remove Hardware" in the taskbar), then unplug it.' }
else { Write-Host 'The Kobo was ejected: you can unplug it.' }
Write-Host @'

On the Kobo:
  1. Switch Wi-Fi on and connect your Bluetooth headphones (the Kobo has no speaker).
  2. Open the NickelMenu menu and tap "Audible".
  3. The first start sets Android up, installs Audible and restarts Android once: about 5 to 10 minutes.
     Then sign in to Audible. Later starts take about 20 seconds.
To remove it: delete the folder .adds\android9 and the file .adds\nm\audible on the Kobo.
'@
Close-Window 0
} catch { Fail "Something went wrong: $($_.Exception.Message)" }
