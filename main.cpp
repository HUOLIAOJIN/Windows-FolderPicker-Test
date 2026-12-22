#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <wrl/client.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <sstream>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")

using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;

static std::ofstream gLog;

static void LogLine(const std::string& line) {
    std::cout << line;
    if (gLog.is_open()) {
        gLog << line;
        gLog.flush();
    }
}

static std::string WideToUtf8(const wchar_t* value) {
    if (!value || !*value) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, value, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return {};
    std::string result(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value, -1, result.data(), size, nullptr, nullptr);
    result.resize(static_cast<size_t>(size - 1));
    return result;
}

static void OpenDesktopLog() {
    wchar_t profile[MAX_PATH]{};
    const DWORD length = GetEnvironmentVariableW(L"USERPROFILE", profile, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return;
    std::wstring path(profile);
    path += L"\\Desktop\\FolderPickerNativeTest.log";
    gLog.open(std::filesystem::path(path), std::ios::out | std::ios::app);
    if (gLog.is_open()) {
        gLog << "\n========== 新一轮运行 ==========\n";
        gLog.flush();
    }
}

static double ElapsedMs(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

static std::wstring HResultText(HRESULT hr) {
    wchar_t buffer[32]{};
    swprintf_s(buffer, L"0x%08X", static_cast<unsigned int>(hr));
    return buffer;
}

static BOOL CALLBACK ListExplorerWindowsProc(HWND hwnd, LPARAM) {
    if (!IsWindowVisible(hwnd)) return TRUE;

    DWORD processId = 0;
    GetWindowThreadProcessId(hwnd, &processId);

    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId);
    if (!process) return TRUE;

    wchar_t imagePath[MAX_PATH]{};
    DWORD imagePathLength = MAX_PATH;
    const BOOL gotPath = QueryFullProcessImageNameW(process, 0, imagePath, &imagePathLength);
    CloseHandle(process);
    if (!gotPath) return TRUE;

    const wchar_t* fileName = wcsrchr(imagePath, L'\\');
    fileName = fileName ? fileName + 1 : imagePath;
    if (_wcsicmp(fileName, L"explorer.exe") != 0) return TRUE;

    wchar_t className[256]{};
    wchar_t title[512]{};
    GetClassNameW(hwnd, className, 256);
    GetWindowTextW(hwnd, title, 512);

    std::ostringstream line;
    line << "  HWND=0x" << std::hex
         << reinterpret_cast<ULONG_PTR>(hwnd) << std::dec
         << "  PID=" << processId
         << "  Class=" << WideToUtf8(className)
         << "  Title=" << WideToUtf8(title) << "\n";
    LogLine(line.str());
    return TRUE;
}

static void ListExplorerWindows() {
    LogLine("[窗口枚举] Explorer 可见顶层窗口：\n");
    EnumWindows(ListExplorerWindowsProc, 0);
    LogLine("[窗口枚举] 完成。\n\n");
}

static HRESULT PickFolder(const std::wstring& initialDirectory,
                          std::wstring& selectedPath, HWND owner) {
    const auto totalStart = Clock::now();

    ComPtr<IFileOpenDialog> dialog;
    auto t = Clock::now();
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&dialog));
    std::wcout << L"[计时] CoCreateInstance: " << ElapsedMs(t) << L" ms, "
               << HResultText(hr) << L"\n";
    if (FAILED(hr)) return hr;

    FILEOPENDIALOGOPTIONS options{};
    t = Clock::now();
    hr = dialog->GetOptions(&options);
    std::wcout << L"[计时] GetOptions: " << ElapsedMs(t) << L" ms, "
               << HResultText(hr) << L"\n";
    if (FAILED(hr)) return hr;

    // 与录播姬的文件夹选择模式保持一致：单选、文件夹、文件系统路径。
    options |= FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_NOVALIDATE;

    t = Clock::now();
    hr = dialog->SetOptions(options);
    std::wcout << L"[计时] SetOptions: " << ElapsedMs(t) << L" ms, "
               << HResultText(hr) << L"\n";
    if (FAILED(hr)) return hr;

    hr = dialog->SetTitle(L"选择文件夹 - 独立测试");
    if (FAILED(hr)) {
        std::wcout << L"[错误] SetTitle: " << HResultText(hr) << L"\n";
        return hr;
    }

    ComPtr<IShellItem> folder;
    t = Clock::now();
    hr = SHCreateItemFromParsingName(initialDirectory.c_str(), nullptr,
                                     IID_PPV_ARGS(&folder));
    std::wcout << L"[计时] SHCreateItemFromParsingName: " << ElapsedMs(t)
               << L" ms, " << HResultText(hr) << L"\n";

    if (SUCCEEDED(hr)) {
        t = Clock::now();
        hr = dialog->SetFolder(folder.Get());
        std::wcout << L"[计时] SetFolder: " << ElapsedMs(t) << L" ms, "
                   << HResultText(hr) << L"\n";
        if (FAILED(hr)) return hr;
    } else {
        std::wcout << L"[提示] 初始目录无法解析，将由系统决定初始位置。\n";
    }

    const double preShowMs = ElapsedMs(totalStart);
    std::wcout << L"[计时] Show() 前准备总耗时: " << preShowMs << L" ms\n";
    std::wcout << L"[说明] Show() 的耗时包含用户停留时间，不能直接当作列表加载耗时。\n";

    std::wcout << L"[信息] Owner HWND: " << owner << L"\n";
    t = Clock::now();
    hr = dialog->Show(owner);
    const double showMs = ElapsedMs(t);
    std::wcout << L"[计时] Show() 总耗时: " << showMs << L" ms, "
               << HResultText(hr) << L"\n";

    if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
        std::wcout << L"[结果] 用户取消。\n";
        return hr;
    }
    if (FAILED(hr)) return hr;

    ComPtr<IShellItem> result;
    hr = dialog->GetResult(&result);
    if (FAILED(hr)) return hr;

    PWSTR path = nullptr;
    hr = result->GetDisplayName(SIGDN_FILESYSPATH, &path);
    if (FAILED(hr)) return hr;

    selectedPath.assign(path);
    CoTaskMemFree(path);

    return S_OK;
}

