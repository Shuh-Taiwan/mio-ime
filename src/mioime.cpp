// Mio輸入法 0.1.6 — 通用型 TSF 輸入法，不內建字根表，匯入使用者字根表。
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <msctf.h>
#include <olectl.h>
#include <shellapi.h>
#include <windowsx.h>
#include <string>
#include <vector>
#include <functional>
#include "table.h"

static const CLSID CLSID_MioIME =
 {0x0c192571,0xdb71,0x4171,{0xb9,0x48,0x63,0xe9,0xa6,0x55,0x10,0x1d}};
static const GUID GUID_Profile =
 {0xc420fa4a,0xd4fa,0x4caa,{0xa4,0xe9,0x64,0xa3,0xbf,0x06,0xb3,0x97}};
static HINSTANCE g_hInst = nullptr;
static LONG g_ref = 0;

static std::wstring dllDir() {
    wchar_t buf[MAX_PATH]; GetModuleFileNameW(g_hInst, buf, MAX_PATH);
    std::wstring p = buf; size_t s = p.find_last_of(L'\\');
    return s == std::wstring::npos ? L"." : p.substr(0, s);
}
static std::wstring dllPath() {
    wchar_t buf[MAX_PATH]; GetModuleFileNameW(g_hInst, buf, MAX_PATH); return buf;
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
    UINT cp = n > 0 ? CP_UTF8 : 950; // 不是 UTF-8 就當 Big5
    n = MultiByteToWideChar(cp, 0, bytes.data(), (int)bytes.size(), nullptr, 0);
    std::wstring out(n, 0);
    MultiByteToWideChar(cp, 0, bytes.data(), (int)bytes.size(), &out[0], n);
    if (!out.empty() && out[0] == 0xFEFF) out.erase(0, 1);
    return out;
}

struct EditSession : ITfEditSession {
    LONG ref = 1; std::function<HRESULT(TfEditCookie)> fn;
    explicit EditSession(std::function<HRESULT(TfEditCookie)> f) : fn(f) {}
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_ITfEditSession) { *ppv = this; AddRef(); return S_OK; }
        *ppv = nullptr; return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref); }
    STDMETHODIMP_(ULONG) Release() override { LONG r = InterlockedDecrement(&ref); if (!r) delete this; return r; }
    STDMETHODIMP DoEditSession(TfEditCookie ec) override { return fn(ec); }
};

class MioIME : public ITfTextInputProcessor, public ITfThreadMgrEventSink,
               public ITfKeyEventSink, public ITfCompositionSink {
public:
    MioIME() { InterlockedIncrement(&g_ref); }
    ~MioIME() {
        if (badgeWnd_) { KillTimer(badgeWnd_, 1); DestroyWindow(badgeWnd_); }
        if (candWnd_) DestroyWindow(candWnd_);
        InterlockedDecrement(&g_ref);
    }

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_ITfTextInputProcessor)
            *ppv = (ITfTextInputProcessor*)this;
        else if (riid == IID_ITfThreadMgrEventSink) *ppv = (ITfThreadMgrEventSink*)this;
        else if (riid == IID_ITfKeyEventSink) *ppv = (ITfKeyEventSink*)this;
        else if (riid == IID_ITfCompositionSink) *ppv = (ITfCompositionSink*)this;
        else { *ppv = nullptr; return E_NOINTERFACE; }
        AddRef(); return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref_); }
    STDMETHODIMP_(ULONG) Release() override { LONG r = InterlockedDecrement(&ref_); if (!r) delete this; return r; }

    // ITfTextInputProcessorEx
    STDMETHODIMP Activate(ITfThreadMgr* ptm, TfClientId tid) override {
        return ActivateEx(ptm, tid, 0);
    }
    HRESULT ActivateEx(ITfThreadMgr* ptm, TfClientId tid, DWORD) {
        threadMgr_ = ptm; threadMgr_->AddRef(); clientId_ = tid;
        ITfSource* src = nullptr;
        if (SUCCEEDED(ptm->QueryInterface(IID_ITfSource, (void**)&src))) {
            src->AdviseSink(IID_ITfThreadMgrEventSink, (ITfThreadMgrEventSink*)this, &tmCookie_);
            src->Release();
        }
        ITfKeystrokeMgr* km = nullptr;
        if (SUCCEEDED(ptm->QueryInterface(IID_ITfKeystrokeMgr, (void**)&km))) {
            km->AdviseKeyEventSink(tid, this, TRUE); km->Release();
        }
        loadTables(true);
        activated_ = true; focus_ = true;
        showBadge();
        return S_OK;
    }
    STDMETHODIMP Deactivate() override {
        activated_ = false; focus_ = false; // 切到其他輸入法：標誌與候選字必須消失
        cancelComposition();
        hideCand();
        hideBadge();
        if (threadMgr_) {
            ITfKeystrokeMgr* km = nullptr;
            if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfKeystrokeMgr, (void**)&km))) {
                km->UnadviseKeyEventSink(clientId_); km->Release();
            }
            ITfSource* src = nullptr;
            if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfSource, (void**)&src))) {
                if (tmCookie_) src->UnadviseSink(tmCookie_);
                src->Release();
            }
            threadMgr_->Release(); threadMgr_ = nullptr;
        }
        return S_OK;
    }

    // ITfThreadMgrEventSink
    STDMETHODIMP OnInitDocumentMgr(ITfDocumentMgr*) override { return S_OK; }
    STDMETHODIMP OnUninitDocumentMgr(ITfDocumentMgr*) override { return S_OK; }
    STDMETHODIMP OnSetFocus(ITfDocumentMgr* pdimFocus, ITfDocumentMgr*) override {
        focus_ = pdimFocus != nullptr;
        if (!focus_) { cancelComposition(); hideCand(); hideBadge(); }
        else showBadge();
        return S_OK;
    }
    STDMETHODIMP OnPushContext(ITfContext*) override { return S_OK; }
    STDMETHODIMP OnPopContext(ITfContext*) override { return S_OK; }

    // ITfCompositionSink
    STDMETHODIMP OnCompositionTerminated(TfEditCookie, ITfComposition*) override {
        if (composition_) { composition_->Release(); composition_ = nullptr; }
        code_.clear(); candidates_.clear(); hideCand();
        return S_OK;
    }

    // ITfKeyEventSink — 沒組字時只攔字根鍵，其餘全部放行
    STDMETHODIMP OnSetFocus(BOOL) override { return S_OK; }
    STDMETHODIMP OnTestKeyDown(ITfContext*, WPARAM w, LPARAM, BOOL* eaten) override {
        trackShift(w, true);
        *eaten = shouldEat(w) ? TRUE : FALSE;
        return S_OK;
    }
    STDMETHODIMP OnTestKeyUp(ITfContext*, WPARAM w, LPARAM, BOOL* eaten) override {
        trackShift(w, false);
        *eaten = FALSE; // 放開一律不攔，空白鍵按住狀態完整交給程式
        return S_OK;
    }
    STDMETHODIMP OnKeyDown(ITfContext* pic, WPARAM w, LPARAM, BOOL* eaten) override {
        *eaten = shouldEat(w) ? TRUE : FALSE;
        if (*eaten) handleKey(pic, w);
        return S_OK;
    }
    STDMETHODIMP OnKeyUp(ITfContext*, WPARAM, LPARAM, BOOL* eaten) override {
        *eaten = FALSE; return S_OK;
    }
    STDMETHODIMP OnPreservedKey(ITfContext*, REFGUID, BOOL* eaten) override {
        *eaten = FALSE; return S_OK;
    }

