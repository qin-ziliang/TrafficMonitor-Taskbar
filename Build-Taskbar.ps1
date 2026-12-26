# Build in an x64 VS 2022 Developer PowerShell with MFC and the Windows 11 SDK.
# RuntimeDir is read-only. Nothing is installed or started by this build.
param(
    [Parameter(Mandatory=$true)][string]$RuntimeDir,
    [switch]$Smoke
)
$ErrorActionPreference = 'Stop'
$base = $PSScriptRoot
$src = Join-Path $base 'TrafficMonitor'
$build = Join-Path $base 'out\x64'
$runtime = (Resolve-Path -LiteralPath $RuntimeDir).Path
$api = Join-Path $runtime 'OpenHardwareMonitorApi.dll'
if (!(Test-Path -LiteralPath $api)) { throw 'Pass the directory of TrafficMonitor 1.86 x64 with hardware monitoring.' }
$ClExe = (Get-Command cl.exe -CommandType Application).Source
$LinkExe = Join-Path (Split-Path $ClExe) 'link.exe'
$RcExe = (Get-Command rc.exe -CommandType Application).Source
$MtExe = (Get-Command mt.exe -CommandType Application).Source
New-Item -ItemType Directory -Force $build | Out-Null
Push-Location -LiteralPath $build
try {
    $headers = & $LinkExe /dump /nologo /headers $api
    if ($LASTEXITCODE -or !($headers -match '8664 machine')) { throw 'Expected an x64 hardware library.' }
    $symbols = & $LinkExe /dump /nologo /exports $api
    $exports = @(foreach ($line in $symbols) {
        if ($line -match '^\s*\d+\s+[A-F0-9]+\s+[A-F0-9]{8}\s+(\?(?:CreateInstance|GetErrorMessage)@OpenHardwareMonitorApi@@\S+)') {
            '    ' + $Matches[1]
        }
    })
    if ($exports.Count -ne 2) { throw 'Incompatible hardware library.' }
    @('LIBRARY OpenHardwareMonitorApi.dll','EXPORTS') + $exports | Set-Content -LiteralPath api.def -Encoding ascii
    & $LinkExe /lib /nologo /machine:x64 /def:api.def /out:OpenHardwareMonitorApi.lib
    if ($LASTEXITCODE) { throw 'Failed to create the hardware import library.' }
    $compile=@('/nologo','/c','/MD','/O2','/Gy','/EHsc','/std:c++20','/DUNICODE','/D_UNICODE','/D_AFXDLL','/D_WINDOWS','/DNDEBUG','/W3','/bigobj','/Zc:__cplusplus','/source-charset:.936','/I..\..\TrafficMonitor','/I..\..\include','/DWIN32')
    function Invoke-NativeBuild($exe, $argList) { & $exe @argList; if ($LASTEXITCODE -ne 0){throw "Build failed: $exe ($LASTEXITCODE)"} }
    [xml]$prj=Get-Content -LiteralPath "$src\TrafficMonitor.vcxproj" -Raw
    $names=@($prj.Project.ItemGroup.ClCompile | Where-Object {$_.Include} | ForEach-Object {$_.Include})
    Invoke-NativeBuild $ClExe ($compile+@('/Ycstdafx.h','/Fptm.pch','..\..\TrafficMonitor\stdafx.cpp'))
    $cpp=@($names | Where-Object {$_ -notin @('stdafx.cpp','tinyxml2\tinyxml2.cpp','DimmBridge.cpp')} | ForEach-Object {"..\..\TrafficMonitor\$_"})
    $cpp | ForEach-Object { '"' + $_ + '"' } | Set-Content -LiteralPath sources.rsp -Encoding unicode
    Invoke-NativeBuild $ClExe ($compile+@('/MP8','/Yustdafx.h','/Fptm.pch','@sources.rsp'))
    Invoke-NativeBuild $ClExe ($compile+@('..\..\TrafficMonitor\tinyxml2\tinyxml2.cpp'))
    # Only the DIMM reader needs C++/CLI. Link to the user's stock hardware assembly.
    @('LIBRARY mscoree.dll','EXPORTS','    _CorExeMain','    _CorDllMain') | Set-Content -LiteralPath clr.def -Encoding ascii
    Invoke-NativeBuild $LinkExe @('/lib','/nologo','/machine:x64','/def:clr.def','/out:mscoree.lib')
    $clr="$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319"
    Invoke-NativeBuild $ClExe @('/nologo','/c','/MD','/clr','/O2','/utf-8','/std:c++17',"/AI$clr","/AI$runtime",'..\..\TrafficMonitor\DimmBridge.cpp')
    $objs=@($names | ForEach-Object {[IO.Path]::GetFileNameWithoutExtension($_)+'.obj'})
    $resource="$src\TrafficMonitor.rc"
    $uac='requireAdministrator'
    $output="$build\TrafficMonitor.exe"
    if ($Smoke) {
        $uac='asInvoker'
        $output="$PSScriptRoot\tests\app\TrafficMonitor.exe"
        New-Item -ItemType Directory -Force (Split-Path $output) | Out-Null
        $resource="$build\smoke.rc"
        $smokeSource=(Get-Content -LiteralPath "$src\TrafficMonitor.cpp" -Raw -Encoding utf8).Replace('TrafficMonitor-1419J3XLKL1w8OZc','TrafficMonitor-SmokeTest').Replace('TrafficMonitor-e8Ahk24HP6JC8hDy','TrafficMonitor-SmokeTestDebug').Replace('APP_CLASS_NAME','L"TrafficMonitor_TaskbarSmoke"')
        $smokeSource=$smokeSource.Replace("    const unsigned int mask = settings.hardware_monitor_item", "    const unsigned int mask = 0u * settings.hardware_monitor_item")
        $testSource=$smokeSource.Replace('wstring(roaming) + L"\\TrafficMonitor\\"','m_module_dir + L"test_roaming\\"')
        [IO.File]::WriteAllText("$build\smoke.cpp",$testSource,[Text.UTF8Encoding]::new($true))
        (Get-Content -LiteralPath "$src\TrafficMonitor.rc" -Raw -Encoding unicode).Replace('TrafficMonitor_r7XZaS4p','TrafficMonitor_TaskbarSmoke') | Set-Content -LiteralPath $resource -Encoding unicode
        Invoke-NativeBuild $ClExe ($compile+@('/Yustdafx.h','/Fptm.pch',"$build\smoke.cpp"))
        $objs=@($objs | Where-Object {$_ -ne 'TrafficMonitor.obj'})+'smoke.obj'
    }
    Get-Date -Format "yyyy-MM-dd HH:mm:ss " | Set-Content -LiteralPath "$build\compile_time.txt" -Encoding ascii
    Push-Location $src
    try { Invoke-NativeBuild $RcExe @('/nologo','/dUNICODE','/d_UNICODE','/dNDEBUG','/l0804',"/i$build","/i$src","/fo$build\tm.res",$resource) } finally {Pop-Location}
    $flags=@('/nologo','/libpath:.','/machine:x64','/map:tm.map','/subsystem:windows','/entry:wWinMainCRTStartup','/opt:ref','/opt:icf','/incremental:no','/manifest',"/manifestfile:$build\tm.exe.manifest","/manifestuac:level='$uac' uiAccess='false'","/out:$output",'tm.res',"$build\OpenHardwareMonitorApi.lib",'pdh.lib','Powrprof.lib','Dwmapi.lib','delayimp.lib','windowsapp.lib','kernel32.lib','user32.lib','gdi32.lib','winspool.lib','comdlg32.lib','advapi32.lib','shell32.lib','ole32.lib','oleaut32.lib','uuid.lib','odbc32.lib','odbccp32.lib','/delayload:powrprof.dll','/delayload:api-ms-win-core-winrt-error-l1-1-1.dll','/delayload:api-ms-win-core-winrt-l1-1-0.dll')
    Invoke-NativeBuild $LinkExe ($flags+$objs)
    Invoke-NativeBuild $MtExe @('/nologo','-manifest',"$build\tm.exe.manifest","-outputresource:$output;#1")
    Get-Item -LiteralPath $output | Format-List FullName,Length


    if ($Smoke) {
        $app = Split-Path $output
        Copy-Item -LiteralPath "$src\language" -Destination $app -Recurse -Force
        Get-ChildItem -LiteralPath $runtime -Filter '*.dll' -File | Copy-Item -Destination $app
        New-Item -ItemType Directory -Path "$app\plugins" -Force | Out-Null
        Copy-Item -LiteralPath "$runtime\plugins\WeatherPro.dll" -Destination "$app\plugins"
        # Only the checked-in examples belong in the disposable test instance.
        foreach ($name in 'global_cfg.ini','config.ini') {
            Copy-Item -LiteralPath "$base\tests\fixtures\$name.example" -Destination "$app\$name"
        }
        Copy-Item -LiteralPath "$base\tests\fixtures\WeatherPro.ini.example" -Destination "$app\plugins\WeatherPro.ini"
    }
} finally {
    Pop-Location
}