int wmain(int argc, wchar_t* argv[]) {
    HWND owner = nullptr;
    bool useSelfOwner = false;
    for (int i = 1; i < argc; ++i) {
        if (std::wstring(argv[i]) == L"--self-owner") {
            useSelfOwner = true;
        } else if (std::wstring(argv[i]) == L"--owner" && i + 1 < argc) {
            wchar_t* end = nullptr;
            const unsigned long long value = std::wcstoull(argv[++i], &end, 0);
            if (end == argv[i] || *end != L'\0' || value == 0) {
                std::wcerr << L"[错误] --owner 参数无效。示例：--owner 0x123456\n";
                return 2;
            }
            owner = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(value));
            if (!IsWindow(owner)) {
                std::wcerr << L"[错误] 指定的 HWND 不是有效窗口句柄。\n";
                return 2;
            }
        } else {
            std::wcerr << L"[用法] FolderPickerNativeTest.exe [--owner HWND] [--self-owner]\n";
            return 2;
        }
    }

    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    OpenDesktopLog();

    HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(comHr)) {
        std::wcerr << L"[错误] CoInitializeEx 失败: " << HResultText(comHr) << L"\n";
        return 1;
    }

    if (useSelfOwner) {
        owner = CreateWindowExW(0, L"STATIC", L"FolderPickerTestOwner",
                                WS_POPUP, 0, 0, 1, 1,
                                nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!owner) {
            std::wcerr << L"[错误] 创建自有测试 Owner 失败。\n";
            CoUninitialize();
            return 1;
        }
        std::wcout << L"[信息] 已创建同进程隐藏 Owner，HWND=" << owner << L"\n";
    }

    std::wstring initialDirectory;
    try {
        initialDirectory = std::filesystem::current_path().wstring();
    } catch (...) {
        initialDirectory = L"C:\\";
    }

    ListExplorerWindows();

    std::wcout << L"Windows 原生文件夹选择器独立测试\n"
               << L"初始目录: " << initialDirectory << L"\n"
               << L"按 Enter 打开文件夹选择窗口；输入 q 后回车退出。\n"
               << L"每次选择的目录会作为下一次打开的初始目录。\n\n";

    for (;;) {
        std::wcout << L"Enter=打开，q=退出 > ";
        std::string command;
        if (!std::getline(std::cin, command)) break;
        if (command == "q" || command == "Q") break;

        std::wstring selected;
        HRESULT hr = PickFolder(initialDirectory, selected, owner);
        if (SUCCEEDED(hr)) {
            initialDirectory = selected;
            std::wcout << L"[已选择] " << selected << L"\n";
        } else if (hr != HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
            std::wcout << L"[失败] " << HResultText(hr) << L"\n";
        }
        std::wcout << L"\n";
    }

    if (useSelfOwner && owner) DestroyWindow(owner);
    CoUninitialize();
    return 0;
}
