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
#include <aclapi.h>
#include <sddl.h>
#include <string>

static std::wstring exeDir() {
    wchar_t buf[MAX_PATH]; GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring p = buf; return p.substr(0, p.find_last_of(L'\\'));
}

// Store 程式支援：Store 程式跑在沙箱（AppContainer）裡，
// 輸入法 DLL 被載進去後讀不到一般資料夾的字根表。
// 註冊時給程式資料夾（含 data）加 ALL APPLICATION PACKAGES（S-1-15-2-1）
// 唯讀權限，沙箱程式才讀得到字根表與設定；解除註冊時把這個 ACE 移除。
// 權限設定失敗不擋註冊，結果會寫進完成訊息。
static bool setAppPackagesRead(const std::wstring& path, bool grant) {
    PSID sid = nullptr;
    if (!ConvertStringSidToSidW(L"S-1-15-2-1", &sid)) return false;
    PACL oldDacl = nullptr; PSECURITY_DESCRIPTOR sd = nullptr;
    DWORD err = GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION, nullptr, nullptr, &oldDacl, nullptr, &sd);
    bool ok = false;
    if (err == ERROR_SUCCESS) {
        EXPLICIT_ACCESSW ea = {};
        ea.grfAccessPermissions = FILE_GENERIC_READ | FILE_GENERIC_EXECUTE;
        ea.grfAccessMode = grant ? GRANT_ACCESS : REVOKE_ACCESS;
        ea.grfInheritance = OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE;
        ea.Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea.Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        ea.Trustee.ptstrName = (LPWSTR)sid;
        PACL newDacl = nullptr;
        if (SetEntriesInAclW(1, &ea, oldDacl, &newDacl) == ERROR_SUCCESS) {
            ok = SetNamedSecurityInfoW((LPWSTR)path.c_str(), SE_FILE_OBJECT,
                DACL_SECURITY_INFORMATION, nullptr, nullptr, newDacl, nullptr) == ERROR_SUCCESS;
            LocalFree(newDacl);
        }
    }
    if (sd) LocalFree(sd);
    LocalFree(sid);
    return ok;
}
// 對資料夾本身與裡面現有檔案逐一設（繼承傳播不保證涵蓋既有檔案）
static bool applyAppPackagesRead(const std::wstring& dir, bool grant) {
    bool ok = setAppPackagesRead(dir, grant);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            std::wstring child = dir + L"\\" + fd.cFileName;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                ok = applyAppPackagesRead(child, grant) && ok;
            else
                ok = setAppPackagesRead(child, grant) && ok;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return ok;
}

typedef BOOL (WINAPI *InstallTipFn)(LPCWSTR, DWORD);
static const wchar_t* TIP =
    L"0404:{0C192571-DB71-4171-B948-63E9A655101D}{C420FA4A-D4FA-4CAA-A4E9-64A3BF06B397}";

