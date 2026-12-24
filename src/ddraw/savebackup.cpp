// Keeps the old version of a saved game before the game overwrites it
// ([Fixes] SaveBackups: how many of each). The launcher puts them back.
//
// The game writes a save with its C library, which opens the file with CreateFileA
// and asks for an empty file: at that moment the old one is still there. Kept as
// SWGBModern\save backups\<name> (<when it was saved>).<ending>, those of
// multiplayer games in Multi. Autosaves replace each other on purpose and
// recordings are no saves: both are left out.
#include "savebackup.h"
#include "hook.h"
#include <algorithm>
#include <vector>

namespace swgbm { namespace SaveBackup {
namespace {

decltype(&CreateFileA) oCreateFileA = nullptr;
size_t g_keep = 5;

std::wstring Lower(std::wstring s) { for (auto& c : s) c = towlower(c); return s; }

void Keep(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA was;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &was) || (was.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !was.nFileSizeLow) return;
    const size_t slash = path.find_last_of(L"\\/"), dot = path.rfind(L'.');
    const std::wstring name = path.substr(slash + 1, dot - slash - 1), ending = path.substr(dot);
    std::wstring folder = GameDir() + L"\\SWGBModern";
    CreateDirectoryW(folder.c_str(), nullptr);
    CreateDirectoryW((folder += L"\\save backups").c_str(), nullptr);
    if (Lower(path).find(L"\\multi\\") != std::wstring::npos) CreateDirectoryW((folder += L"\\Multi").c_str(), nullptr);
    folder += L"\\";
    SYSTEMTIME utc, t;
    FileTimeToSystemTime(&was.ftLastWriteTime, &utc);
    SystemTimeToTzSpecificLocalTime(nullptr, &utc, &t);
    wchar_t when[40];
    swprintf(when, 40, L" (%04d-%02d-%02d %02d.%02d.%02d)", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    const std::wstring copy = folder + name + when + ending;
    if (!CopyFileW(path.c_str(), copy.c_str(), FALSE)) { LOG("save backup: failed, error %lu", GetLastError()); return; }
    LOG("save backup: kept the version of%ls", when);
    // the oldest go; the time in the name sorts them. Another save may be called "name (2)": only the same length counts
    std::vector<std::wstring> all;
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW((folder + name + L" (*)" + ending).c_str(), &f);
    if (h == INVALID_HANDLE_VALUE) return;
    do if (wcslen(f.cFileName) == copy.size() - folder.size()) all.push_back(f.cFileName); while (FindNextFileW(h, &f));
    FindClose(h);
    std::sort(all.begin(), all.end());
    for (size_t i = 0; i + g_keep < all.size(); i++) DeleteFileW((folder + all[i]).c_str());
}

HANDLE WINAPI H_CreateFileA(LPCSTR file, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD how, DWORD flags, HANDLE like) {
    if (file && (access & GENERIC_WRITE) && (how == CREATE_ALWAYS || how == TRUNCATE_EXISTING)) {
        const DWORD error = GetLastError();
        wchar_t full[MAX_PATH], wide[MAX_PATH];
        if (MultiByteToWideChar(CP_ACP, 0, file, -1, wide, MAX_PATH) && GetFullPathNameW(wide, MAX_PATH, full, nullptr) - 1 < MAX_PATH - 1) {
            const std::wstring path = full, low = Lower(path);
            const size_t slash = low.rfind(L'\\'), dot = low.rfind(L'.');
            if (low.find(L"\\savegame\\") != std::wstring::npos && dot != std::wstring::npos && dot > slash &&
                low.compare(slash + 1, 9, L"autosave ") != 0 && low.compare(dot, 3, L".mg") != 0 && low.compare(dot, 4, L".txt") != 0)
                Keep(path);
        }
        SetLastError(error);
    }
    return oCreateFileA(file, access, share, sa, how, flags, like);
}

} // namespace

void Install() {
    g_keep = (size_t)std::clamp(CfgInt("Fixes", "SaveBackups", 5), 0, 50);
    if (!g_keep) return;
    oCreateFileA = (decltype(oCreateFileA))HookIAT(nullptr, "KERNEL32.dll", "CreateFileA", (void*)H_CreateFileA);
    LOG("save backups: %s", oCreateFileA ? "on" : "not available");
}

} }
