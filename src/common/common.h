// SWGB Modern - shared helpers (config + logging) for ddraw.dll and dsound.dll
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string>

namespace swgbm {

// Directory of the game (where the exe lives); config file lives here.
const std::wstring& GameDir();
const std::wstring& LogDir();     // logs, crash dumps and captures: <game>\SWGBModern\logs, or [Debug] LogFolder
std::wstring ConfigPath();     // <GameDir>\SWGBModern.ini

int         CfgInt(const char* section, const char* key, int def);
float       CfgFloat(const char* section, const char* key, float def);
std::string CfgStr(const char* section, const char* key, const char* def);
bool        CfgBool(const char* section, const char* key, bool def);

void Log(const char* fmt, ...);
bool LogEnabled();

// Identification of the host executable so engine patches are only applied
// to binaries we know byte-for-byte.
enum class GameExe { Unknown, BaseGame, CloneCampaigns, ExpandingFronts };
GameExe     DetectExe();
const char* ExeName(GameExe e);

} // namespace swgbm

#define LOG(...) do { if (swgbm::LogEnabled()) swgbm::Log(__VA_ARGS__); } while (0)
