// Mio輸入法 輔助程式（需管理員）：由 MioImeSetup.exe 呼叫，使用者不用自己執行
//   MioImeHelper.exe              註冊（指向本資料夾；舊資料夾的 data 自動帶過來）
//   MioImeHelper.exe /unregister  解除註冊
//   MioImeHelper.exe /update      把本資料夾的新版檔案換進已註冊的資料夾：
//                                 舊檔先改名 .old（使用中也能改名）再放新檔，
//                                 開著的程式繼續用舊版、重開自動用新版；
//                                 註冊不搬家，data\ 字根表不動，不用重新匯表。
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

// 把舊資料夾的 data 帶到新資料夾：字根表只補缺的（新資料夾剛匯入的表不覆蓋），
// config 的標誌字／位置以舊的為準（那是使用者正在用的設定；
// 新資料夾的 config 可能只是 Setup 開啟時寫入的預設值）。
// 回傳是否有帶到任何字根表。
static bool copyData(const std::wstring& fromDir, const std::wstring& toDir) {
    if (_wcsicmp(fromDir.c_str(), toDir.c_str()) == 0) return false;
    CreateDirectoryW((toDir + L"\\data").c_str(), nullptr);
    bool carried = false;
    const wchar_t* tables[] = {L"table.txt", L"table-j.txt", L"table-c.txt"};
    for (auto* f : tables) {
        std::wstring src = fromDir + L"\\data\\" + f;
        std::wstring dst = toDir + L"\\data\\" + f;
        if (GetFileAttributesW(src.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        if (GetFileAttributesW(dst.c_str()) != INVALID_FILE_ATTRIBUTES) { carried = true; continue; }
        if (CopyFileW(src.c_str(), dst.c_str(), TRUE)) carried = true;
    }
    // config 合併：舊的標誌字／位置覆蓋新的，其餘新設定保留
    std::wstring fromIni = fromDir + L"\\data\\config.ini";
    std::wstring toIni = toDir + L"\\data\\config.ini";
    const wchar_t* keys[] = {L"BadgeChar", L"BadgeX", L"BadgeY"};
    for (auto* k : keys) {
        wchar_t buf[64];
        DWORD n = GetPrivateProfileStringW(L"Settings", k, L"", buf, 64, fromIni.c_str());
        if (n > 0) WritePrivateProfileStringW(L"Settings", k, buf, toIni.c_str());
    }
    // 語言設定（資料夾根目錄 config.ini）同樣以舊的為準
    wchar_t lang[16];
    if (GetPrivateProfileStringW(L"Settings", L"Language", L"", lang, 16,
                                 (fromDir + L"\\config.ini").c_str()) > 0)
        WritePrivateProfileStringW(L"Settings", L"Language", lang,
                                   (toDir + L"\\config.ini").c_str());
    return carried;
}
// 清舊版殘留 exe（改名前的設定／註冊程式；使用中刪不掉就算了）
static void cleanLegacyExes(const std::wstring& dir) {
    DeleteFileW((dir + L"\\MioImeRegister.exe").c_str());
    DeleteFileW((dir + L"\\MioImeSettings.exe").c_str());
}
static int doUpdate(bool quiet = false) {
    std::wstring reg = registeredDllPath();
    if (reg.empty()) {
        MessageBoxW(nullptr, L"尚未註冊，沒有可更新的資料夾。\n"
                             L"第一次使用請開 MioImeSetup.exe 按「註冊輸入法」。",
                    L"Mio輸入法", MB_ICONERROR);
        return 1;
    }
    std::wstring targetDir = reg.substr(0, reg.find_last_of(L'\\'));
    std::wstring srcDir = exeDir();
    if (_wcsicmp(targetDir.c_str(), srcDir.c_str()) == 0) {
        // 已在註冊資料夾裡：清掉舊 .old 即可（檔案覆蓋在解壓時已完成）
        DeleteFileW((targetDir + L"\\MioIme.dll.old").c_str());
        cleanLegacyExes(targetDir);
        if (!quiet) MessageBoxW(nullptr, L"這就是已註冊的資料夾，檔案已在原地。\n"
                             L"若解壓覆蓋時 MioIme.dll 因使用中沒蓋過去，"
                             L"請把新版解壓到暫存資料夾，再開裡面的 MioImeSetup.exe 按「更新到此版本」。",
                    L"Mio輸入法", MB_ICONINFORMATION);
        return 0;
    }
    const wchar_t* files[] = {L"MioIme.dll", L"MioImeSetup.exe",
                              L"MioImeHelper.exe", L"README.txt", L"SHA256SUMS.txt"};
    for (auto* f : files) {
        std::wstring src = srcDir + L"\\" + f;
        if (GetFileAttributesW(src.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        if (!replaceFile(src, targetDir + L"\\" + f)) {
            MessageBoxW(nullptr, (std::wstring(L"更新失敗，無法換入 ") + f + L"。").c_str(),
                        L"Mio輸入法", MB_ICONERROR);
            return 1;
        }
    }
    cleanLegacyExes(targetDir);
    // 把已註冊資料夾的 data 也帶一份回解壓資料夾：Setup 顯示三表已匯入，
    // 之後就算在解壓資料夾按「註冊輸入法」，字根表也在、不必重匯入。
    copyData(targetDir, srcDir);
    if (!quiet) MessageBoxW(nullptr,
        L"更新完成。新版已換進已註冊的資料夾，字根表不用重新匯入、不用重新註冊。\n"
        L"開著的程式繼續用舊版，關掉重開後自動用新版。\n"
        L"之後請開已註冊資料夾裡的 MioImeSetup.exe，這個解壓資料夾可以直接刪除。",
        L"Mio輸入法", MB_ICONINFORMATION);
    return 0;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR cmd, int) {
    if (wcsstr(cmd, L"/update") != nullptr) return doUpdate(wcsstr(cmd, L"/quiet") != nullptr);
    bool unregister = wcsstr(cmd, L"unregister") != nullptr || wcsstr(cmd, L"/u") != nullptr;
    // 註冊／解除時順手清掉更新留下的 .old（還在使用中就刪不掉，不擋流程）
    DeleteFileW((exeDir() + L"\\MioIme.dll.old").c_str());
    cleanLegacyExes(exeDir());
    // 註冊到新資料夾時，把舊已註冊資料夾的 data 整包帶過來，
    // 不會出現註冊指向新資料夾、字根表卻留在舊資料夾的狀態。
    bool carriedData = false;
    if (!unregister) {
        std::wstring reg = registeredDllPath();
        if (!reg.empty()) {
            std::wstring regDir = reg.substr(0, reg.find_last_of(L'\\'));
            carriedData = copyData(regDir, exeDir());
        }
    }
    std::wstring dll = exeDir() + L"\\MioIme.dll";
    HMODULE h = LoadLibraryW(dll.c_str());
    if (!h) {
        MessageBoxW(nullptr, L"找不到 MioIme.dll，請確認輔助程式跟 DLL 在同一個資料夾。",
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
                       : carriedData
                         ? L"註冊完成，舊資料夾的字根表與設定已自動帶過來，不用重新匯入。\n"
                           L"語言列（Win+空白鍵）可以切換到 Mio輸入法。"
                         : L"註冊完成。語言列（Win+空白鍵）可以切換到 Mio輸入法。\n"
                           L"第一次使用前，請先執行 MioImeSetup.exe 匯入字根表。",
            L"Mio輸入法", MB_ICONINFORMATION);
        return 0;
    }
    wchar_t msg[128];
    wsprintfW(msg, L"註冊失敗，錯誤碼 0x%08X。請確認以系統管理員身分執行。", (unsigned)hr);
    MessageBoxW(nullptr, msg, L"Mio輸入法", MB_ICONERROR);
    return 1;
}
