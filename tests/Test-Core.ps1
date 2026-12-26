# Run from the x64 VS Developer PowerShell. No live settings are read or changed.
$ErrorActionPreference='Stop'
$base=Split-Path $PSScriptRoot
$src=Join-Path $base 'TrafficMonitor'
$out=Join-Path $base 'out\unit'
New-Item -ItemType Directory -Force -Path $out | Out-Null
function Get-Section([string]$Source,[string]$Start,[string]$End) {
    $first=$Source.IndexOf($Start)
    $last=$Source.IndexOf($End,$first+1)
    if ($first -lt 0 -or $last -lt $first) { throw "Cannot extract $Start" }
    return $Source.Substring($first,$last-$first)
}
Push-Location $out
try {
    $flags=@('/nologo','/MD','/O2','/EHsc','/std:c++20','/source-charset:.936','/DUNICODE','/D_UNICODE','/D_AFXDLL','/DNDEBUG',"/I$src","/I$base\include")
    # Extract just the real helpers needed by the standalone tests. Avoid creating the MFC app singleton.
    $common=Get-Content -LiteralPath "$src\Common.cpp" -Raw -Encoding UTF8
    $date=Get-Content -LiteralPath "$src\CommonData.cpp" -Raw -Encoding UTF8
    $net=Get-Content -LiteralPath "$src\AdapterCommon.cpp" -Raw -Encoding UTF8
    $utf8=[Text.UTF8Encoding]::new($true)
    $units=@(
        '#include "stdafx.h"'
        '#include "Common.h"'
        (Get-Section $common 'void CCommon::LimitTooltipText' 'static bool _StringTransform') -replace 'template<class T>\s*$',''
        (Get-Section $common 'bool CCommon::StringReplace(' 'void CCommon::SetThreadLanguage')
        (Get-Section $net '#include "AdapterCommon.h"' 'void CAdapterCommon::GetAdapterInfo')
    )
    [IO.File]::WriteAllText("$out\CoreHelpers.cpp",($units -join [Environment]::NewLine),$utf8)
    [IO.File]::WriteAllText("$out\HistoryHelpers.cpp",'#include "CommonData.h"' + [Environment]::NewLine + (Get-Section $date 'bool Date::DateGreater(' 'wstring& DispStrings::Get('),$utf8)
    & cl.exe @flags "$PSScriptRoot\CoreTests.cpp" CoreHelpers.cpp "$src\IniHelper.cpp" /link /subsystem:console
    if ($LASTEXITCODE) { throw 'Core build failed' }
    & .\CoreTests.exe
    if ($LASTEXITCODE) { throw 'Core tests failed' }
    & cl.exe @flags "$PSScriptRoot\HistoryTrafficFileTests.cpp" HistoryHelpers.cpp "$src\HistoryTrafficFile.cpp" /link /subsystem:console
    if ($LASTEXITCODE) { throw 'History build failed' }
    & .\HistoryTrafficFileTests.exe
    if ($LASTEXITCODE) { throw 'History tests failed' }
} finally { Pop-Location }

