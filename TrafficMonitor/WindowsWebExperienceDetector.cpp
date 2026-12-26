#include "stdafx.h"
#include "WindowsWebExperienceDetector.h"
#ifndef DISABLE_WINDOWS_WEB_EXPERIENCE_DETECTOR
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Management.Deployment.h>
#include <winrt/Windows.Storage.h>
#pragma comment(lib, "RuntimeObject.lib")
#endif
#include "TrafficMonitor.h"

bool WindowsWebExperienceDetector::IsDetected() noexcept
{
#ifndef DISABLE_WINDOWS_WEB_EXPERIENCE_DETECTOR
    if (!theApp.m_win_version.IsWindows11OrLater()) return false;
    // Widget detection is optional. A desktop can lack a WinRT apartment or package catalog.
    const HRESULT hr = ::RoInitialize(RO_INIT_SINGLETHREADED);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) return false;
    bool detected = false;
    try
    {
        auto manager = winrt::Windows::Management::Deployment::PackageManager{};
        auto packages = manager.FindPackagesForUser(
            {},
            winrt::hstring{ L"MicrosoftWindows.Client.WebExperience" },
            winrt::hstring{
                L"CN=Microsoft Windows, O=Microsoft Corporation, L=Redmond, S=Washington, C=US" });
        detected = packages.First().HasCurrent();
    }
    catch (const winrt::hresult_error&)
    {
        // Without a package catalog, keep monitoring and use the normal taskbar spacing.
    }
    if (SUCCEEDED(hr)) ::RoUninitialize();
    return detected;
#else
    return false;
#endif
}
