param([string]$Sdk)
$ErrorActionPreference='Stop'
$name='poe_tooltip'
$revision='2914c21cf10f17317e5b867acb28a48867c6af73'
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) {throw 'MSVC x64 is required'}
$dev=Join-Path $vs 'Common7\Tools\VsDevCmd.bat'
$dir=New-Item -ItemType Directory -Path (Join-Path $env:TEMP ("$name-"+[guid]::NewGuid()))
if (!$Sdk) {
    Invoke-WebRequest "https://codeload.github.com/POEFixer/ExamplePlugin/zip/$revision" -OutFile "$dir\sdk.zip" -UseBasicParsing
    if ((Get-FileHash "$dir\sdk.zip").Hash -ne '21486547359B369E30040C73BB5A505A6CE65CDFB0F918529A95A198916922AE') {throw 'SDK archive hash changed'}
    Expand-Archive "$dir\sdk.zip" "$dir\sdk-source"
    $Sdk="$dir\sdk-source\ExamplePlugin-$revision\POEFixer"
}
$Sdk=(Resolve-Path $Sdk).Path
Push-Location $dir
try {
    Copy-Item "$PSScriptRoot\*.cpp" .
    Copy-Item "$PSScriptRoot\src","$PSScriptRoot\third_party" . -Recurse
    $flags="/nologo /std:c++20 /W3 /bigobj /EHsc /O2 /MD /utf-8 /DNOMINMAX /DPLUGIN_EXPORTS /D_CRT_SECURE_NO_WARNINGS /DNDEBUG /I. /I""$Sdk"" /I""$Sdk\imgui"""
    $imgui=(@('imgui','imgui_widgets','imgui_draw','imgui_tables') | ForEach-Object {"""$Sdk\imgui\$_.cpp"""}) -join ' '
    & $env:ComSpec /d /c "call ""$dev"" -no_logo -arch=x64 -host_arch=x64 && cl $flags /MP /LD $name.cpp $imgui /link /Brepro && cl $flags Test.cpp imgui*.obj /link /Brepro && .\Test.exe && dumpbin /exports $name.dll"
    if ($LASTEXITCODE) {throw 'Build or tests failed'}
    # One entry with forward slashes, exactly as POEFixer expects.
    Add-Type -AssemblyName System.IO.Compression,System.IO.Compression.FileSystem
    $entry="Plugins/$name/$name.dll"
    $zip=[IO.Compression.ZipFile]::Open("$dir\$name.zip",'Create')
    try {[IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$dir\$name.dll",$entry) | Out-Null} finally {$zip.Dispose()}
    $zip=[IO.Compression.ZipFile]::OpenRead("$dir\$name.zip")
    try {
        if ($zip.Entries.Count -ne 1 -or $zip.Entries[0].FullName -cne $entry -or $zip.Entries[0].Length -ne (Get-Item "$name.dll").Length) {throw 'Invalid plugin archive'}
    } finally {$zip.Dispose()}
    New-Item -ItemType Directory -Force "$PSScriptRoot\Plugins\$name" | Out-Null
    Copy-Item "$name.dll" "$PSScriptRoot\Plugins\$name" -Force
    Copy-Item "$name.zip" "$PSScriptRoot\$name.zip" -Force
    "PASS - ZIP holds only $entry"
} finally {Pop-Location}
