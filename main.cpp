#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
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
#include <iomanip>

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

static Clock::time_point gShowStart;
static HWND gDialogHwnd = nullptr;
static Clock::time_point gFirstWindowPos;
static Clock::time_point gFirstShow;
static Clock::time_point gFirstPaint;
static bool gHasWindowPos = false;
static bool gHasShow = false;
static bool gHasPaint = false;
static bool gSubclassAttached = false;

static void LogShellEvent(const char* name) {
    std::ostringstream line;
    line << "[Shell事件] " << name << " elapsed_ms="
         << std::fixed << std::setprecision(3) << ElapsedMs(gShowStart) << "\\n";
    LogLine(line.str());
}

class FolderDialogEvents final : public IFileDialogEvents {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (!object) return E_POINTER;
        *object = nullptr;
        if (riid == IID_IUnknown || riid == IID_IFileDialogEvents) {
            *object = static_cast<IFileDialogEvents*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG value = --references_;
        if (value == 0) delete this;
        return value;
    }
    HRESULT STDMETHODCALLTYPE OnFileOk(IFileDialog*) override {
        LogShellEvent("FileOk");
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnFolderChanging(IFileDialog*, IShellItem*) override {
        LogShellEvent("FolderChanging");
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnFolderChange(IFileDialog*) override {
        LogShellEvent("FolderChange");
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnSelectionChange(IFileDialog*) override {
        LogShellEvent("SelectionChange");
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnShareViolation(IFileDialog*, IShellItem*,
        FDE_SHAREVIOLATION_RESPONSE*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE OnTypeChange(IFileDialog*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnOverwrite(IFileDialog*, IShellItem*,
        FDE_OVERWRITE_RESPONSE*) override { return E_NOTIMPL; }

private:
    ULONG references_ = 1;
};

static LRESULT CALLBACK DialogPaintSubclassProc(
    HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
    UINT_PTR subclassId, DWORD_PTR referenceData) {
    if (message == WM_PAINT && !gHasPaint) {
        gHasPaint = true;
        gFirstPaint = Clock::now();
    }
    const LRESULT result = DefSubclassProc(hwnd, message, wParam, lParam);
    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(hwnd, DialogPaintSubclassProc, subclassId);
    }
    return result;
}

static LRESULT CALLBACK DialogCbtHook(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HCBT_ACTIVATE && gDialogHwnd == nullptr) {
        gDialogHwnd = reinterpret_cast<HWND>(wParam);
        gSubclassAttached = SetWindowSubclass(
            gDialogHwnd, DialogPaintSubclassProc, 0x46504B52, 0) != FALSE;
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

static LRESULT CALLBACK DialogCallWndProcHook(int code, WPARAM wParam, LPARAM lParam) {
    if (code >= 0) {
        const auto* message = reinterpret_cast<const CWPSTRUCT*>(lParam);
        if (message != nullptr && message->hwnd == gDialogHwnd) {
            const auto now = Clock::now();
            if (message->message == WM_WINDOWPOSCHANGED && !gHasWindowPos) {
                gHasWindowPos = true;
                gFirstWindowPos = now;
            } else if (message->message == WM_SHOWWINDOW && !gHasShow) {
                gHasShow = true;
                gFirstShow = now;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}


static void ResetDialogWindowTrace() {
    gDialogHwnd = nullptr;
    gHasWindowPos = false;
    gHasShow = false;
    gHasPaint = false;
    gSubclassAttached = false;
    gFirstWindowPos = Clock::time_point{};
    gFirstShow = Clock::time_point{};
    gFirstPaint = Clock::time_point{};
}

static void LogDialogWindowTrace() {
    std::ostringstream line;
    line << "[窗口计时] HWND=0x" << std::hex
         << reinterpret_cast<ULONG_PTR>(gDialogHwnd) << std::dec << "\n";
    LogLine(line.str());
    LogLine(gSubclassAttached
        ? "[窗口计时] 对话框 WM_PAINT 子类钩子安装成功。\\n"
        : "[窗口计时] 对话框 WM_PAINT 子类钩子安装失败。\\n");
    auto logMilestone = [](const char* name, bool found, Clock::time_point when) {
        std::ostringstream entry;
        entry << "[窗口计时] " << name << ": ";
        if (found) {
            entry << std::fixed << std::setprecision(3)
                  << std::chrono::duration<double, std::milli>(when - gShowStart).count()
                  << " ms (相对 Show 前)";
        } else {
            entry << "未捕获";
        }
        entry << "\n";
        LogLine(entry.str());
    };
    logMilestone("FIRST_WINDOWPOS", gHasWindowPos, gFirstWindowPos);
    logMilestone("FIRST_SHOW", gHasShow, gFirstShow);
    logMilestone("FIRST_PAINT", gHasPaint, gFirstPaint);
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
    ResetDialogWindowTrace();
    gShowStart = Clock::now();
    ComPtr<IFileDialogEvents> eventSink;
    eventSink.Attach(new FolderDialogEvents());
    DWORD eventCookie = 0;
    const HRESULT adviseHr = dialog->Advise(eventSink.Get(), &eventCookie);
    {
        std::ostringstream line;
        line << "[Shell事件] Advise hr=" << WideToUtf8(HResultText(adviseHr).c_str()) << "\\n";
        LogLine(line.str());
    }
    HHOOK cbtHook = SetWindowsHookExW(WH_CBT, DialogCbtHook, nullptr, GetCurrentThreadId());
    HHOOK callWndProcHook = SetWindowsHookExW(
        WH_CALLWNDPROC, DialogCallWndProcHook, nullptr, GetCurrentThreadId());
    LogLine("[窗口计时] 已安装当前线程窗口消息钩子（CBT/CALLWNDPROC），准备调用 Show()。\n");
    t = Clock::now();
    hr = dialog->Show(owner);
    const double showMs = ElapsedMs(t);
    if (SUCCEEDED(adviseHr) && eventCookie != 0) {
        const HRESULT unadviseHr = dialog->Unadvise(eventCookie);
        std::ostringstream line;
        line << "[Shell事件] Unadvise hr=" << WideToUtf8(HResultText(unadviseHr).c_str()) << "\\n";
        LogLine(line.str());
    }
    if (callWndProcHook) UnhookWindowsHookEx(callWndProcHook);
    if (cbtHook) UnhookWindowsHookEx(cbtHook);
    LogDialogWindowTrace();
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
