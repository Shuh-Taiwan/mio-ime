#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>

// 字根表解析：三種格式
// (a) code<空白>cand1 cand2 ...   (b) code<TAB>word   (c) code,word
// ';' 或 '#' 開頭為註解。碼一律轉小寫。
struct Table {
    std::unordered_map<std::wstring, std::vector<std::wstring>> map;
    size_t codes = 0;
    bool empty() const { return map.empty(); }
    const std::vector<std::wstring>* find(const std::wstring& code) const {
        auto it = map.find(code);
        return it == map.end() ? nullptr : &it->second;
    }
    bool hasPrefix(const std::wstring& code) const {
        for (auto& kv : map)
            if (kv.first.size() > code.size() && kv.first.compare(0, code.size(), code) == 0)
                return true;
        return false;
    }
};

inline std::wstring trimW(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r')) a++;
    while (b > a && (s[b-1] == L' ' || s[b-1] == L'\t' || s[b-1] == L'\r')) b--;
    return s.substr(a, b - a);
}

inline void parseTableText(const std::wstring& text, Table& t) {
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find(L'\n', pos);
        std::wstring line = trimW(text.substr(pos, nl == std::wstring::npos ? std::wstring::npos : nl - pos));
        pos = (nl == std::wstring::npos) ? text.size() + 1 : nl + 1;
        if (line.empty() || line[0] == L';' || line[0] == L'#') continue;
        std::wstring code, rest;
        size_t tab = line.find(L'\t');
        size_t comma = line.find(L',');
        size_t space = line.find(L' ');
        // 碼本身可能含 ',' '.' 結尾（如假名碼 a, あ / a. ア、,,c）：
        // 優先 TAB，其次「碼<空白>候選」（碼可含 ,. 結尾），
        // 最後才是無空白的「碼,字詞」逗號分隔。
        if (tab != std::wstring::npos) { code = line.substr(0, tab); rest = line.substr(tab + 1); }
        else if (space != std::wstring::npos) { code = line.substr(0, space); rest = line.substr(space + 1); }
        else if (comma != std::wstring::npos && comma > 0) { code = line.substr(0, comma); rest = line.substr(comma + 1); }
        else continue;
        code = trimW(code); rest = trimW(rest);
        if (code.empty() || rest.empty()) continue;
        for (auto& c : code) if (c >= L'A' && c <= L'Z') c += 32;
        auto& vec = t.map[code];
        // rest 以空白切候選（TAB/逗號格式通常單一字詞，含空白的片語靠 \s 跳脫，還原之）
        size_t p = 0;
        while (p <= rest.size()) {
            size_t sp = rest.find(L' ', p);
            std::wstring w = trimW(rest.substr(p, sp == std::wstring::npos ? std::wstring::npos : sp - p));
            p = (sp == std::wstring::npos) ? rest.size() + 1 : sp + 1;
            if (w.empty()) continue;
            // 還原 \s 空白、\n 換行跳脫
            std::wstring out;
            for (size_t i = 0; i < w.size(); i++) {
                if (w[i] == L'\\' && i + 1 < w.size() && (w[i+1] == L's' || w[i+1] == L'n')) {
                    out += (w[i+1] == L's' ? L' ' : L'\n'); i++;
                } else out += w[i];
            }
            if (std::find(vec.begin(), vec.end(), out) == vec.end()) vec.push_back(out);
        }
    }
    t.codes = t.map.size();
}

// 三表切換碼：,,t 主表、,,j 日文、,,c 簡體，打碼+空白生效
inline int modeForSwitchCode(const std::wstring& code) {
    if (code == L",,t") return 0;
    if (code == L",,j") return 1;
    if (code == L",,c") return 2;
    return -1;
}
// code 是否為切換碼的前綴（含完整切換碼），攔鍵判斷用，確保 ,,j 的 j 不被放行
inline bool isSwitchCodePrefix(const std::wstring& code) {
    if (code.empty() || code.size() > 3) return false;
    const wchar_t* codes[3] = {L",,t", L",,j", L",,c"};
    for (auto* c : codes)
        if (std::wstring(c).compare(0, code.size(), code) == 0) return true;
    return false;
}
