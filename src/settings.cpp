#include "settings.h"
#include "native_utils.h"

#include <shlobj.h>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace cg {

namespace {

constexpr wchar_t kRunKeyPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValueName[] = L"ClipboardGuard";
constexpr size_t kMaxHistoryItems = 100;

std::wstring GetAppDataDir() {
    wchar_t path[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, path))) {
        return std::wstring(path) + L"\\ClipboardGuard";
    }
    return L".";
}

std::wstring GetSettingsFilePath() {
    return GetAppDataDir() + L"\\settings.json";
}

std::wstring GetHistoryFilePath() {
    return GetAppDataDir() + L"\\history.json";
}

bool ReadUtf8File(const std::wstring& path, std::string& outContent) {
    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(hFile, &size) || size.QuadPart < 0 || size.QuadPart > 4 * 1024 * 1024) {
        CloseHandle(hFile);
        return false;
    }

    outContent.resize(static_cast<size_t>(size.QuadPart));
    DWORD readBytes = 0;
    BOOL ok = (size.QuadPart == 0) ? TRUE : ReadFile(hFile, outContent.data(), static_cast<DWORD>(size.QuadPart), &readBytes, nullptr);
    CloseHandle(hFile);
    if (!ok) return false;
    outContent.resize(readBytes);

    // 跳过可能存在的 UTF-8 BOM
    if (outContent.size() >= 3 &&
        static_cast<unsigned char>(outContent[0]) == 0xEF &&
        static_cast<unsigned char>(outContent[1]) == 0xBB &&
        static_cast<unsigned char>(outContent[2]) == 0xBF) {
        outContent.erase(0, 3);
    }
    return true;
}

bool WriteUtf8File(const std::wstring& path, const std::string& content) {
    CreateDirectoryW(GetAppDataDir().c_str(), nullptr);
    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return false;

    DWORD written = 0;
    BOOL ok = content.empty() ? TRUE : WriteFile(hFile, content.data(), static_cast<DWORD>(content.size()), &written, nullptr);
    CloseHandle(hFile);
    return ok != FALSE;
}

std::string JsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '\"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

class MiniJsonParser {
public:
    explicit MiniJsonParser(const std::string& src) : s_(src) {}