private:
    LONG ref_ = 1;
    ITfThreadMgr* threadMgr_ = nullptr;
    TfClientId clientId_ = 0;
    DWORD tmCookie_ = 0;
    ITfComposition* composition_ = nullptr;
    ITfContext* context_ = nullptr;
    std::wstring code_;
    std::vector<std::wstring> candidates_;
    int page_ = 0;
    bool chinese_ = true;
    bool shiftAlone_ = false;
    HWND candWnd_ = nullptr;
    HWND badgeWnd_ = nullptr;
    bool dragging_ = false; // 標誌拖曳中
    bool activated_ = false; // TSF 已啟用（切走輸入法後 false）
    bool focus_ = false;     // 文件有焦點
    int dragOffX_ = 0, dragOffY_ = 0;
    Table table_, tableJ_, tableC_;
    FILETIME tableTime_ = {}, tableJTime_ = {}, tableCTime_ = {};
    int mode_ = 0; // 0 主表 ,,t／1 日文 ,,j／2 簡體 ,,c

    void loadOne(const std::wstring& path, Table& table, FILETIME& time, bool force) {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) {
            table = Table{}; time = {}; return;
        }
        if (!force && CompareFileTime(&fad.ftLastWriteTime, &time) == 0) return;
        time = fad.ftLastWriteTime;
        Table t; parseTableText(readTextFile(path), t); table = std::move(t);
    }
    void loadTables(bool force = false) {
        loadOne(dllDir() + L"\\data\\table.txt", table_, tableTime_, force);
        loadOne(dllDir() + L"\\data\\table-j.txt", tableJ_, tableJTime_, force);
        loadOne(dllDir() + L"\\data\\table-c.txt", tableC_, tableCTime_, force);
        if (tableForMode(mode_).empty()) mode_ = 0;
    }
    const Table& tableForMode(int m) const {
        return m == 1 ? tableJ_ : m == 2 ? tableC_ : table_;
    }
    const Table& activeTable() const { return tableForMode(mode_); }
    bool composing() const { return !code_.empty(); }
    static bool isCodeKey(WPARAM w, wchar_t* ch = nullptr) {
        if (GetKeyState(VK_SHIFT) & 0x8000) return false; // Shift 組合鍵一律放行（含冒號）
        if (GetKeyState(VK_CONTROL) & 0x8000) return false;
        if (GetKeyState(VK_MENU) & 0x8000) return false;
        wchar_t c = 0;
        if (w >= 'A' && w <= 'Z') c = (wchar_t)(w - 'A' + 'a');
        else if (w == VK_OEM_COMMA) c = L',';
        else if (w == VK_OEM_PERIOD) c = L'.';
        else if (w == VK_OEM_4) c = L'[';
        else if (w == VK_OEM_6) c = L']';
        else if (w == VK_OEM_7) c = L'\'';
        else return false;
        if (ch) *ch = c;
        return true;
    }
    bool shouldEat(WPARAM w) {
        if (!chinese_) return false;
        wchar_t ch = 0;
        bool codeKey = isCodeKey(w, &ch);
        if (codeKey) loadTables(); // 匯入後不用重啟即可用
        if (table_.empty() && tableJ_.empty() && tableC_.empty()) return false;
        // 切換碼前綴每一步都攔（,,t/,,j/,,c），不讓 j/c/t 被放行打進輸入框
        if (codeKey && isSwitchCodePrefix(code_ + ch)) return true;
        if (composing()) {
            if (codeKey) return true;
            switch (w) {
                case VK_SPACE: case VK_RETURN: case VK_ESCAPE: case VK_BACK:
                case VK_PRIOR: case VK_NEXT: case VK_UP: case VK_DOWN:
                    return true;
                default:
                    return w >= '0' && w <= '9';
            }
        }
        return codeKey; // 沒組字：空白/數字/Enter/Esc/冒號全放行
    }
    void trackShift(WPARAM w, bool down) {
        if (w == VK_SHIFT || w == VK_LSHIFT || w == VK_RSHIFT) {
            if (down) shiftAlone_ = true;
            else if (shiftAlone_) {
                shiftAlone_ = false;
                chinese_ = !chinese_;
                if (!chinese_) { cancelComposition(); hideCand(); }
                renderBadge(); // 中英模式即時反映在標誌顏色（英文變灰）
            }
        } else if (down) shiftAlone_ = false;
    }
    void requestEdit(ITfContext* pic, std::function<HRESULT(TfEditCookie)> fn) {
        EditSession* es = new EditSession(fn);
        HRESULT hr; pic->RequestEditSession(clientId_, es, TF_ES_SYNC | TF_ES_READWRITE, &hr);
        es->Release();
    }
    void handleKey(ITfContext* pic, WPARAM w) {
        if (context_ != pic) {
            if (context_) context_->Release();
            context_ = pic; context_->AddRef();
        }
        wchar_t ch = 0;
        if (isCodeKey(w, &ch)) {
            code_ += ch; page_ = 0; refreshCandidates();
            requestEdit(pic, [this](TfEditCookie ec) { return updateComposition(ec); });
        } else if (w == VK_BACK) {
            code_.pop_back(); page_ = 0; refreshCandidates();
            if (code_.empty()) requestEdit(pic, [this](TfEditCookie ec) { return endComposition(ec, L""); });
            else requestEdit(pic, [this](TfEditCookie ec) { return updateComposition(ec); });
        } else if (w == VK_ESCAPE) {
            requestEdit(pic, [this](TfEditCookie ec) { return endComposition(ec, L""); });
        } else if (w == VK_RETURN) {
            std::wstring raw = code_;
            requestEdit(pic, [this, raw](TfEditCookie ec) { return endComposition(ec, raw); });
        } else if (w == VK_SPACE) {
            loadTables();
            int target = modeForSwitchCode(code_);
            if (target >= 0) {
                // 沒匯入該表就不切換；切換碼一律吞掉，不送出文字
                if (!tableForMode(target).empty()) mode_ = target;
                requestEdit(pic, [this](TfEditCookie ec) { return endComposition(ec, L""); });
                showBadge(); // 標誌跟著模式變字
            } else commitCandidate(0);
        } else if (w >= '0' && w <= '9') {
            // 候選編號從 0 開始（原版嘸蝦米）：0 選第一候選、1 選第二…9 選第十
            int idx = (int)(w - '0');
            commitCandidate(page_ * 10 + idx);
        } else if (w == VK_NEXT || w == VK_DOWN) {
            if ((page_ + 1) * 10 < (int)candidates_.size()) page_++;
            showCand();
        } else if (w == VK_PRIOR || w == VK_UP) {
            if (page_ > 0) page_--;
            showCand();
        }
    }
    void refreshCandidates() {
        candidates_.clear();
        if (auto* v = activeTable().find(code_)) candidates_ = *v;
    }
    void commitCandidate(int idx) {
        if (!context_) return;
        std::wstring text = (idx >= 0 && idx < (int)candidates_.size()) ? candidates_[idx] : code_;
        requestEdit(context_, [this, text](TfEditCookie ec) { return endComposition(ec, text); });
    }
    HRESULT updateComposition(TfEditCookie ec) {
        if (!composition_) {
            TF_SELECTION sel; ULONG fetched = 0;
            if (FAILED(context_->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched)) || !fetched)
                return E_FAIL;
            ITfContextComposition* cc = nullptr;
            HRESULT hr = context_->QueryInterface(IID_ITfContextComposition, (void**)&cc);
            if (SUCCEEDED(hr)) {
                hr = cc->StartComposition(ec, sel.range, this, &composition_);
                cc->Release();
            }
            sel.range->Release();
            if (FAILED(hr) || !composition_) return E_FAIL;
        }
        ITfRange* range = nullptr;
        if (SUCCEEDED(composition_->GetRange(&range))) {
            range->SetText(ec, 0, code_.c_str(), (LONG)code_.size());
            TF_SELECTION sel; sel.range = range; sel.style.ase = TF_AE_NONE; sel.style.fInterimChar = FALSE;
            context_->SetSelection(ec, 1, &sel);
            range->Release();
        }
        showCand(ec);
        return S_OK;
    }
    HRESULT endComposition(TfEditCookie ec, const std::wstring& text) {
        if (composition_) {
            ITfRange* range = nullptr;
            if (SUCCEEDED(composition_->GetRange(&range))) {
                range->SetText(ec, 0, text.c_str(), (LONG)text.size());
                range->Collapse(ec, TF_ANCHOR_END);
                TF_SELECTION sel; sel.range = range; sel.style.ase = TF_AE_NONE; sel.style.fInterimChar = FALSE;
                context_->SetSelection(ec, 1, &sel);
                range->Release();
            }
            composition_->EndComposition(ec);
            composition_->Release(); composition_ = nullptr;
        }
        code_.clear(); candidates_.clear(); page_ = 0; hideCand();
        return S_OK;
    }
    void cancelComposition() {
        if (composition_ && context_)
            requestEdit(context_, [this](TfEditCookie ec) { return endComposition(ec, L""); });
        code_.clear(); candidates_.clear();
    }
    // 顯示：左下角大字、真 alpha 透明底（UpdateLayeredWindow），無底框、無色鍵邊
    // 配色（用戶 2026-12-27 給色號）：組字碼／標誌 #EBF212 填、#003311 描邊；
    // 候選編號白字、#660000 描邊；候選字白字、#000066 描邊
    static constexpr COLORREF COL_FILL = RGB(0xEB, 0xF2, 0x12);        // #EBF212
    static constexpr COLORREF COL_OUTLINE = RGB(0x00, 0x33, 0x11);     // #003311
    static constexpr COLORREF COL_NUM_OUTLINE = RGB(0x66, 0x00, 0x00); // #660000
    static constexpr COLORREF COL_CAND_OUTLINE = RGB(0x00, 0x00, 0x66);// #000066
    static constexpr COLORREF COL_WHITE = RGB(255, 255, 255);
    static constexpr COLORREF COL_ENG_FILL = RGB(0xA6, 0xA6, 0xA6);    // 英文模式：灰填色
    static constexpr COLORREF COL_ENG_OUTLINE = RGB(0x33, 0x33, 0x33); // 英文模式：深灰描邊
    struct Canvas {
        int w, h; std::vector<uint32_t> px; // premultiplied BGRA
        Canvas(int w_, int h_) : w(w_), h(h_), px((size_t)w_ * h_, 0) {}
        void blend(int x, int y, COLORREF c, int alpha) {
            if (x < 0 || y < 0 || x >= w || y >= h || alpha <= 0) return;
            if (alpha > 255) alpha = 255;
            uint32_t d = px[(size_t)y * w + x];
            int inv = 255 - alpha;
            int b = GetBValue(c) * alpha / 255 + (int)(d & 0xFF) * inv / 255;
            int g = GetGValue(c) * alpha / 255 + (int)((d >> 8) & 0xFF) * inv / 255;
            int r = GetRValue(c) * alpha / 255 + (int)((d >> 16) & 0xFF) * inv / 255;
            int a = alpha + (int)((d >> 24) & 0xFF) * inv / 255;
            px[(size_t)y * w + x] = (uint32_t)b | ((uint32_t)g << 8) |
                                    ((uint32_t)r << 16) | ((uint32_t)a << 24);
        }
    };
    static HFONT makeFont() {
        return CreateFontW(-44, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
                           0, 0, ANTIALIASED_QUALITY, 0, L"Microsoft JhengHei");
    }
    static int textWidth(HDC dc, const std::wstring& s) {
        SIZE sz{}; GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &sz);
        return sz.cx;
    }
    // 以字形 alpha 遮罩合成：先膨脹遮罩畫描邊，再畫填色，邊緣乾淨無色鍵鋸齒
    static int drawSeg(Canvas& cv, HDC dc, int x, int baseline,
                       const std::wstring& s, COLORREF fill, COLORREF outline, int radius) {
        int tw = textWidth(dc, s);
        int mw = tw + radius * 2 + 4, mh = cv.h;
        std::vector<uint8_t> mask((size_t)mw * mh, 0);
        static const MAT2 mat2 = {{0,1},{0,0},{0,0},{0,1}};
        int penX = radius + 2;
        for (wchar_t ch : s) {
            GLYPHMETRICS gm{};
            DWORD size = GetGlyphOutlineW(dc, ch, GGO_GRAY8_BITMAP, &gm, 0, nullptr, &mat2);
            if (size != GDI_ERROR && size > 0 && gm.gmBlackBoxX > 0 && gm.gmBlackBoxY > 0) {
                std::vector<uint8_t> buf(size);
                GetGlyphOutlineW(dc, ch, GGO_GRAY8_BITMAP, &gm, size, buf.data(), &mat2);
                int pitch = ((int)gm.gmBlackBoxX + 3) & ~3;
                int gx = penX + gm.gmptGlyphOrigin.x;
                int gy = baseline - gm.gmptGlyphOrigin.y;
                for (int yy = 0; yy < (int)gm.gmBlackBoxY; yy++)
                    for (int xx = 0; xx < (int)gm.gmBlackBoxX; xx++) {
                        int v = buf[(size_t)yy * pitch + xx] * 255 / 64; // GRAY8: 0..64
                        int mx = gx + xx, my = gy + yy;
                        if (mx >= 0 && my >= 0 && mx < mw && my < mh) {
                            uint8_t& m = mask[(size_t)my * mw + mx];
                            if (v > m) m = (uint8_t)(v > 255 ? 255 : v);
                        }
                    }
            }
            penX += gm.gmCellIncX > 0 ? gm.gmCellIncX : tw / (int)(s.empty() ? 1 : s.size());
        }
        // 描邊：遮罩膨脹 radius
        for (int yy = 0; yy < mh; yy++)
            for (int xx = 0; xx < mw; xx++) {
                int best = 0;
                for (int dy = -radius; dy <= radius && best < 255; dy++)
                    for (int dx = -radius; dx <= radius; dx++) {
                        int sx = xx + dx, sy = yy + dy;
                        if (sx >= 0 && sy >= 0 && sx < mw && sy < mh)
                            if (mask[(size_t)sy * mw + sx] > best) best = mask[(size_t)sy * mw + sx];
                    }
                if (best) cv.blend(x - radius - 2 + xx, yy, outline, best);
            }
        // 填色
        for (int yy = 0; yy < mh; yy++)
            for (int xx = 0; xx < mw; xx++) {
                int v = mask[(size_t)yy * mw + xx];
                if (v) cv.blend(x - radius - 2 + xx, yy, fill, v);
            }
        return tw;
    }
    static void presentLayered(HWND hwnd, Canvas& cv, int x, int y) {
        HDC screen = GetDC(nullptr);
        HDC mem = CreateCompatibleDC(screen);
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = cv.w;
        bmi.bmiHeader.biHeight = -cv.h; // top-down
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bmp && bits) {
            memcpy(bits, cv.px.data(), cv.px.size() * 4);
            HGDIOBJ old = SelectObject(mem, bmp);
            POINT dst{x, y}, src{0, 0};
            SIZE sz{cv.w, cv.h};
            BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            UpdateLayeredWindow(hwnd, screen, &dst, &sz, mem, &src, 0, &bf, ULW_ALPHA);
            SelectObject(mem, old);
            DeleteObject(bmp);
        }
        DeleteDC(mem);
        ReleaseDC(nullptr, screen);
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    }
    std::wstring badgeChar() {
        if (mode_ == 1) return L"日";
        if (mode_ == 2) return L"簡";
        wchar_t buf[8] = L"澪"; // 預設澪，匯入 Liu 表自動填嘸（設定寫入）
        GetPrivateProfileStringW(L"Settings", L"BadgeChar", L"澪", buf, 8,
                                 (dllDir() + L"\\data\\config.ini").c_str());
        return buf[0] ? std::wstring(1, buf[0]) : std::wstring(L"澪");
    }
    // 標誌位置：存 data/config.ini 的 BadgeX/BadgeY，沒存過預設工作區左下角；
    // 一律夾在工作區內，解析度變了也不會跑到畫面外。每次 render 都讀，
    // 設定按「標誌位置重置」清掉後，計時器一秒內自動回預設。
    static RECT workArea() {
        RECT w{}; SystemParametersInfoW(SPI_GETWORKAREA, 0, &w, 0); return w;
    }
    static POINT clampBadgePos(int x, int y) {
        RECT work = workArea();
        if (x < work.left) x = work.left;
        if (y < work.top) y = work.top;
        if (x > work.right - 56) x = work.right - 56;
        if (y > work.bottom - 60) y = work.bottom - 60;
        return POINT{x, y};
    }
    POINT badgePos() {
        RECT work = workArea();
        if (dragging_ && badgeWnd_) { // 拖曳中以視窗實際位置為準，不被舊設定拉回
            RECT r{};
            if (GetWindowRect(badgeWnd_, &r)) return clampBadgePos(r.left, r.top);
        }
        std::wstring ini = dllDir() + L"\\data\\config.ini";
        wchar_t bx[32] = L"", by[32] = L"";
        GetPrivateProfileStringW(L"Settings", L"BadgeX", L"", bx, 32, ini.c_str());
        GetPrivateProfileStringW(L"Settings", L"BadgeY", L"", by, 32, ini.c_str());
        if (!bx[0] || !by[0]) return POINT{work.left, work.bottom - 60};
        wchar_t *ex = nullptr, *ey = nullptr;
        long x = wcstol(bx, &ex, 10), y = wcstol(by, &ey, 10);
        if (ex == bx || ey == by) return POINT{work.left, work.bottom - 60};
        return clampBadgePos((int)x, (int)y);
    }
    void saveBadgePos() {
        if (!badgeWnd_) return;
        RECT r{};
        if (!GetWindowRect(badgeWnd_, &r)) return;
        POINT p = clampBadgePos(r.left, r.top);
        CreateDirectoryW((dllDir() + L"\\data").c_str(), nullptr);
        std::wstring ini = dllDir() + L"\\data\\config.ini";
        WritePrivateProfileStringW(L"Settings", L"BadgeX",
                                   std::to_wstring(p.x).c_str(), ini.c_str());
        WritePrivateProfileStringW(L"Settings", L"BadgeY",
                                   std::to_wstring(p.y).c_str(), ini.c_str());
    }
    void moveBadgeTo(int x, int y) {
        POINT p = clampBadgePos(x, y);
        SetWindowPos(badgeWnd_, HWND_TOPMOST, p.x, p.y, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE);
        if (candWnd_ && IsWindowVisible(candWnd_)) renderCand(); // 候選字跟著走
    }
    void renderCand() {
        if (!candWnd_ || !activated_ || !focus_) return;
        HDC dc = CreateCompatibleDC(nullptr);
        HFONT font = makeFont();
        HGDIOBJ old = SelectObject(dc, font);
        std::wstring code = code_;
        for (auto& c : code) if (c >= L'a' && c <= L'z') c -= 32;
        // 先量實際內容寬，畫布只開需要的寬，靠右緣時才翻得過去
        int total = 4 + textWidth(dc, code) + 12;
        int start0 = page_ * 10;
        for (int i = 0; i < 10 && start0 + i < (int)candidates_.size(); i++) {
            total += textWidth(dc, std::to_wstring(i)) +
                     textWidth(dc, candidates_[start0 + i]) + 10;
            if (total > 940) break;
        }
        Canvas cv(total + 8 > 1000 ? 1000 : total + 8, 60);
        int x = 4;
        x += drawSeg(cv, dc, x, 48, code, COL_FILL, COL_OUTLINE, 3) + 12;
        int start = page_ * 10;
        for (int i = 0; i < 10 && start + i < (int)candidates_.size(); i++) {
            x += drawSeg(cv, dc, x, 48, std::to_wstring(i),
                         COL_WHITE, COL_NUM_OUTLINE, 2);
            x += drawSeg(cv, dc, x, 48, candidates_[start + i],
                         COL_WHITE, COL_CAND_OUTLINE, 3) + 10;
            if (x > 940) break;
        }
        SelectObject(dc, old); DeleteObject(font); DeleteDC(dc);
        // 候選字跟著標誌：預設放標誌右邊，超出工作區右緣改放左邊，再夾回工作區內
        RECT work = workArea();
        POINT bp = badgePos();
        int cx = bp.x + 56;
        if (cx + cv.w > work.right) cx = bp.x - cv.w;
        if (cx < work.left) cx = work.left;
        int cy = bp.y;
        if (cy < work.top) cy = work.top;
        if (cy > work.bottom - 60) cy = work.bottom - 60;
        presentLayered(candWnd_, cv, cx, cy);
    }
    static LRESULT CALLBACK candProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
        if (msg == WM_PAINT) { PAINTSTRUCT ps; BeginPaint(hwnd, &ps); EndPaint(hwnd, &ps); return 0; }
        return DefWindowProcW(hwnd, msg, w, l);
    }
    void showCand(TfEditCookie ec = 0) {
        (void)ec;
        if (!candWnd_) {
            static bool registered = false;
            if (!registered) {
                WNDCLASSW wc{}; wc.lpfnWndProc = candProc; wc.hInstance = g_hInst;
                wc.lpszClassName = L"MioImeCand";
                RegisterClassW(&wc); registered = true;
            }
            candWnd_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_TRANSPARENT,
                L"MioImeCand", L"", WS_POPUP, 0, 0, 1000, 60,
                nullptr, nullptr, g_hInst, nullptr);
            SetWindowLongPtrW(candWnd_, GWLP_USERDATA, (LONG_PTR)this);
        }
        renderCand();
    }
    void hideCand() { if (candWnd_) ShowWindow(candWnd_, SW_HIDE); }
    // 左下常駐標誌：中文模式螢光黃綠字＋深綠粗描邊，英文模式變暗灰色
    // （字不變，日文／簡體的英文狀態同理）；透明底，右鍵三項選單。
    // chinese_ 是每個程式實例各自的狀態，切換焦點時 showBadge 重繪，
    // 標誌自然反映前景程式的模式；計時器每秒重繪也保證同步。
    void renderBadge() {
        if (!badgeWnd_ || !activated_ || !focus_) return; // 已切走/失焦不重繪、不叫回
        Canvas cv(56, 60);
        HDC dc = CreateCompatibleDC(nullptr);
        HFONT font = makeFont();
        HGDIOBJ old = SelectObject(dc, font);
        std::wstring ch = badgeChar();
        int tw = textWidth(dc, ch);
        drawSeg(cv, dc, (56 - tw) / 2, 48, ch,
                chinese_ ? COL_FILL : COL_ENG_FILL,
                chinese_ ? COL_OUTLINE : COL_ENG_OUTLINE, 3);
        SelectObject(dc, old); DeleteObject(font); DeleteDC(dc);
        POINT bp = badgePos();
        presentLayered(badgeWnd_, cv, bp.x, bp.y);
    }
    static LRESULT CALLBACK badgeProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
        auto* self = (MioIME*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (msg == WM_PAINT) { PAINTSTRUCT ps; BeginPaint(hwnd, &ps); EndPaint(hwnd, &ps); return 0; }
        if (msg == WM_TIMER && self) { self->timerTick(); return 0; } // 標誌字更新＋前景檢查
        if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE; // 拖曳不搶焦點、不影響打字
        if (msg == WM_LBUTTONDOWN && self) {
            POINT pt; GetCursorPos(&pt);
            RECT r{}; GetWindowRect(hwnd, &r);
            self->dragging_ = true;
            self->dragOffX_ = pt.x - r.left;
            self->dragOffY_ = pt.y - r.top;
            SetCapture(hwnd);
            return 0;
        }
        if (msg == WM_MOUSEMOVE && self && self->dragging_ && (w & MK_LBUTTON)) {
            POINT pt; GetCursorPos(&pt);
            self->moveBadgeTo(pt.x - self->dragOffX_, pt.y - self->dragOffY_);
            return 0;
        }
        if (msg == WM_LBUTTONUP && self && self->dragging_) {
            self->dragging_ = false;
            self->saveBadgePos(); // 放開才存位置
            ReleaseCapture();
            return 0;
        }
        if (msg == WM_CAPTURECHANGED && self && self->dragging_) {
            self->dragging_ = false;
            self->saveBadgePos();
            return 0;
        }
        if ((msg == WM_RBUTTONUP || msg == WM_CONTEXTMENU) && self) {
            POINT pt;
            if (msg == WM_CONTEXTMENU && l != -1) { pt.x = GET_X_LPARAM(l); pt.y = GET_Y_LPARAM(l); }
            else GetCursorPos(&pt);
            HMENU menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING, 1, L"程式設定");
            AppendMenuW(menu, MF_STRING, 2, L"開啟設定目錄");
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, 3, L"說明");
            SetForegroundWindow(hwnd); // 選單需要前景才收得到點擊，關閉後焦點回原程式
            UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                      pt.x, pt.y, 0, hwnd, nullptr);
            DestroyMenu(menu);
            PostMessageW(hwnd, WM_NULL, 0, 0);
            std::wstring dir = dllDir();
            switch (cmd) {
            case 1:
                ShellExecuteW(nullptr, L"open", (dir + L"\\MioImeSetup.exe").c_str(),
                              nullptr, dir.c_str(), SW_SHOWNORMAL);
                break;
            case 2:
                ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                break;
            case 3:
                ShellExecuteW(nullptr, L"open", (dir + L"\\MioImeSetup.exe").c_str(),
                              L"/help", dir.c_str(), SW_SHOWNORMAL);
                break;
            }
            return 0;
        }
        return DefWindowProcW(hwnd, msg, w, l);
    }
    // 每秒檢查：只有「本程式在前景且 Mio輸入法啟用中」才顯示標誌。
    // 切到注音等其他輸入法、或切到別的程式時，其他程序的標誌實例
    // 也靠這裡隱藏，不會強制留在畫面上；切回來一秒內自動再出現。
    void timerTick() {
        if (!activated_ || !focus_) { hideCand(); hideBadge(); return; }
        HWND fg = GetForegroundWindow();
        DWORD pid = 0;
        if (fg) GetWindowThreadProcessId(fg, &pid);
        if (pid != GetCurrentProcessId()) { hideCand(); hideBadge(); return; }
        renderBadge();
    }
    void showBadge() {
        if (!activated_ || !focus_) return;
        if (!badgeWnd_) {
            static bool registered = false;
            if (!registered) {
                WNDCLASSW wc{}; wc.lpfnWndProc = badgeProc; wc.hInstance = g_hInst;
                wc.lpszClassName = L"MioImeBadge";
                wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32646)); // 提示可拖曳
                RegisterClassW(&wc); registered = true;
            }
            // 不加 WS_EX_TRANSPARENT：標誌要收得到右鍵（alpha 0 處自動穿透）；
            // NOACTIVATE 不搶焦點
            badgeWnd_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
                L"MioImeBadge", L"", WS_POPUP, 0, 0, 56, 60,
                nullptr, nullptr, g_hInst, nullptr);
            if (!badgeWnd_) return;
            SetWindowLongPtrW(badgeWnd_, GWLP_USERDATA, (LONG_PTR)this);
            SetTimer(badgeWnd_, 1, 1000, nullptr);
        }
        renderBadge();
    }
    void hideBadge() { if (badgeWnd_) ShowWindow(badgeWnd_, SW_HIDE); }
};

