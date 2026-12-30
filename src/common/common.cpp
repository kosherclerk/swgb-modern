#include "common.h"
#include <stdarg.h>
#include <stdlib.h>
#include <errno.h>
#include <math.h>
#include <algorithm>
#include <vector>
#if __has_include("swgbm_version.h")
#include "swgbm_version.h"         // from build.sh
#else
#define SWGBM_VERSION "without a version"
#endif

namespace swgbm {

const char* Version() { return SWGBM_VERSION; }

const std::wstring& GameDir() {
    static std::wstring dir = [] {
        wchar_t buf[MAX_PATH * 2];
        DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
        std::wstring s(buf, n);
        size_t p = s.find_last_of(L"\\/");
        return p == std::wstring::npos ? std::wstring(L".") : s.substr(0, p);
    }();
    return dir;
}

std::wstring ConfigPath() { return GameDir() + L"\\SWGBModern.ini"; }

static std::wstring Widen(const char* s) {
    wchar_t buf[512];
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, buf, 512);
    return n > 0 ? std::wstring(buf) : std::wstring();
}

// The settings file is UTF-8, but Windows reads it as text in its own code
// page, which spoils every letter outside ASCII. Turns that back; other text stays.
static void FromUtf8(wchar_t (&text)[512]) {
    char raw[512 * 3];
    wchar_t right[512];
    BOOL lost = FALSE;
    const bool same = GetACP() == CP_UTF8;
    if (!same && WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, text, -1, raw, sizeof(raw), nullptr, &lost) > 0 && !lost &&
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, raw, -1, right, 512) > 0)
        wcscpy(text, right);
}

// [General] Use=picture: the mod only puts the picture on the screen, and the game plays as it
// did without the mod. These settings then count as off, whatever the file says, so the player's
// own choices are still there afterwards. Fixes for crashes and for games out of sync stay.
static const char* OffForPicture(const char* section, const char* key) {
    static const struct { const char *section, *key, *value; } off[] = {
        {"Enhancements", "HDText", "0"}, {"Enhancements", "SmoothFog", "0"}, {"Zoom", "Enabled", "0"}, {"Audio", "Enabled", "0"},
        {"Fixes", "Widescreen", "0"}, {"Fixes", "GameFPS", "0"}, {"Fixes", "SmoothScroll", "0"}, {"Fixes", "IsolateVolume", "0"},
        {"Fixes", "PauseOnFocusLoss", "0"}, {"Fixes", "AutoSaveMinutes", "0"}, {"Fixes", "SaveBackups", "0"},
        {"Fixes", "FastTurns", "0"}, {"Fixes", "FastBattleStart", "0"}, {"Fixes", "FastNetworkCheck", "0"},
        {"Fixes", "LargeBattles", "0"}};
    for (auto& o : off) if (!_stricmp(o.section, section) && !_stricmp(o.key, key)) return o.value;
    return nullptr;
}

bool PictureOnly() {
    static const bool only = CfgStr("General", "Use", "everything") == "picture";
    return only;
}

// "value ; comment". Names of folders may have both signs in them, so in a path only one with
// spaces around it begins a comment. The launcher's IniFile does the same; tools/test/settings.txt has the cases.
static void CutComment(std::wstring& w) {
    for (size_t i = 0; i < w.size(); i++) {
        if (w[i] != L';' && w[i] != L'#') continue;
        auto space = [&](size_t at) { return at >= w.size() || w[at] == L' ' || w[at] == L'\t'; };       // or the end
        if (w.find_first_of(L"\\/") < i && !(space(i - 1) && space(i + 1))) continue;
        w.resize(i);
        return;
    }
}

// Each one is said once, however often it is read.
static void Invalid(const char* section, const char* key, const std::string& value, const std::string& used) {
    static SRWLOCK lock = SRWLOCK_INIT;
    static std::vector<std::string> said;
    const std::string line = std::string("[") + section + "] " + key + "=" + value;
    AcquireSRWLockExclusive(&lock);
    const bool again = std::find(said.begin(), said.end(), line) != said.end();
    if (!again) said.push_back(line);
    ReleaseSRWLockExclusive(&lock);
    if (!again) LOG("setting not valid: %s, using %s", line.c_str(), used.c_str());
}