    void SkipWs() {
        while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\r' || s_[pos_] == '\n')) {
            ++pos_;
        }
    }

    bool Consume(char c) {
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }

    char Peek() {
        SkipWs();
        return pos_ < s_.size() ? s_[pos_] : '\0';
    }

    bool ParseString(std::string& out) {
        if (!Consume('\"')) return false;
        out.clear();
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '\"') return true;
            if (c == '\\' && pos_ < s_.size()) {
                char esc = s_[pos_++];
                switch (esc) {
                    case '\"': out.push_back('\"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u':
                        if (pos_ + 4 <= s_.size()) {
                            unsigned int code = static_cast<unsigned int>(std::strtoul(s_.substr(pos_, 4).c_str(), nullptr, 16));
                            pos_ += 4;
                            wchar_t wc = static_cast<wchar_t>(code);
                            out += WideToUtf8(std::wstring(1, wc));
                        }
                        break;
                    default:
                        out.push_back(esc);
                        break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool ParseBool(bool& out) {
        SkipWs();
        if (s_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            out = true;
            return true;
        }
        if (s_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            out = false;
            return true;
        }
        return false;
    }

    bool ParseDouble(double& out) {
        SkipWs();
        if (pos_ >= s_.size()) return false;
        const char* start = s_.c_str() + pos_;
        char* end = nullptr;
        out = std::strtod(start, &end);
        if (end == start) return false;
        pos_ = static_cast<size_t>(end - s_.c_str());
        return true;
    }

    void SkipValue() {
        char ch = Peek();
        if (ch == '\"') {
            std::string dummy;
            ParseString(dummy);
        } else if (ch == '{') {
            Consume('{');
            if (!Consume('}')) {
                do {
                    std::string k;
                    if (!ParseString(k)) break;
                    if (!Consume(':')) break;
                    SkipValue();
                } while (Consume(','));
                Consume('}');
            }
        } else if (ch == '[') {
            Consume('[');
            if (!Consume(']')) {
                do {
                    SkipValue();
                } while (Consume(','));
                Consume(']');
            }
        } else {
            while (pos_ < s_.size() && s_[pos_] != ',' && s_[pos_] != '}' && s_[pos_] != ']' &&
                   s_[pos_] != ' ' && s_[pos_] != '\r' && s_[pos_] != '\n' && s_[pos_] != '\t') {
                ++pos_;
            }
        }
    }

private:
    const std::string& s_;
    size_t pos_ = 0;
};

} // namespace

std::wstring GuardSettings::NormalizeProcessName(const std::wstring& raw) {
    std::wstring trimmed = TrimWide(raw);
    while (!trimmed.empty() && trimmed.front() == L'"') trimmed.erase(trimmed.begin());
    while (!trimmed.empty() && trimmed.back() == L'"') trimmed.pop_back();
    std::wstring file = GetFileNameFromPath(trimmed);
    if (file.empty()) return {};
    if (!EndsWithIgnoreCase(file, L".exe")) {
        file += L".exe";
    }
    return file;
}

void GuardSettings::Normalize() {
    baseTimeoutSeconds = std::clamp(baseTimeoutSeconds, 2, 30);
    maxGraceSeconds = std::clamp(maxGraceSeconds, 3, 60);
    if (maxGraceSeconds < baseTimeoutSeconds) {
        maxGraceSeconds = baseTimeoutSeconds;
    }
    if (totalRecoveredCount < 0) {
        totalRecoveredCount = 0;
    }

    struct CaseLess {
        bool operator()(const std::wstring& a, const std::wstring& b) const {
            return _wcsicmp(a.c_str(), b.c_str()) < 0;
        }
    };

    std::map<std::wstring, ProcessRuleItem, CaseLess> dedup;
    for (const auto& item : customRules) {
        std::wstring norm = NormalizeProcessName(item.processName);
        if (norm.empty()) continue;
        std::wstring key = StripExeExtension(norm);
        dedup[key] = ProcessRuleItem{norm, item.kind};
    }

    customRules.clear();
    customRules.reserve(dedup.size());
    for (auto& [k, v] : dedup) {
        customRules.push_back(std::move(v));
    }
}

namespace settings_store {

GuardSettings LoadSettings(bool& outIsFirstRun) {
    std::wstring filePath = GetSettingsFilePath();
    std::string json;
    if (!ReadUtf8File(filePath, json)) {
        outIsFirstRun = true;
        GuardSettings initial;
        initial.Normalize();
        SaveSettings(initial);
        return initial;
    }

    outIsFirstRun = false;
    GuardSettings settings;
    MiniJsonParser parser(json);
    if (parser.Consume('{') && !parser.Consume('}')) {
        do {
            std::string key;
            if (!parser.ParseString(key) || !parser.Consume(':')) break;

            if (key == "GuardEnabled") {
                bool b = true;
                if (parser.ParseBool(b)) settings.guardEnabled = b;
                else parser.SkipValue();
            } else if (key == "UniversalBackgroundGuard") {
                bool b = true;
                if (parser.ParseBool(b)) settings.universalBackgroundGuard = b;
                else parser.SkipValue();
            } else if (key == "BaseTimeoutSeconds") {
                double d = 3;
                if (parser.ParseDouble(d)) settings.baseTimeoutSeconds = static_cast<int>(d);
                else parser.SkipValue();
            } else if (key == "MaxGraceSeconds") {
                double d = 10;
                if (parser.ParseDouble(d)) settings.maxGraceSeconds = static_cast<int>(d);
                else parser.SkipValue();
            } else if (key == "TotalRecoveredCount") {
                double d = 0;
                if (parser.ParseDouble(d)) settings.totalRecoveredCount = static_cast<int>(d);
                else parser.SkipValue();
            } else if (key == "CustomRules") {
                if (parser.Consume('[') && !parser.Consume(']')) {
                    do {
                        if (!parser.Consume('{')) {
                            parser.SkipValue();
                            continue;
                        }
                        ProcessRuleItem item;
                        if (!parser.Consume('}')) {
                            do {
                                std::string rk;
                                if (!parser.ParseString(rk) || !parser.Consume(':')) break;
                                if (rk == "ProcessName") {
                                    std::string v;
                                    if (parser.ParseString(v)) item.processName = Utf8ToWide(v);
                                    else parser.SkipValue();
                                } else if (rk == "Kind") {
                                    double kv = 0;
                                    if (parser.ParseDouble(kv)) {
                                        item.kind = (static_cast<int>(kv) == 1)
                                            ? CustomRuleKind::Exclude
                                            : CustomRuleKind::AutoRecover;
                                    } else {
                                        parser.SkipValue();
                                    }
                                } else {
                                    parser.SkipValue();
                                }
                            } while (parser.Consume(','));
                            parser.Consume('}');
                        }
                        if (!item.processName.empty()) {
                            settings.customRules.push_back(std::move(item));
                        }
                    } while (parser.Consume(','));
                    parser.Consume(']');
                } else {
                    parser.SkipValue();
                }
            } else {
                parser.SkipValue();
            }
        } while (parser.Consume(','));
        parser.Consume('}');
    }

    settings.Normalize();
    return settings;
}

void SaveSettings(const GuardSettings& input) {
    GuardSettings s = input;
    s.Normalize();

    std::string out;
    out.reserve(512);
    out += "{\n";
    out += "  \"GuardEnabled\": " + std::string(s.guardEnabled ? "true" : "false") + ",\n";
    out += "  \"UniversalBackgroundGuard\": " + std::string(s.universalBackgroundGuard ? "true" : "false") + ",\n";
    out += "  \"BaseTimeoutSeconds\": " + std::to_string(s.baseTimeoutSeconds) + ",\n";
    out += "  \"MaxGraceSeconds\": " + std::to_string(s.maxGraceSeconds) + ",\n";
    out += "  \"TotalRecoveredCount\": " + std::to_string(s.totalRecoveredCount) + ",\n";
    out += "  \"CustomRules\": [";
    if (!s.customRules.empty()) {
        out += "\n";
        for (size_t i = 0; i < s.customRules.size(); ++i) {
            const auto& r = s.customRules[i];
            out += "    {\n";
            out += "      \"ProcessName\": \"" + JsonEscape(WideToUtf8(r.processName)) + "\",\n";
            out += "      \"Kind\": " + std::to_string(static_cast<int>(r.kind)) + "\n";
            out += (i + 1 < s.customRules.size()) ? "    },\n" : "    }\n";
        }
        out += "  ";
    }
    out += "]\n}\n";

    WriteUtf8File(GetSettingsFilePath(), out);
}

std::vector<RecoveryRecord> LoadHistory() {
    std::vector<RecoveryRecord> records;
    std::string json;
    if (!ReadUtf8File(GetHistoryFilePath(), json)) {
        return records;
    }

    MiniJsonParser parser(json);
    if (parser.Consume('[') && !parser.Consume(']')) {
        do {
            if (!parser.Consume('{')) {
                parser.SkipValue();
                continue;
            }
            RecoveryRecord rec;
            if (!parser.Consume('}')) {
                do {
                    std::string k;
                    if (!parser.ParseString(k) || !parser.Consume(':')) break;
                    if (k == "Timestamp") {
                        std::string v;
                        if (parser.ParseString(v)) rec.timestamp = Utf8ToWide(v);
                        else parser.SkipValue();
                    } else if (k == "ProcessName") {
                        std::string v;
                        if (parser.ParseString(v)) rec.processName = Utf8ToWide(v);
                        else parser.SkipValue();
                    } else if (k == "HeldSeconds") {
                        double d = 0.0;
                        if (parser.ParseDouble(d)) rec.heldSeconds = d;
                        else parser.SkipValue();
                    } else if (k == "Result") {
                        std::string v;
                        if (parser.ParseString(v)) rec.result = Utf8ToWide(v);
                        else parser.SkipValue();
                    } else {
                        parser.SkipValue();
                    }
                } while (parser.Consume(','));
                parser.Consume('}');
            }
            if (!rec.processName.empty()) {
                records.push_back(std::move(rec));
            }
            if (records.size() >= kMaxHistoryItems) break;
        } while (parser.Consume(','));
        parser.Consume(']');
    }
    return records;
}

void SaveHistory(const std::vector<RecoveryRecord>& records) {
    size_t count = std::min(records.size(), kMaxHistoryItems);
    std::string out = "[";
    if (count > 0) {
        out += "\n";
        for (size_t i = 0; i < count; ++i) {
            const auto& rec = records[i];
            char secBuf[32];
            std::snprintf(secBuf, sizeof(secBuf), "%.1f", rec.heldSeconds);
            out += "  {\n";
            out += "    \"Timestamp\": \"" + JsonEscape(WideToUtf8(rec.timestamp)) + "\",\n";
            out += "    \"ProcessName\": \"" + JsonEscape(WideToUtf8(rec.processName)) + "\",\n";
            out += "    \"HeldSeconds\": " + std::string(secBuf) + ",\n";
            out += "    \"Result\": \"" + JsonEscape(WideToUtf8(rec.result)) + "\"\n";
            out += (i + 1 < count) ? "  },\n" : "  }\n";
        }
    }
    out += "]\n";
    WriteUtf8File(GetHistoryFilePath(), out);
}

} // namespace settings_store

namespace startup_manager {

bool IsAutoStartEnabled() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return false;
    }

    wchar_t value[2048]{};
    DWORD type = 0;
    DWORD cbData = sizeof(value);
    LSTATUS st = RegQueryValueExW(hKey, kRunValueName, nullptr, &type, reinterpret_cast<LPBYTE>(value), &cbData);
    RegCloseKey(hKey);
    if (st != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) {
        return false;
    }

    std::wstring currentVal(value);
    std::wstring exePath = native::GetCurrentExePath();
    if (exePath.empty()) return !currentVal.empty();
    return ContainsIgnoreCase(currentVal, exePath);
}

