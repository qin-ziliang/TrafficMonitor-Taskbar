#pragma once

#include <Windows.h>
#include <string>

namespace AtomicFile
{
    // 与原文件同目录，避免跨卷移动。写入时还必须用 CREATE_NEW 防止覆盖已有文件。
    inline std::wstring TempPath(const std::wstring& target)
    {
        static volatile LONG sequence{};
        const auto dir = target.substr(0, target.find_last_of(L"\\/") + 1);
        return dir + L"tm" + std::to_wstring(::GetCurrentProcessId()) + L"-"
            + std::to_wstring(::GetTickCount()) + L"-" + std::to_wstring(::InterlockedIncrement(&sequence)) + L".tmp";
    }

    inline bool Commit(const std::wstring& temp, const std::wstring& target, bool createOnly = false)
    {
        // 更新用 ReplaceFile 保留访问控制列表。新建时不允许覆盖其他进程刚创建的文件。
        if (!createOnly && ::GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES)
            return ::ReplaceFileW(target.c_str(), temp.c_str(), nullptr, 0, nullptr, nullptr) != FALSE;
        return ::MoveFileExW(temp.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH) != FALSE;
    }

    inline bool Write(const std::wstring& path, const void* data, size_t size, bool createOnly = false)
    {
        if (path.empty() || !data || size == 0 || size > MAXDWORD)
            return false;
        const auto temp = TempPath(path);
        HANDLE file = ::CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return false;

        DWORD written{};
        bool ok = ::WriteFile(file, data, static_cast<DWORD>(size), &written, nullptr)
            && written == size && ::FlushFileBuffers(file);
        if (!::CloseHandle(file))
            ok = false;
        if (ok && Commit(temp, path, createOnly))
            return true;
        ::DeleteFileW(temp.c_str());
        return false;
    }
}