// 32 位元程式載不進 x64 DLL，語言列會把 Mio輸入法變灰。
// 另外把 MioIme32.dll 註冊進 WOW6432Node 的 CLSID，32 位元程式才找得到；
// TSF 語言設定檔（profile）64/32 共用一份，由 x64 DLL 的 DllRegisterServer 註冊。
static bool regSet32(const std::wstring& sub, const wchar_t* name, const std::wstring& val) {
    HKEY k;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, sub.c_str(), 0, nullptr, 0,
                        KEY_WRITE | KEY_WOW64_32KEY, nullptr, &k, nullptr) != ERROR_SUCCESS)
        return false;
    LONG r = RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)val.c_str(),
                            (DWORD)(val.size() + 1) * 2);
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}
static bool register32() {
    std::wstring dll32 = exeDir() + L"\\MioIme32.dll";
    if (GetFileAttributesW(dll32.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    std::wstring base = L"Software\\Classes\\CLSID\\{0C192571-DB71-4171-B948-63E9A655101D}";
    if (!regSet32(base, nullptr, L"Mio輸入法")) return false;
    if (!regSet32(base + L"\\InprocServer32", nullptr, dll32)) return false;
    regSet32(base + L"\\InprocServer32", L"ThreadingModel", L"Apartment");
    return true;
}
static void unregister32() {
    HKEY k;
    // RegDeleteTreeW 不支援 WOW64 旗標，先用 32 位元檢視開父鍵再刪子樹
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Classes\\CLSID", 0,
                      KEY_ALL_ACCESS | KEY_WOW64_32KEY, &k) == ERROR_SUCCESS) {
        RegDeleteTreeW(k, L"{0C192571-DB71-4171-B948-63E9A655101D}");
        RegCloseKey(k);
    }
}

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
// 載入指定資料夾的 DLL 跑 DllRegisterServer（補類別登記），並給資料夾加沙箱唯讀
static bool reregisterDir(const std::wstring& dir) {
    bool aclOk = applyAppPackagesRead(dir, true);
    HMODULE h = LoadLibraryW((dir + L"\\MioIme.dll").c_str());
    if (!h) return false;
    auto fn = (HRESULT (STDAPICALLTYPE*)())GetProcAddress(h, "DllRegisterServer");
    bool ok = false;
    if (fn) { CoInitialize(nullptr); ok = SUCCEEDED(fn()); CoUninitialize(); }
    FreeLibrary(h);
    return ok && aclOk;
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
        // 已在註冊資料夾裡：清掉舊 .old（檔案覆蓋在解壓時已完成），
        // 再重新註冊一次，讓新版補的類別登記與沙箱權限生效
        reregisterDir(targetDir);
        DeleteFileW((targetDir + L"\\MioIme.dll.old").c_str());
        DeleteFileW((targetDir + L"\\MioIme32.dll.old").c_str());
        cleanLegacyExes(targetDir);
        if (!quiet) MessageBoxW(nullptr, L"這就是已註冊的資料夾，檔案已在原地。\n"
                             L"若解壓覆蓋時 MioIme.dll 因使用中沒蓋過去，"
                             L"請把新版解壓到暫存資料夾，再開裡面的 MioImeSetup.exe 按「更新到此版本」。",
                    L"Mio輸入法", MB_ICONINFORMATION);
        return 0;
    }
    const wchar_t* files[] = {L"MioIme.dll", L"MioIme32.dll", L"MioImeSetup.exe",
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
    // 新版 DLL 換入後重新註冊，讓補的類別登記與沙箱權限生效（失敗不擋更新）
    reregisterDir(targetDir);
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
    DeleteFileW((exeDir() + L"\\MioIme32.dll.old").c_str());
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
    // Store 程式沙箱唯讀權限：註冊時加、解除時移除；失敗不擋註冊
    bool aclOk = SUCCEEDED(hr) ? applyAppPackagesRead(exeDir(), !unregister) : false;
    // x64 註冊成功後，32 位元 DLL 一併註冊／解除
    if (SUCCEEDED(hr)) { if (unregister) unregister32(); else register32(); }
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
        std::wstring msg = unregister
            ? L"已解除註冊，語言列不再顯示 Mio輸入法。資料夾可以直接刪除。"
            : carriedData
              ? L"註冊完成，舊資料夾的字根表與設定已自動帶過來，不用重新匯入。\n"
                L"語言列（Win+空白鍵）可以切換到 Mio輸入法。"
              : L"註冊完成。語言列（Win+空白鍵）可以切換到 Mio輸入法。\n"
                L"第一次使用前，請先執行 MioImeSetup.exe 匯入字根表。";
        if (!unregister)
            msg += aclOk ? L"\n已給資料夾加 Store 程式沙箱唯讀權限，Store 程式也讀得到字根表。"
                         : L"\n注意：沙箱唯讀權限設定失敗，Store 程式可能讀不到字根表；一般程式不受影響。";
        MessageBoxW(nullptr, msg.c_str(), L"Mio輸入法", MB_ICONINFORMATION);
        return 0;
    }
    wchar_t msg[128];
    wsprintfW(msg, L"註冊失敗，錯誤碼 0x%08X。請確認以系統管理員身分執行。", (unsigned)hr);
    MessageBoxW(nullptr, msg, L"Mio輸入法", MB_ICONERROR);
    return 1;
}
