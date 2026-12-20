param(
    [Parameter(Mandatory = $true)][string]$QtDir,
    [string]$BuildType = "Release"
)
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$Build = Join-Path $Root "build-windows"
if (-not (Test-Path (Join-Path $QtDir "bin\windeployqt.exe"))) {
    throw "在 $QtDir 下找不到 bin\windeployqt.exe，请检查 Qt MSVC 64 位安装目录。"
}
cmake -S $Root -B $Build -G "Visual Studio 17 2022" -A x64 `
    -DCMAKE_PREFIX_PATH=$QtDir -DITSL3_BUILD_APP=ON -DITSL3_BUILD_TESTS=ON `
    -DCMAKE_BUILD_TYPE=$BuildType
cmake --build $Build --config $BuildType --parallel
ctest --test-dir $Build -C $BuildType --output-on-failure
$Exe = Join-Path $Build "$BuildType\itsl3.exe"
& (Join-Path $QtDir "bin\windeployqt.exe") --release --qmldir (Join-Path $Root "qml") $Exe
Copy-Item (Join-Path $Root "README.md") (Join-Path $Build "$BuildType\README.md") -Force
Copy-Item (Join-Path $Root "LICENSE") (Join-Path $Build "$BuildType\LICENSE") -Force
Write-Host "`n构建完成：$Exe" -ForegroundColor Green
Write-Host "需要便携模式时，在 exe 旁新建空文件 portable.flag。" -ForegroundColor Cyan
