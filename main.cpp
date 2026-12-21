#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <wrl/client.h>

#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")

using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;

static double ElapsedMs(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

static std::wstring HResultText(HRESULT hr) {
    wchar_t buffer[32]{};
    swprintf_s(buffer, L"0x%08X", static_cast<unsigned int>(hr));
    return buffer;
}

static HRESULT PickFolder(const std::wstring& initialDirectory,
                          std::wstring& selectedPath) {
    const auto totalStart = Clock::now();

    ComPtr<IFileOpenDialog> dialog;
    auto t = Clock::now();
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&dialog));
    std::wcout << L"[璁℃椂] CoCreateInstance: " << ElapsedMs(t) << L" ms, "
               << HResultText(hr) << L"\n";
    if (FAILED(hr)) return hr;

    FILEOPENDIALOGOPTIONS options{};
    t = Clock::now();
    hr = dialog->GetOptions(&options);
    std::wcout << L"[璁℃椂] GetOptions: " << ElapsedMs(t) << L" ms, "
               << HResultText(hr) << L"\n";
    if (FAILED(hr)) return hr;

    // 涓庡綍鎾К鐨勬枃浠跺す閫夋嫨妯″紡淇濇寔涓€鑷达細鍗曢€夈€佹枃浠跺す銆佹枃浠剁郴缁熻矾寰勩€?    options |= FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_NOVALIDATE;

    t = Clock::now();
    hr = dialog->SetOptions(options);
    std::wcout << L"[璁℃椂] SetOptions: " << ElapsedMs(t) << L" ms, "
               << HResultText(hr) << L"\n";
    if (FAILED(hr)) return hr;

    hr = dialog->SetTitle(L"閫夋嫨鏂囦欢澶?- 鐙珛娴嬭瘯");
    if (FAILED(hr)) {
        std::wcout << L"[閿欒] SetTitle: " << HResultText(hr) << L"\n";
        return hr;
    }

    ComPtr<IShellItem> folder;
    t = Clock::now();
    hr = SHCreateItemFromParsingName(initialDirectory.c_str(), nullptr,
                                     IID_PPV_ARGS(&folder));
    std::wcout << L"[璁℃椂] SHCreateItemFromParsingName: " << ElapsedMs(t)
               << L" ms, " << HResultText(hr) << L"\n";

    if (SUCCEEDED(hr)) {
        t = Clock::now();
        hr = dialog->SetFolder(folder.Get());
        std::wcout << L"[璁℃椂] SetFolder: " << ElapsedMs(t) << L" ms, "
                   << HResultText(hr) << L"\n";
        if (FAILED(hr)) return hr;
    } else {
        std::wcout << L"[鎻愮ず] 鍒濆鐩綍鏃犳硶瑙ｆ瀽锛屽皢鐢辩郴缁熷喅瀹氬垵濮嬩綅缃€俓n";
    }

    const double preShowMs = ElapsedMs(totalStart);
    std::wcout << L"[璁℃椂] Show() 鍓嶅噯澶囨€昏€楁椂: " << preShowMs << L" ms\n";
    std::wcout << L"[璇存槑] Show() 鐨勮€楁椂鍖呭惈鐢ㄦ埛鍋滅暀鏃堕棿锛屼笉鑳界洿鎺ュ綋浣滃垪琛ㄥ姞杞借€楁椂銆俓\n";

    t = Clock::now();
    hr = dialog->Show(nullptr);
    const double showMs = ElapsedMs(t);
    std::wcout << L"[璁℃椂] Show() 鎬昏€楁椂: " << showMs << L" ms, "
               << HResultText(hr) << L"\n";

    if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
        std::wcout << L"[缁撴灉] 鐢ㄦ埛鍙栨秷銆俓n";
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

int wmain() {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(comHr)) {
        std::wcerr << L"[閿欒] CoInitializeEx 澶辫触: " << HResultText(comHr) << L"\n";
        return 1;
    }

    std::wstring initialDirectory;
    try {
        initialDirectory = std::filesystem::current_path().wstring();
    } catch (...) {
        initialDirectory = L"C:\\";
    }

    std::wcout << L"Windows 鍘熺敓鏂囦欢澶归€夋嫨鍣ㄧ嫭绔嬫祴璇昞n"
               << L"鍒濆鐩綍: " << initialDirectory << L"\n"
               << L"鎸?Enter 鎵撳紑鏂囦欢澶归€夋嫨绐楀彛锛涜緭鍏?q 鍚庡洖杞﹂€€鍑恒€俓n"
               << L"姣忔閫夋嫨鐨勭洰褰曚細浣滀负涓嬩竴娆℃墦寮€鐨勫垵濮嬬洰褰曘€俓n\n";

    for (;;) {
        std::wcout << L"Enter=鎵撳紑锛宷=閫€鍑?> ";
        std::string command;
        if (!std::getline(std::cin, command)) break;
        if (command == "q" || command == "Q") break;

        std::wstring selected;
        HRESULT hr = PickFolder(initialDirectory, selected);
        if (SUCCEEDED(hr)) {
            initialDirectory = selected;
            std::wcout << L"[宸查€夋嫨] " << selected << L"\n";
        } else if (hr != HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
            std::wcout << L"[澶辫触] " << HResultText(hr) << L"\n";
        }
        std::wcout << L"\n";
    }

    CoUninitialize();
    return 0;
}
