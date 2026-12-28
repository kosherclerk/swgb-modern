// SWGB Modern - shared helpers (config + logging) for ddraw.dll and dsound.dll
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>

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

// Directory of the game (where the exe lives); config file lives here.
const std::wstring& GameDir();
const std::wstring& LogDir();     // logs, crash dumps and captures: <game>\SWGBModern\logs, or [Debug] LogFolder
std::wstring ConfigPath();     // <GameDir>\SWGBModern.ini

bool        PictureOnly();      // see common.cpp
const char* Version();         // of the mod, with the commit: 2.1.1 (3f18fbc)

// Settings. A value that can't be used counts as not set, and the log says so.
int         CfgInt(const char* section, const char* key, int def);
float       CfgFloat(const char* section, const char* key, float def);
std::string CfgStr(const char* section, const char* key, const char* def);
bool        CfgBool(const char* section, const char* key, bool def);

// A key with modifiers, written like ctrl+shift+f12.
struct Shortcut {
    UINT vk = 0;                  // 0: none
    bool ctrl = false, shift = false, alt = false;
};
Shortcut CfgShortcut(const char* section, const char* key, const char* def);

void Log(const char* fmt, ...);
bool LogEnabled();

// Identification of the host executable so engine patches are only applied
// to binaries we know byte-for-byte.
enum class GameExe { Unknown, BaseGame, CloneCampaigns, ExpandingFronts };
GameExe     DetectExe();
const char* ExeName(GameExe e);

} // namespace swgbm

#define LOG(...) do { if (swgbm::LogEnabled()) swgbm::Log(__VA_ARGS__); } while (0)