std::string CfgStr(const char* section, const char* key, const char* def) {
    if (const char* off = OffForPicture(section, key)) if (PictureOnly()) return off;
    wchar_t buf[512];
    GetPrivateProfileStringW(Widen(section).c_str(), Widen(key).c_str(), Widen(def).c_str(), buf, 512,
                             ConfigPath().c_str());
    FromUtf8(buf);
    std::wstring w(buf);
    CutComment(w);
    while (!w.empty() && (w.back() == L' ' || w.back() == L'\t')) w.pop_back();
    char out[512 * 3];   // UTF-8 needs up to three bytes per character
    return WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, out, sizeof(out), nullptr, nullptr) > 0 ? out : "";
}

int CfgInt(const char* section, const char* key, int def) {
    std::string s = CfgStr(section, key, "");
    if (s.empty()) return def;
    char* end;
    errno = 0;
    const long v = strtol(s.c_str(), &end, 10);
    if (!*end && !errno) return v;
    Invalid(section, key, s, std::to_string(def));
    return def;
}

float CfgFloat(const char* section, const char* key, float def) {
    std::string s = CfgStr(section, key, "");
    if (s.empty()) return def;
    char* end;
    const float v = strtof(s.c_str(), &end);
    if (!*end && isfinite(v)) return v;
    Invalid(section, key, s, std::to_string(def));
    return def;
}

bool CfgBool(const char* section, const char* key, bool def) {
    std::string s = CfgStr(section, key, "");
    if (s.empty()) return def;
    if (strchr("1tTyY", s[0]) || !_stricmp(s.c_str(), "on")) return true;
    if (strchr("0fFnN", s[0]) || !_stricmp(s.c_str(), "off")) return false;
    Invalid(section, key, s, def ? "1" : "0");
    return def;
}

std::string CfgWord(const char* section, const char* key, std::initializer_list<const char*> words) {
    const std::string s = CfgStr(section, key, "");
    if (s.empty()) return *words.begin();
    for (const char* w : words) if (!_stricmp(s.c_str(), w)) return w;
    Invalid(section, key, s, *words.begin());
    return *words.begin();
}

const std::wstring& LogDir() {
    static std::wstring dir = [] {
        const std::wstring own = GameDir() + L"\\SWGBModern";
        std::wstring d = Widen(CfgStr("Debug", "LogFolder", "").c_str());     // a copy of the game logs beside the original
        if (d.empty() || GetFileAttributesW(d.c_str()) == INVALID_FILE_ATTRIBUTES) {
            CreateDirectoryW(own.c_str(), nullptr);
            d = own + L"\\logs";
            CreateDirectoryW(d.c_str(), nullptr);
        }
        return d;
    }();
    return dir;
}

Shortcut CfgShortcut(const char* section, const char* key, const char* def) {
    std::string s;
    for (char c : CfgStr(section, key, def)) s += (char)tolower((unsigned char)c);
    Shortcut r;
    r.ctrl = s.contains("ctrl+"); r.shift = s.contains("shift+"); r.alt = s.contains("alt+");
    const std::string k = s.substr(s.rfind('+') == std::string::npos ? 0 : s.rfind('+') + 1);
    static const struct { const char* name; UINT vk; } names[] = {
        {"plus", VK_OEM_PLUS}, {"minus", VK_OEM_MINUS}, {"backspace", VK_BACK}, {"printscreen", VK_SNAPSHOT}, {"prtsc", VK_SNAPSHOT},
        {"pause", VK_PAUSE}, {"scrolllock", VK_SCROLL}, {"insert", VK_INSERT}, {"delete", VK_DELETE}, {"home", VK_HOME}, {"end", VK_END},
        {"pageup", VK_PRIOR}, {"pagedown", VK_NEXT}};
    for (auto& n : names) if (k == n.name) r.vk = n.vk;
    if (k.size() >= 2 && k[0] == 'f' && isdigit((unsigned char)k[1])) { int n = atoi(k.c_str() + 1); if (n >= 1 && n <= 24) r.vk = VK_F1 + n - 1; }
    if (k.size() == 1 && isalnum((unsigned char)k[0])) r.vk = (UINT)toupper((unsigned char)k[0]);
    return r;
}

static CRITICAL_SECTION g_logLock;
static HANDLE g_log = nullptr;
static int g_logState = -1; // -1 unknown, 0 off, 1 on

