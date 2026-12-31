// Mio輸入法 安裝與設定小視窗（MioImeSetup.exe）：匯入字根表＋打賞／GitHub／語言／說明
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <string>
#include "table.h"

static const wchar_t* KOFI_URL = L"https://ko-fi.com/shuhtaiwan";
static const wchar_t* GITHUB_URL = L"https://github.com/Shuh-Taiwan/mio-ime";

static std::wstring exeDir() {
    wchar_t buf[MAX_PATH]; GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring p = buf; return p.substr(0, p.find_last_of(L'\\'));
}
static std::wstring readTextFile(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return L"";
    DWORD size = GetFileSize(h, nullptr);
    std::string bytes(size, 0); DWORD read = 0;
    ReadFile(h, &bytes[0], size, &read, nullptr); CloseHandle(h);
    bytes.resize(read);
    if (bytes.size() >= 2 && (unsigned char)bytes[0] == 0xFF && (unsigned char)bytes[1] == 0xFE)
        return std::wstring((wchar_t*)(bytes.data() + 2), (bytes.size() - 2) / 2);
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), (int)bytes.size(), nullptr, 0);
    UINT cp = n > 0 ? CP_UTF8 : 950;
    n = MultiByteToWideChar(cp, 0, bytes.data(), (int)bytes.size(), nullptr, 0);
    std::wstring out(n, 0);
    MultiByteToWideChar(cp, 0, bytes.data(), (int)bytes.size(), &out[0], n);
    if (!out.empty() && out[0] == 0xFEFF) out.erase(0, 1);
    return out;
}

enum { ID_IMPORT = 101, ID_KOFI, ID_GITHUB, ID_HELP, ID_LANG, ID_LOGO, ID_STATUS, ID_IMPORT_J, ID_IMPORT_C, ID_REGPATH, ID_WARN, ID_BADGE, ID_BADGE_LABEL, ID_REGISTER, ID_UNREGISTER, ID_BADGE_RESET, ID_UPDATE, ID_LANG_LABEL };
static HWND g_status, g_lang, g_regpath, g_warn, g_badge, g_hwnd, g_updateBtn;
static bool g_showUpdate = false; // 註冊指向別的資料夾：顯示「更新到此版本」按鈕
static bool g_updateDone = false;
static bool g_badgeLoading = false; // 程式設定標誌字時不觸發存檔（避免把預設「澪」寫進新資料夾）
static int g_langIdx = 0; // 0 繁中 1 English 2 日本語

struct Texts { const wchar_t *title, *import_, *importJ, *importC, *kofi, *github, *help, *lang, *badge, *reg, *unreg, *regFail, *resetPos, *update, *updateWarn, *updateDone; };
static const Texts TEXTS[3] = {
 {L"Mio輸入法 安裝與設定 0.1.6", L"匯入字根表", L"匯入日文表", L"匯入簡體表", L"☕ 打賞", L"GitHub", L"說明", L"語言", L"標誌字", L"註冊輸入法", L"解除註冊", L"找不到同資料夾的 MioImeHelper.exe，無法註冊。", L"標誌位置重置", L"更新到此版本", L"⚠ 偵測到已安裝的舊版在別的資料夾。按下方按鈕更新，字根表與設定會保留。", L"更新完成。請重新開啟程式（或切換輸入法）生效。\n之後請開已註冊資料夾裡的 MioImeSetup.exe，這個解壓資料夾可以刪了。"},
 {L"Mio IME Setup & Settings 0.1.6", L"Import table", L"Import Japanese", L"Import Simplified", L"☕ Tip", L"GitHub", L"Help", L"Language", L"Badge", L"Register IME", L"Unregister", L"MioImeHelper.exe not found in this folder.", L"Reset badge position", L"Update to this version", L"⚠ An installed copy was found in another folder. Click below to update; your tables and settings are kept.", L"Update complete. Restart your apps (or switch input method) to apply.\nFrom now on, open MioImeSetup.exe in the registered folder; this extracted folder can be deleted."},
 {L"Mio入力法 セットアップと設定 0.1.6", L"字根表をインポート", L"日本語表をインポート", L"簡体字表をインポート", L"☕ 支援", L"GitHub", L"説明", L"言語", L"表示文字", L"登録する", L"登録解除", L"同じフォルダに MioImeHelper.exe が見つかりません。", L"表示位置をリセット", L"このバージョンに更新", L"⚠ 別のフォルダにインストール済みのコピーが見つかりました。下のボタンで更新できます。字根表と設定は保持されます。", L"更新が完了しました。アプリを再起動（または入力方式を切り替え）すると反映されます。\n今後は登録済みフォルダの MioImeSetup.exe を開いてください。この展開フォルダは削除できます。"},
};