bool SetAutoStart(bool enable) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }

    LSTATUS st = ERROR_SUCCESS;
    if (enable) {
        std::wstring exePath = native::GetCurrentExePath();
        if (exePath.empty()) {
            RegCloseKey(hKey);
            return false;
        }
        std::wstring cmd = L"\"" + exePath + L"\" --silent";
        st = RegSetValueExW(
            hKey,
            kRunValueName,
            0,
            REG_SZ,
            reinterpret_cast<const BYTE*>(cmd.c_str()),
            static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        st = RegDeleteValueW(hKey, kRunValueName);
        if (st == ERROR_FILE_NOT_FOUND) st = ERROR_SUCCESS;
    }

    RegCloseKey(hKey);
    return st == ERROR_SUCCESS;
}

std::wstring TryGetRegisteredStartupArguments(const std::wstring& exePath) {
    if (exePath.empty()) return {};
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return {};
    }

    std::wstring foundArgs;
    for (DWORD idx = 0;; ++idx) {
        wchar_t valName[256]{};
        DWORD nameLen = static_cast<DWORD>(std::size(valName));
        wchar_t data[2048]{};
        DWORD dataBytes = sizeof(data);
        DWORD type = 0;
        LSTATUS st = RegEnumValueW(hKey, idx, valName, &nameLen, nullptr, &type, reinterpret_cast<LPBYTE>(data), &dataBytes);
        if (st == ERROR_NO_MORE_ITEMS) break;
        if (st == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ)) {
            std::wstring rawCmd(data);
            if (ContainsIgnoreCase(rawCmd, exePath)) {
                foundArgs = native::ExtractArgumentsFromCommandLine(rawCmd, exePath);
                break;
            }
        }
    }

    RegCloseKey(hKey);
    return foundArgs;
}

} // namespace startup_manager

} // namespace cg
