// Mio輸入法 註冊／解除註冊／更新（需管理員）
//   MioImeRegister.exe              註冊（指向本資料夾）
//   MioImeRegister.exe /unregister  解除註冊
//   MioImeRegister.exe /update      把本資料夾的新版檔案換進已註冊的資料夾：
//                                   舊檔先改名 .old（使用中也能改名）再放新檔，
//                                   開著的程式繼續用舊版、重開自動用新版；
//                                   data\ 字根表不動，不用重新註冊或重新匯表。
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <string>

static std::wstring exeDir() {
    wchar_t buf[MAX_PATH]; GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring p = buf; return p.substr(0, p.find_last_of(L'\\'));
}
typedef BOOL (WINAPI *InstallTipFn)(LPCWSTR, DWORD);
static const wchar_t* TIP =
    L"0404:{0C192571-DB71-4171-B948-63E9A655101D}{C420FA4A-D4FA-4CAA-A4E9-64A3BF06B397}";

static std::wstring registeredDllPath() {
    HKEY k;
    if (RegOpenKeyExW(HKEY_CLASSES_ROOT,
            L"CLSID\\{0C192571-DB71-4171-B948-63E9A655101D}\\InprocServer32",
            0, KEY_READ, &k) != ERROR_SUCCESS)
        return L"";
    wchar_t buf[MAX_PATH]; DWORD size = sizeof(buf), type = 0;
    LONG r = RegQueryValueExW(k, nullptr, nullptr, &type, (BYTE*)buf, &size);
    RegCloseKey(k);
    return r == ERROR_SUCCESS ? std::wstring(buf) : L"";
}
// 把 src 換到 dst：dst 先改名 .old（使用中也能改名），再複製新檔；失敗把舊檔改回來
static bool replaceFile(const std::wstring& src, const std::wstring& dst) {
    std::wstring old = dst + L".old";
    DeleteFileW(old.c_str()); // 清上次留下的 .old（還在使用中就刪不掉，先放著）
    bool renamed = false;
    if (GetFileAttributesW(dst.c_str()) != INVALID_FILE_ATTRIBUTES) {
        renamed = MoveFileExW(dst.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
        if (!renamed) return false;
    }
    if (CopyFileW(src.c_str(), dst.c_str(), FALSE)) return true;
    if (renamed) MoveFileExW(old.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING);
    return false;
}
static int doUpdate() {
    std::wstring reg = registeredDllPath();
    if (reg.empty()) {
        MessageBoxW(nullptr, L"尚未註冊，沒有可更新的資料夾。\n"
                             L"第一次使用請直接執行註冊程式（不加 /update）。",
                    L"Mio輸入法", MB_ICONERROR);
        return 1;
    }
    std::wstring targetDir = reg.substr(0, reg.find_last_of(L'\\'));
    std::wstring srcDir = exeDir();
    if (_wcsicmp(targetDir.c_str(), srcDir.c_str()) == 0) {
        // 已在註冊資料夾裡：清掉舊 .old 即可（檔案覆蓋在解壓時已完成）
        DeleteFileW((targetDir + L"\\MioIme.dll.old").c_str());
        MessageBoxW(nullptr, L"這就是已註冊的資料夾，檔案已在原地。\n"
                             L"若解壓覆蓋時 MioIme.dll 因使用中沒蓋過去，"
                             L"請把新版解壓到暫存資料夾，再執行裡面的註冊程式 /update。",
                    L"Mio輸入法", MB_ICONINFORMATION);
        return 0;
    }
    const wchar_t* files[] = {L"MioIme.dll", L"MioImeSettings.exe",
                              L"MioImeRegister.exe", L"README.txt", L"SHA256SUMS.txt"};
    for (auto* f : files) {
        std::wstring src = srcDir + L"\\" + f;
        if (GetFileAttributesW(src.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        if (!replaceFile(src, targetDir + L"\\" + f)) {
            MessageBoxW(nullptr, (std::wstring(L"更新失敗，無法換入 ") + f + L"。").c_str(),
                        L"Mio輸入法", MB_ICONERROR);
            return 1;
        }
    }
    MessageBoxW(nullptr,
        L"更新完成。新版已換進已註冊的資料夾，字根表不用重新匯入、不用重新註冊。\n"
        L"開著的程式繼續用舊版，關掉重開後自動用新版。\n"
        L"這個暫存資料夾可以直接刪除。",
        L"Mio輸入法", MB_ICONINFORMATION);
    return 0;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR cmd, int) {
    if (wcsstr(cmd, L"/update") != nullptr) return doUpdate();
    bool unregister = wcsstr(cmd, L"unregister") != nullptr || wcsstr(cmd, L"/u") != nullptr;
    // 註冊／解除時順手清掉更新留下的 .old（還在使用中就刪不掉，不擋流程）
    DeleteFileW((exeDir() + L"\\MioIme.dll.old").c_str());
    std::wstring dll = exeDir() + L"\\MioIme.dll";
    HMODULE h = LoadLibraryW(dll.c_str());
    if (!h) {
        MessageBoxW(nullptr, L"找不到 MioIme.dll，請確認註冊程式跟 DLL 在同一個資料夾。",
                    L"Mio輸入法", MB_ICONERROR);
        return 1;
    }
    auto fn = (HRESULT (STDAPICALLTYPE*)())GetProcAddress(
        h, unregister ? "DllUnregisterServer" : "DllRegisterServer");
    if (!fn) { MessageBoxW(nullptr, L"DLL 缺少註冊函式。", L"Mio輸入法", MB_ICONERROR); return 1; }
    CoInitialize(nullptr);
    HRESULT hr = fn();
    // 加入／移除使用者語言清單
    HMODULE input = LoadLibraryW(L"input.dll");
    if (input) {
        auto install = (InstallTipFn)GetProcAddress(input, "InstallLayoutOrTip");
        auto uninstall = (InstallTipFn)GetProcAddress(input, "UninstallLayoutOrTip");
        if (unregister) { if (uninstall) uninstall(TIP, 0); }
        else if (install) install(TIP, 0);
        FreeLibrary(input);
    }
    CoUninitialize();
    FreeLibrary(h);
    if (SUCCEEDED(hr)) {
        MessageBoxW(nullptr,
            unregister ? L"已解除註冊，語言列不再顯示 Mio輸入法。資料夾可以直接刪除。"
                       : L"註冊完成。語言列（Win+空白鍵）可以切換到 Mio輸入法。\n"
                         L"第一次使用前，請先用設定程式匯入字根表。",
            L"Mio輸入法", MB_ICONINFORMATION);
        return 0;
    }
    wchar_t msg[128];
    wsprintfW(msg, L"註冊失敗，錯誤碼 0x%08X。請確認以系統管理員身分執行。", (unsigned)hr);
    MessageBoxW(nullptr, msg, L"Mio輸入法", MB_ICONERROR);
    return 1;
}