static int tableCodes(const wchar_t* file) {
    Table t; parseTableText(readTextFile(exeDir() + L"\\data\\" + file), t);
    return (int)t.codes;
}
static std::wstring badgeIni() { return exeDir() + L"\\data\\config.ini"; }
static void saveBadgeChar(const std::wstring& ch) {
    CreateDirectoryW((exeDir() + L"\\data").c_str(), nullptr);
    WritePrivateProfileStringW(L"Settings", L"BadgeChar",
                               ch.empty() ? L"澪" : ch.substr(0, 1).c_str(),
                               badgeIni().c_str());
}
static std::wstring loadBadgeChar() {
    wchar_t buf[8] = L"澪";
    GetPrivateProfileStringW(L"Settings", L"BadgeChar", L"澪", buf, 8, badgeIni().c_str());
    return buf[0] ? std::wstring(1, buf[0]) : std::wstring(L"澪");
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
// 更新按鈕出現時，下方控件整體下移、視窗加高；不出現時維持原版面
static void layout() {
    if (!g_hwnd) return;
    int dy = g_showUpdate ? 44 : 0;
    struct { int id, x, y, w, h; } rows[] = {
        {ID_IMPORT,16,132,128,32},{ID_IMPORT_J,152,132,128,32},{ID_IMPORT_C,288,132,128,32},
        {ID_REGISTER,16,176,196,32},{ID_UNREGISTER,220,176,196,32},
        {ID_BADGE_LABEL,16,224,50,22},{ID_BADGE,70,220,60,28},{ID_BADGE_RESET,144,220,180,28},
        {ID_LANG_LABEL,16,268,50,22},{ID_LANG,70,264,160,120},{ID_HELP,240,264,86,32},
        {ID_KOFI,16,308,196,32},{ID_GITHUB,220,308,196,32},
    };
    for (auto& r : rows)
        SetWindowPos(GetDlgItem(g_hwnd, r.id), nullptr, r.x, r.y + dy, r.w, r.h,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    if (g_updateBtn) ShowWindow(g_updateBtn, g_showUpdate ? SW_SHOW : SW_HIDE);
    RECT rc; GetWindowRect(g_hwnd, &rc);
    SetWindowPos(g_hwnd, nullptr, 0, 0, rc.right - rc.left, 400 + dy,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}
static void refreshStatus() {
    int main_ = tableCodes(L"table.txt"), j = tableCodes(L"table-j.txt"),
        c = tableCodes(L"table-c.txt");
    wchar_t buf[256];
    if (g_langIdx == 1)
        wsprintfW(buf, L"Main: %d  Japanese: %d  Simplified: %d", main_, j, c);
    else if (g_langIdx == 2)
        wsprintfW(buf, L"字根表 %d・日本語表 %d・簡体字表 %d", main_, j, c);
    else
        wsprintfW(buf, L"主表 %s・日文表 %s・簡體表 %s",
                  main_ ? (L"已匯入 " + std::to_wstring(main_) + L" 組").c_str() : L"未匯入",
                  j ? (L"已匯入 " + std::to_wstring(j) + L" 組").c_str() : L"未匯入",
                  c ? (L"已匯入 " + std::to_wstring(c) + L" 組").c_str() : L"未匯入");
    SetWindowTextW(g_status, buf);
    // 顯示註冊路徑；跟設定程式所在資料夾不一致時警告（匯錯地方不會生效）
    std::wstring reg = registeredDllPath();
    if (reg.empty()) {
        SetWindowTextW(g_regpath, L"註冊路徑：尚未註冊");
        SetWindowTextW(g_warn, L"");
        g_showUpdate = false;
        layout();
        return;
    }
    SetWindowTextW(g_regpath, (L"註冊路徑：" + reg).c_str());
    std::wstring regDir = reg.substr(0, reg.find_last_of(L'\\'));
    bool mismatch = _wcsicmp(regDir.c_str(), exeDir().c_str()) != 0;
    g_showUpdate = mismatch && !g_updateDone;
    SetWindowTextW(g_warn, !mismatch ? L""
        : g_updateDone ? TEXTS[g_langIdx].updateDone
        : TEXTS[g_langIdx].updateWarn);
    layout();
}
static void applyLang(HWND hwnd) {
    const Texts& t = TEXTS[g_langIdx];
    SetWindowTextW(hwnd, t.title);
    SetDlgItemTextW(hwnd, ID_IMPORT, t.import_);
    SetDlgItemTextW(hwnd, ID_IMPORT_J, t.importJ);
    SetDlgItemTextW(hwnd, ID_IMPORT_C, t.importC);
    SetDlgItemTextW(hwnd, ID_KOFI, t.kofi);
    SetDlgItemTextW(hwnd, ID_GITHUB, t.github);
    SetDlgItemTextW(hwnd, ID_HELP, t.help);
    SetDlgItemTextW(hwnd, ID_BADGE_LABEL, t.badge);
    SetDlgItemTextW(hwnd, ID_REGISTER, t.reg);
    SetDlgItemTextW(hwnd, ID_UNREGISTER, t.unreg);
    SetDlgItemTextW(hwnd, ID_BADGE_RESET, t.resetPos);
    SetDlgItemTextW(hwnd, ID_UPDATE, t.update);
    refreshStatus();
    wchar_t ini[MAX_PATH];
    wsprintfW(ini, L"%s\\config.ini", exeDir().c_str());
    const wchar_t* codes[3] = {L"zh-TW", L"en", L"ja"};
    WritePrivateProfileStringW(L"Settings", L"Language", codes[g_langIdx], ini);
}
static void openGithub(HWND hwnd) {
    ShellExecuteW(hwnd, L"open", GITHUB_URL, nullptr, nullptr, SW_SHOWNORMAL);
}
// 設定內直接註冊／解除註冊：呼叫同資料夾輔助程式 MioImeHelper.exe（會跳 UAC），
// 使用者只開設定一支就能完成所有工作。註冊程式結束後刷新註冊路徑顯示。
struct RegWait { HWND hwnd; HANDLE proc; int mode; }; // mode 0 註冊/解除 1 更新
static DWORD WINAPI regWaitThread(LPVOID arg) {
    RegWait* w = (RegWait*)arg;
    WaitForSingleObject(w->proc, INFINITE);
    DWORD code = 1; GetExitCodeProcess(w->proc, &code);
    CloseHandle(w->proc);
    PostMessageW(w->hwnd, WM_APP + 1, (WPARAM)w->mode, (LPARAM)code);
    delete w;
    return 0;
}
// mode: 0 註冊 1 解除註冊 2 更新到此版本（呼叫輔助程式 /update，不用打指令）
static void runRegister(HWND hwnd, int mode) {
    std::wstring dir = exeDir();
    std::wstring exe = dir + L"\\MioImeHelper.exe";
    SHELLEXECUTEINFOW sei{}; sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.hwnd = hwnd; sei.lpVerb = L"open"; sei.lpFile = exe.c_str();
    sei.lpParameters = mode == 1 ? L"/unregister" : mode == 2 ? L"/update /quiet" : nullptr;
    sei.lpDirectory = dir.c_str(); sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei)) {
        if (GetLastError() != ERROR_CANCELLED) // 使用者自己取消 UAC 不跳錯誤
            MessageBoxW(hwnd, TEXTS[g_langIdx].regFail, L"Mio輸入法", MB_ICONERROR);
        return;
    }
    if (sei.hProcess) {
        RegWait* w = new RegWait{hwnd, sei.hProcess, mode == 2 ? 1 : 0};
        HANDLE th = CreateThread(nullptr, 0, regWaitThread, w, 0, nullptr);
        if (th) CloseHandle(th); else { CloseHandle(sei.hProcess); delete w; }
    }
}
static const wchar_t* HELP_TEXT =
    L"【這是什麼】\r\n"
    L"Mio輸入法是通用型輸入法，不內建字根表。匯入什麼字根表，它就是什麼輸入法。\r\n"
    L"\r\n"
    L"【註冊】\r\n"
    L"按設定視窗的「註冊輸入法」即可（會要求系統管理員權限），\r\n"
    L"語言列就會出現 Mio輸入法，圖示是「M」一個字；「解除註冊」也在設定裡。\r\n"
    L"搬移資料夾後要重新註冊一次。\r\n"
    L"設定視窗會顯示註冊路徑，跟設定所在資料夾不一致時會警告。\r\n"
    L"\r\n"
    L"【匯入字根表】\r\n"
    L"按「匯入字根表」選你的表，支援三種格式，UTF-8 與 UTF-16 都可以：\r\n"
    L"1. 字根碼 空白 候選1 候選2…\r\n"
    L"2. 字根碼 TAB 字詞\r\n"
    L"3. 字根碼,字詞\r\n"
    L"\r\n"
    L"【三表切換】\r\n"
    L"主表、日文表、簡體表可以並存，分別按匯入按鈕匯入\r\n"
    L"（如 LiuCJK.txt、LiuJAP.txt、LiuT2S.txt）。\r\n"
    L"組字打 ,,t 空白切主表、,,j 空白切日文、,,c 空白切簡體，\r\n"
    L"切換不送出文字。沒匯入該表時打切換碼不切換。\r\n"
    L"\r\n"
    L"【左下標誌】\r\n"
    L"輸入法啟用時左下角有標誌常駐，螢光黃綠字、深綠描邊，\r\n"
    L"跟著模式變字：主表顯示標誌字（預設「澪」，匯入 Liu 開頭的\r\n"
    L"字根表自動填「嘸」，可在設定改）、日文「日」、簡體「簡」。\r\n"
    L"英文模式時標誌變灰（字不變），單按 Shift 切回中文；\r\n"
    L"中英模式每個程式各記一份，標誌顯示目前程式的模式。\r\n"
    L"對標誌按右鍵有選單：程式設定、開啟設定目錄、說明。\r\n"
    L"標誌可用滑鼠左鍵按住拖曳移動，位置會記住，候選字跟著走；\r\n"
    L"設定視窗的「標誌位置重置」可讓它回左下角。\r\n"
    L"\r\n"
    L"【按鍵】\r\n"
    L"打字根組字，空白鍵選第一候選，候選編號從 0 開始，\r\n"
    L"按 0 選第一候選、1 選第二…9 選第十，Enter 送出原碼，\r\n"
    L"Esc 取消，Backspace 刪碼，PageUp／PageDown 翻頁，Shift 單按切中英。\r\n"
    L"沒組字時不搶鍵：空白鍵、冒號、數字都直接交給應用程式。\r\n"
    L"\r\n"
    L"【更新】\r\n"
    L"新版 zip 解壓後，開裡面的 MioImeSetup.exe，\r\n"
    L"按「更新到此版本」即可，字根表不用重新匯入、不用重新註冊。\r\n"
    L"註冊到新資料夾時，舊資料夾的字根表與設定也會自動帶過來。\r\n"
    L"開著的程式繼續用舊版，重開後自動用新版。\r\n"
    L"更新完請開已註冊資料夾裡的 MioImeSetup.exe，解壓資料夾可以刪了。\r\n"
    L"\r\n"
    L"【已知限制】\r\n"
    L"支援 64 與 32 位元程式，並支援 Windows Store 程式；\r\n"
    L"註冊時會給資料夾加沙箱唯讀權限，讓 Store 程式讀得到字根表，\r\n"
    L"解除註冊時移除。程式未簽章，Windows 可能跳警告。\r\n";

static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_CREATE: {
        g_hwnd = hwnd;
        CreateWindowW(L"STATIC", L"Mio輸入法 0.1.6", WS_CHILD | WS_VISIBLE | SS_NOTIFY,
                      16, 12, 200, 28, hwnd, (HMENU)ID_LOGO, nullptr, nullptr);
        g_status = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                                 16, 44, 400, 22, hwnd, (HMENU)ID_STATUS, nullptr, nullptr);
        g_regpath = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                                  16, 68, 400, 22, hwnd, (HMENU)ID_REGPATH, nullptr, nullptr);
        g_warn = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                               16, 92, 400, 36, hwnd, (HMENU)ID_WARN, nullptr, nullptr);
        g_updateBtn = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_DEFPUSHBUTTON,
                      16, 132, 400, 36, hwnd, (HMENU)ID_UPDATE, nullptr, nullptr);
        CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE, 16, 132, 128, 32,
                      hwnd, (HMENU)ID_IMPORT, nullptr, nullptr);
        CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE, 152, 132, 128, 32,
                      hwnd, (HMENU)ID_IMPORT_J, nullptr, nullptr);
        CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE, 288, 132, 128, 32,
                      hwnd, (HMENU)ID_IMPORT_C, nullptr, nullptr);
        CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE, 16, 176, 196, 32,
                      hwnd, (HMENU)ID_REGISTER, nullptr, nullptr);
        CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE, 220, 176, 196, 32,
                      hwnd, (HMENU)ID_UNREGISTER, nullptr, nullptr);
        CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, 16, 224, 50, 22,
                      hwnd, (HMENU)ID_BADGE_LABEL, nullptr, nullptr);
        g_badge = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_CENTER,
                                70, 220, 60, 28, hwnd, (HMENU)ID_BADGE, nullptr, nullptr);
        SendMessageW(g_badge, EM_LIMITTEXT, 2, 0);
        g_badgeLoading = true;
        SetWindowTextW(g_badge, loadBadgeChar().c_str());
        g_badgeLoading = false;
        CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE, 144, 220, 180, 28,
                      hwnd, (HMENU)ID_BADGE_RESET, nullptr, nullptr);
        CreateWindowW(L"STATIC", L"語言", WS_CHILD | WS_VISIBLE, 16, 268, 50, 22,
                      hwnd, (HMENU)ID_LANG_LABEL, nullptr, nullptr);
        g_lang = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                               70, 264, 160, 120, hwnd, (HMENU)ID_LANG, nullptr, nullptr);
        SendMessageW(g_lang, CB_ADDSTRING, 0, (LPARAM)L"繁體中文");
        SendMessageW(g_lang, CB_ADDSTRING, 0, (LPARAM)L"English");
        SendMessageW(g_lang, CB_ADDSTRING, 0, (LPARAM)L"日本語");
        wchar_t ini[MAX_PATH], buf[16] = L"zh-TW";
        wsprintfW(ini, L"%s\\config.ini", exeDir().c_str());
        GetPrivateProfileStringW(L"Settings", L"Language", L"zh-TW", buf, 16, ini);
        g_langIdx = wcscmp(buf, L"en") == 0 ? 1 : wcscmp(buf, L"ja") == 0 ? 2 : 0;
        SendMessageW(g_lang, CB_SETCURSEL, g_langIdx, 0);
        CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE, 240, 264, 86, 32,
                      hwnd, (HMENU)ID_HELP, nullptr, nullptr);
        CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE, 16, 308, 196, 32,
                      hwnd, (HMENU)ID_KOFI, nullptr, nullptr);
        CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE, 220, 308, 196, 32,
                      hwnd, (HMENU)ID_GITHUB, nullptr, nullptr);
        applyLang(hwnd);
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case ID_BADGE:
            if (HIWORD(w) == EN_CHANGE && !g_badgeLoading) {
                wchar_t buf[8] = L"";
                GetWindowTextW(g_badge, buf, 8);
                if (buf[0]) saveBadgeChar(buf);
            }
            break;
        case ID_LOGO: openGithub(hwnd); break; // 點 logo 連 GitHub
        case ID_GITHUB: openGithub(hwnd); break;
        case ID_BADGE_RESET:
            // 清除存的位置，標誌一秒內自動回左下角預設（DLL 計時器重讀 config）
            CreateDirectoryW((exeDir() + L"\\data").c_str(), nullptr);
            WritePrivateProfileStringW(L"Settings", L"BadgeX", nullptr, badgeIni().c_str());
            WritePrivateProfileStringW(L"Settings", L"BadgeY", nullptr, badgeIni().c_str());
            break;
        case ID_REGISTER: runRegister(hwnd, 0); break;
        case ID_UNREGISTER: runRegister(hwnd, 1); break;
        case ID_UPDATE: runRegister(hwnd, 2); break;
        case ID_KOFI:
            ShellExecuteW(hwnd, L"open", KOFI_URL, nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case ID_LANG:
            if (HIWORD(w) == CBN_SELCHANGE) {
                g_langIdx = (int)SendMessageW(g_lang, CB_GETCURSEL, 0, 0);
                applyLang(hwnd);
            }
            break;
        case ID_HELP: {
            HWND help = CreateWindowExW(WS_EX_TOPMOST, L"EDIT", HELP_TEXT,
                WS_OVERLAPPEDWINDOW | WS_VISIBLE | ES_MULTILINE | ES_READONLY | WS_VSCROLL,
                CW_USEDEFAULT, CW_USEDEFAULT, 460, 420, hwnd, nullptr, nullptr, nullptr);
            (void)help;
            break;
        }
        case ID_IMPORT: case ID_IMPORT_J: case ID_IMPORT_C: {
            wchar_t file[MAX_PATH] = L"";
            OPENFILENAMEW ofn{}; ofn.lStructSize = sizeof(ofn); ofn.hwndOwner = hwnd;
            ofn.lpstrFilter = L"字根表 (*.txt;*.lime;*.dict)\0*.txt;*.lime;*.dict\0所有檔案\0*.*\0";
            ofn.lpstrFile = file; ofn.nMaxFile = MAX_PATH;
            ofn.Flags = OFN_FILEMUSTEXIST;
            if (GetOpenFileNameW(&ofn)) {
                std::wstring dir = exeDir() + L"\\data";
                CreateDirectoryW(dir.c_str(), nullptr);
                std::wstring dst = dir + (LOWORD(w) == ID_IMPORT_J ? L"\\table-j.txt"
                                        : LOWORD(w) == ID_IMPORT_C ? L"\\table-c.txt"
                                        : L"\\table.txt");
                if (CopyFileW(file, dst.c_str(), FALSE)) {
                    if (LOWORD(w) == ID_IMPORT) {
                        // 匯入 Liu 開頭的主表，標誌字自動填「嘸」（可再手改）
                        std::wstring fn = file;
                        size_t slash = fn.find_last_of(L'\\');
                        if (slash != std::wstring::npos) fn = fn.substr(slash + 1);
                        if (fn.size() >= 3 && _wcsnicmp(fn.c_str(), L"Liu", 3) == 0) {
                            SetWindowTextW(g_badge, L"嘸");
                            saveBadgeChar(L"嘸");
                        }
                    }
                    refreshStatus();
                    MessageBoxW(hwnd, L"匯入完成。切換到 Mio輸入法即可打字。",
                                L"Mio輸入法", MB_ICONINFORMATION);
                } else {
                    MessageBoxW(hwnd, L"匯入失敗，無法複製檔案。", L"Mio輸入法", MB_ICONERROR);
                }
            }
            break;
        }
        }
        return 0;
    case WM_CTLCOLORSTATIC:
        if ((HWND)l == g_warn) {
            SetTextColor((HDC)w, RGB(200, 0, 0));
            SetBkMode((HDC)w, TRANSPARENT);
            return (LRESULT)GetStockObject(NULL_BRUSH);
        }
        break;
    case WM_APP + 1: // 輔助程式結束
        // data 可能已自動帶過來：標誌字與三表狀態一起刷新
        g_badgeLoading = true;
        SetWindowTextW(g_badge, loadBadgeChar().c_str());
        g_badgeLoading = false;
        if (w == 1 && l == 0) { // 更新成功
            g_updateDone = true;
            refreshStatus();
            MessageBoxW(hwnd, TEXTS[g_langIdx].updateDone, L"Mio輸入法", MB_ICONINFORMATION);
        } else refreshStatus();
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, w, l);
}

int WINAPI wWinMain(HINSTANCE h, HINSTANCE, LPWSTR cmdLine, int show) {
    WNDCLASSW wc{}; wc.lpfnWndProc = proc; wc.hInstance = h;
    wc.lpszClassName = L"MioImeSetup";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowW(L"MioImeSetup", L"Mio輸入法 安裝與設定 0.1.6",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 448, 400, nullptr, nullptr, h, nullptr);
    ShowWindow(hwnd, show);
    if (cmdLine && wcsstr(cmdLine, L"/help"))
        PostMessageW(hwnd, WM_COMMAND, ID_HELP, 0); // 左下標誌右鍵「說明」直接開說明
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}