bool LogEnabled() {
    if (g_logState < 0) {
        g_logState = 0;                // a value that is not valid would ask here again
        g_logState = CfgBool("Debug", "Log", false) ? 1 : 0;
        if (g_logState) {
            InitializeCriticalSection(&g_logLock);
            std::wstring p = LogDir() + L"\\SWGBModern.log";
            // ddraw.dll starts a fresh log; dsound.dll appends.
            wchar_t self[MAX_PATH] = L"";
            HMODULE hm = nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCWSTR)&LogEnabled, &hm);
            GetModuleFileNameW(hm, self, MAX_PATH);
            if (wcsstr(_wcslwr(self), L"ddraw.dll")) {
                // the log before stays: often the next start is what replaces the interesting one
                MoveFileExW(p.c_str(), (LogDir() + L"\\SWGBModern.previous.log").c_str(), MOVEFILE_REPLACE_EXISTING);
                const HANDLE t = CreateFileW(p.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (t != INVALID_HANDLE_VALUE) CloseHandle(t);
            }
            // With the right to append and nothing else, Windows itself puts each write at the end.
            // The C library's "a" looks for the end first: both DLLs at once wrote over each other.
            g_log = CreateFileW(p.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (g_log == INVALID_HANDLE_VALUE) { g_log = nullptr; g_logState = 0; }
        }
    }
    return g_logState == 1;
}

void Log(const char* fmt, ...) {
    if (!g_log) return;
    Locked hold(g_logLock);
    static char line[1 << 16];         // no allocation: this also reports that the memory is full
    int n = snprintf(line, sizeof(line), "[%8lu] ", GetTickCount());
    va_list ap;
    va_start(ap, fmt);
    n += std::max(0, vsnprintf(line + n, sizeof(line) - n - 2, fmt, ap));
    va_end(ap);
    n = std::min<int>(n, sizeof(line) - 3);
    line[n++] = '\r'; line[n++] = '\n';
    DWORD done;
    WriteFile(g_log, line, n, &done, nullptr);
}

GameExe DetectExe() {
    static GameExe cached = [] {
        auto base = (const uint8_t*)GetModuleHandleW(nullptr);
        auto dos = (const IMAGE_DOS_HEADER*)base;
        auto nt = (const IMAGE_NT_HEADERS32*)(base + dos->e_lfanew);
        DWORD ts = nt->FileHeader.TimeDateStamp;
        DWORD soi = nt->OptionalHeader.SizeOfImage;
        DWORD ep = nt->OptionalHeader.AddressOfEntryPoint;
        if (ts == 0x3cf57142 && soi == 0x3b1000 && ep == 0x236601) return GameExe::CloneCampaigns;
        if (ts == 0x3c03fd69 && soi == 0x3af000 && ep == 0x232881) return GameExe::BaseGame;
        // Steam: the same programs with one more section, which starts where they end
        // and restores their code when the program starts.
        auto last = IMAGE_FIRST_SECTION(nt) + nt->FileHeader.NumberOfSections - 1;
        if (memcmp(last->Name, ".bind", 6) == 0) {
            if (ts == 0x3cf57142 && last->VirtualAddress == 0x3b1000) return GameExe::CloneCampaigns;
            if (ts == 0x3c03fd69 && last->VirtualAddress == 0x3af000) return GameExe::BaseGame;
        }
        // Expanding Fronts: battlegrounds_x2.exe is the CC 1.1 image (same link
        // timestamp) with an extra ".patch" section that loads efpatch.dll.
        // GameRanger users rename it to battlegrounds_x1.exe, so don't rely on
        // the file name.
        std::wstring efpatch = GameDir() + L"\\efpatch.dll";
        bool hasEfPatch = GetFileAttributesW(efpatch.c_str()) != INVALID_FILE_ATTRIBUTES;
        auto sec = IMAGE_FIRST_SECTION(nt);
        bool hasPatchSection = false;
        for (int i = 0; i < nt->FileHeader.NumberOfSections; i++)
            if (memcmp(sec[i].Name, ".patch", 6) == 0) hasPatchSection = true;
        if (ts == 0x3cf57142 && (hasPatchSection || (soi != 0x3b1000 && hasEfPatch))) return GameExe::ExpandingFronts;
        return GameExe::Unknown;
    }();
    return cached;
}

const char* ExeName(GameExe e) {
    switch (e) {
    case GameExe::BaseGame: return "Galactic Battlegrounds";
    case GameExe::CloneCampaigns: return "Clone Campaigns";
    case GameExe::ExpandingFronts: return "Expanding Fronts";
    default: return "Unknown";
    }
}

} // namespace swgbm

// The C++ library decodes the names of uncaught exceptions for a message on the console.
// There is none here, and the decoder adds 160 KB to each DLL: this takes its place.
extern "C" char* __cxa_demangle(const char*, char*, size_t*, int* status) {
    if (status) *status = -1;       // "no memory": the name is shown as it is
    return nullptr;
}
