$ErrorActionPreference = 'Stop'
$work = Join-Path $env:RUNNER_TEMP 'build2-bootstrap'
$install = Join-Path $env:RUNNER_TEMP 'build2'
New-Item -ItemType Directory -Path $work -Force | Out-Null
$files = @{
 'build2-toolchain-0.18.1.tar.xz'='a5f3eab9d4522bc22704899593dd6c7013349a1b8c37278c8b2321073e25ff16'
 'build2-baseutils-0.18.1-x86_64-windows.zip'='894603fb64c0d4c405d6d6d33be60a1f8f78e8a8446d869387b3794ee38f6631'
 'build2-install-msvc-0.18.1.bat'='0f3d5afdfbcd8f400a75ff548c82eaac58644f7f2757fb9448daf2a97510a0fe'
}
foreach($name in $files.Keys) {
 $path=Join-Path $work $name
 Invoke-WebRequest -Uri "https://download.build2.org/0.18.1/$name" -OutFile $path
 if((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $files[$name]) {throw "Toolchain checksum mismatch: $name"}
}
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(!$vs){throw 'Visual Studio build tools were not found.'}
$vcvars = Join-Path $vs 'VC/Auxiliary/Build/vcvars64.bat'
Push-Location $work
try {
 & cmd.exe /d /c "call `"$vcvars`" && call build2-install-msvc-0.18.1.bat --local --yes --no-check --jobs 2 `"$install`""
 if($LASTEXITCODE -ne 0){throw 'build2 bootstrap failed.'}
} finally {Pop-Location}
Join-Path $install 'bin' | Add-Content $env:GITHUB_PATH