struct Factory : IClassFactory {
    LONG ref = 1;
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_IClassFactory) { *ppv = this; AddRef(); return S_OK; }
        *ppv = nullptr; return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref); }
    STDMETHODIMP_(ULONG) Release() override { LONG r = InterlockedDecrement(&ref); if (!r) delete this; return r; }
    STDMETHODIMP CreateInstance(IUnknown* outer, REFIID riid, void** ppv) override {
        if (outer) return CLASS_E_NOAGGREGATION;
        MioIME* ime = new MioIME();
        HRESULT hr = ime->QueryInterface(riid, ppv);
        ime->Release();
        return hr;
    }
    STDMETHODIMP LockServer(BOOL lock) override {
        if (lock) InterlockedIncrement(&g_ref); else InterlockedDecrement(&g_ref);
        return S_OK;
    }
};

extern "C" {
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { g_hInst = h; DisableThreadLibraryCalls(h); }
    return TRUE;
}
STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void** ppv) {
    if (rclsid != CLSID_MioIME) return CLASS_E_CLASSNOTAVAILABLE;
    Factory* f = new Factory();
    HRESULT hr = f->QueryInterface(riid, ppv);
    f->Release();
    return hr;
}
STDAPI DllCanUnloadNow() { return g_ref == 0 ? S_OK : S_FALSE; }

