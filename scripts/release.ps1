# itsl3 一键发布入口（Windows PowerShell 薄封装，核心逻辑在 release.py，纯 Python 标准库零依赖）
# 示例：
#   powershell -ExecutionPolicy Bypass -File scripts/release.ps1 -Version 1.2.2 -Dist dist -KeyFile C:\keys\itsl3.txt -NotesFile notes.md
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Version,
    [string]$Dist = "dist",
    [string]$KeyFile = $env:ITSL3_SIGNING_KEY_FILE,
    [string]$NotesFile = "",
    [string]$ShortNotes = "",
    [string]$Announce = "",
    [switch]$PrepareOnly,
    [switch]$SelfTest
)

$ErrorActionPreference = "Stop"
$scriptPath = Join-Path $PSScriptRoot "release.py"

if ($SelfTest) {
    python $scriptPath --self-test
    exit $LASTEXITCODE
}

$argList = @($scriptPath, "--version", $Version, "--dist", $Dist)
if ($KeyFile)     { $argList += @("--key-file", $KeyFile) }
if ($NotesFile)   { $argList += @("--notes-file", $NotesFile) }
if ($ShortNotes)  { $argList += @("--short-notes", $ShortNotes) }
if ($Announce)    { $argList += @("--announce", $Announce) }
if ($PrepareOnly) { $argList += "--prepare-only" }

python $argList
exit $LASTEXITCODE
