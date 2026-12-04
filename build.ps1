$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) {
    throw 'Visual Studio Installer vswhere.exe was not found.'
}

$vsPath = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) {
    throw 'Visual Studio C++ x64 build tools were not found.'
}

$msvcRoot = Join-Path $vsPath 'VC\Tools\MSVC'
$toolset = Get-ChildItem -LiteralPath $msvcRoot -Directory | Sort-Object Name -Descending | Select-Object -First 1
if (-not $toolset) {
    throw 'The MSVC toolset directory is missing.'
}
$hostTools = Join-Path $toolset.FullName 'bin\Hostx64\x64'
$ml64 = Join-Path $hostTools 'ml64.exe'
$link = Join-Path $hostTools 'link.exe'
if (-not (Test-Path -LiteralPath $ml64) -or -not (Test-Path -LiteralPath $link)) {
    throw 'The x64 MASM assembler or linker is missing.'
}

$programFilesX86 = [Environment]::GetFolderPath('ProgramFilesX86')
$sdkLibRoot = Join-Path $programFilesX86 'Windows Kits\10\Lib'
$sdk = Get-ChildItem -LiteralPath $sdkLibRoot -Directory | Sort-Object Name -Descending | Select-Object -First 1
if (-not $sdk) {
    throw 'The Windows SDK libraries were not found.'
}
$umLib = Join-Path $sdk.FullName 'um\x64'
$kernel32 = Join-Path $umLib 'kernel32.lib'
$shell32 = Join-Path $umLib 'shell32.lib'
if (-not (Test-Path -LiteralPath $kernel32) -or -not (Test-Path -LiteralPath $shell32)) {
    throw 'The x64 Windows import libraries are missing.'
}

$sdkBinRoot = Join-Path $programFilesX86 'Windows Kits\10\bin'
$mt = Get-ChildItem -LiteralPath $sdkBinRoot -Filter mt.exe -Recurse -File | Sort-Object FullName -Descending | Select-Object -First 1
if (-not $mt) {
    throw 'Windows SDK mt.exe was not found; it is required to embed the long-path manifest.'
}

$source = Join-Path $root 'edlin.asm'
$manifest = Join-Path $root 'edlin.manifest'
$exe = Join-Path $root 'edlin.exe'
$obj = Join-Path $env:TEMP ('edlin-' + [guid]::NewGuid().ToString('N') + '.obj')
$oldPath = $env:PATH
try {
    $env:PATH = (Split-Path -Parent $mt.FullName) + ';' + $oldPath
    & $ml64 /nologo /c "/Fo$obj" $source
    if ($LASTEXITCODE -ne 0) {
        throw "ml64 failed with exit code $LASTEXITCODE."
    }

    $linkArgs = @(
        '/nologo', '/SUBSYSTEM:CONSOLE', '/ENTRY:start', '/NODEFAULTLIB',
        '/INCREMENTAL:NO', '/OPT:REF', '/OPT:ICF', '/DYNAMICBASE', '/NXCOMPAT',
        '/FILEALIGN:512', '/MANIFEST:EMBED', "/MANIFESTINPUT:$manifest",
        "/OUT:$exe", $obj, $kernel32, $shell32
    )
    & $link @linkArgs
    if ($LASTEXITCODE -ne 0) {
        throw "link.exe failed with exit code $LASTEXITCODE."
    }
    Get-Item -LiteralPath $exe | Select-Object FullName, Length
}
finally {
    $env:PATH = $oldPath
    Remove-Item -LiteralPath $obj -Force -ErrorAction SilentlyContinue
}