static bool regSet(HKEY root, const std::wstring& sub, const wchar_t* name, const std::wstring& val) {
    HKEY k; if (RegCreateKeyExW(root, sub.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr)) return false;
    LONG r = RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)val.c_str(), (DWORD)(val.size() + 1) * 2);
    RegCloseKey(k); return r == ERROR_SUCCESS;
}
static std::wstring guidStr(REFGUID g) {
    wchar_t buf[64]; StringFromGUID2(g, buf, 64); return buf;
}
STDAPI DllRegisterServer() {
    std::wstring clsid = guidStr(CLSID_MioIME);
    std::wstring base = L"CLSID\\" + clsid;
    if (!regSet(HKEY_CLASSES_ROOT, base, nullptr, L"Mio輸入法")) return SELFREG_E_CLASS;
    if (!regSet(HKEY_CLASSES_ROOT, base + L"\\InprocServer32", nullptr, dllPath())) return SELFREG_E_CLASS;
    regSet(HKEY_CLASSES_ROOT, base + L"\\InprocServer32", L"ThreadingModel", L"Apartment");
    ITfInputProcessorProfiles* prof = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfiles, (void**)&prof);
    if (FAILED(hr)) return hr;
    hr = prof->Register(CLSID_MioIME);
    if (SUCCEEDED(hr)) {
        std::wstring icon = dllPath();
        hr = prof->AddLanguageProfile(CLSID_MioIME, 0x0404, GUID_Profile,
                                      L"Mio輸入法", -1, icon.c_str(), (ULONG)icon.size(), 0);
        prof->EnableLanguageProfile(CLSID_MioIME, 0x0404, GUID_Profile, TRUE);
    }
    prof->Release();
    if (FAILED(hr)) return hr;
    ITfCategoryMgr* cat = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfCategoryMgr, (void**)&cat))) {
        cat->RegisterCategory(CLSID_MioIME, GUID_TFCAT_TIP_KEYBOARD, CLSID_MioIME);
        // Windows Store 新式程式只認有登記沉浸式支援的輸入法，
        // 沒登記語言列會變灰切不過去。工具鏈 msctf.h 沒有這兩個 GUID，
        // 手動定義，值出自 Windows SDK msctf.h（微軟文件 Predefined Category Values）。
        // GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT {13A016DF-560B-46CD-947A-4C3AF1E0E35D}
        static const GUID kImmersive = {0x13A016DF,0x560B,0x46CD,{0x94,0x7A,0x4C,0x3A,0xF1,0xE0,0xE3,0x5D}};
        // GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT {25504FB4-7BAB-4BC1-9C69-CF81890F0EF5}
        static const GUID kSystray = {0x25504FB4,0x7BAB,0x4BC1,{0x9C,0x69,0xCF,0x81,0x89,0x0F,0x0E,0xF5}};
        cat->RegisterCategory(CLSID_MioIME, kImmersive, CLSID_MioIME);
        cat->RegisterCategory(CLSID_MioIME, kSystray, CLSID_MioIME);
        cat->Release();
    }
    return S_OK;
}
STDAPI DllUnregisterServer() {
    ITfInputProcessorProfiles* prof = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfInputProcessorProfiles, (void**)&prof))) {
        prof->RemoveLanguageProfile(CLSID_MioIME, 0x0404, GUID_Profile);
        prof->Unregister(CLSID_MioIME);
        prof->Release();
    }
    ITfCategoryMgr* cat = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfCategoryMgr, (void**)&cat))) {
        cat->UnregisterCategory(CLSID_MioIME, GUID_TFCAT_TIP_KEYBOARD, CLSID_MioIME);
        static const GUID kImmersive = {0x13A016DF,0x560B,0x46CD,{0x94,0x7A,0x4C,0x3A,0xF1,0xE0,0xE3,0x5D}};
        static const GUID kSystray = {0x25504FB4,0x7BAB,0x4BC1,{0x9C,0x69,0xCF,0x81,0x89,0x0F,0x0E,0xF5}};
        cat->UnregisterCategory(CLSID_MioIME, kImmersive, CLSID_MioIME);
        cat->UnregisterCategory(CLSID_MioIME, kSystray, CLSID_MioIME);
        cat->Release();
    }
    RegDeleteTreeW(HKEY_CLASSES_ROOT, (L"CLSID\\" + guidStr(CLSID_MioIME)).c_str());
    return S_OK;
}
} // extern "C"
