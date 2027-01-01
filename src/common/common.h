// SWGB Modern - shared helpers (config + logging) for ddraw.dll and dsound.dll
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <initializer_list>

namespace swgbm {

// Holds a lock until the end of the block.
struct Locked {
    explicit Locked(CRITICAL_SECTION& c) : c_(c) { EnterCriticalSection(&c_); }
    ~Locked() { LeaveCriticalSection(&c_); }
    Locked(const Locked&) = delete;
    Locked& operator=(const Locked&) = delete;
private:
    CRITICAL_SECTION& c_;
};

// A value of the engine or of a file, at any address.
template <class T> T At(const void* p, int offset = 0) { T v; memcpy(&v, (const uint8_t*)p + offset, sizeof(v)); return v; }

// The exact clock of the PC.
inline double Milliseconds() {
    static const double f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return 1000.0 / q.QuadPart; }();
    LARGE_INTEGER q; QueryPerformanceCounter(&q); return q.QuadPart * f;
}
inline double Seconds() { return Milliseconds() / 1000; }

// Directory of the game (where the exe lives); config file lives here.
const std::wstring& GameDir();
const std::wstring& LogDir();     // logs, crash dumps and captures: <game>\SWGBModern\logs, or [Debug] LogFolder
std::wstring ConfigPath();     // <GameDir>\SWGBModern.ini

const char* Version();         // of the mod, with the commit: 2.1.1 (3f18fbc)

// Settings. A value that can't be used counts as not set, and the log says so.
bool        PictureOnly();      // see common.cpp
int         CfgInt(const char* section, const char* key, int def);
float       CfgFloat(const char* section, const char* key, float def);
std::string CfgStr(const char* section, const char* key, const char* def);
bool        CfgBool(const char* section, const char* key, bool def);
std::string CfgWord(const char* section, const char* key, std::initializer_list<const char*> words);   // the first one is the default

// A key with modifiers, written like ctrl+shift+f12.
struct Shortcut {
    UINT vk = 0;                  // 0: none
    bool ctrl = false, shift = false, alt = false;
};
Shortcut CfgShortcut(const char* section, const char* key, const char* def);

void Log(const char* fmt, ...);
bool LogEnabled();

// Which program this is, by its header. The bytes at each place are compared before a patch.
enum class GameExe { Unknown, BaseGame, CloneCampaigns, ExpandingFronts };
GameExe     DetectExe();
const char* ExeName(GameExe e);

} // namespace swgbm

#define LOG(...) do { if (swgbm::LogEnabled()) swgbm::Log(__VA_ARGS__); } while (0)
