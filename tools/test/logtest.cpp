// ddraw.dll and dsound.dll write to one log. Here two programs do the same, as fast as they
// can: every line must be there, whole. The third part is a line longer than the buffer.
#include "../../src/common/common.h"
#include <map>
#include <stdlib.h>
#include <string.h>
using namespace swgbm;

// settings.txt: the value, what it means as text, as a number and as on or off
static int Settings(const char* table) {
    FILE* f = fopen(table, "rb");
    if (!f) return printf("FAIL  no %s\n", table), 1;
    int wrong = 0, rows = 0;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        std::string s = line;
        while (!s.empty() && strchr("\r\n", s.back())) s.pop_back();
        if (s.starts_with("# ") || s.find('|') == s.npos) continue;
        std::string part[4];
        for (int i = 3; i > 0; i--) {                   // from the end
            const size_t at = s.rfind('|');
            part[i] = s.substr(at + 1); s.resize(at);
            while (part[i].starts_with(' ')) part[i].erase(0, 1);
            while (part[i].ends_with(' ')) part[i].pop_back();
        }
        while (s.ends_with(' ')) s.pop_back();
        part[0] = s;
        FILE* ini = _wfopen((GameDir() + L"\\SWGBModern.ini").c_str(), L"wb");
        fprintf(ini, "[A]\r\nk=%s\r\n[Debug]\r\nLog=1\r\nLogFolder=%ls\r\n", part[0].c_str(), GameDir().c_str());
        fclose(ini);
        const std::string text = CfgStr("A", "k", ""), number = std::to_string(CfgInt("A", "k", 7)), on = CfgBool("A", "k", true) ? "on" : "off";
        rows++;
        if (text != part[1] || number != part[2] || on != part[3]) wrong++, printf("FAIL  setting '%s' means %s | %s | %s\n", part[0].c_str(), text.c_str(), number.c_str(), on.c_str());
    }
    fclose(f);
    FILE* ini = _wfopen((GameDir() + L"\\SWGBModern.ini").c_str(), L"wb");
    fprintf(ini, "[A]\r\nk=Vulkan\r\nm=vulcan\r\nf=0.5\r\n");
    fclose(ini);
    if (CfgWord("A", "k", {"auto", "vulkan"}) != "vulkan" || CfgWord("A", "m", {"auto", "vulkan"}) != "auto" || CfgFloat("A", "f", 7) != 0.5f || CfgFloat("A", "m", 7) != 7) wrong++, printf("FAIL  words and fractions\n");
    // each value that is not valid is in the log, once
    int said = 0, word = 0;
    if (FILE* l = _wfopen((GameDir() + L"\\SWGBModern.log").c_str(), L"rb")) {
        while (fgets(line, sizeof(line), l)) { said += strstr(line, "[A] k=60fps, using 7") != nullptr; word += strstr(line, "[A] m=vulcan, using auto") != nullptr; }
        fclose(l);
    }
    if (said != 1 || word != 1) wrong++, printf("FAIL  in the log %d and %d times\n", said, word);
    if (rows < 20) wrong++;
    printf("%s  %d kinds of settings, %d wrong\n", wrong ? "FAIL" : "ok  ", rows, wrong);
    return wrong;
}

int main(int argc, char** argv) {
    enum { kLines = 20000 };
    if (argc > 2) { DeleteFileW((GameDir() + L"\\SWGBModern.log").c_str()); return Settings(argv[2]); }
    if (argc > 1) {
        LogEnabled();
        for (int i = 0; i < kLines; i++) LOG("writer %s line %05d %.*s.", argv[1], i, i % 60, "------------------------------------------------------------");
        return 0;
    }
    const std::wstring file = GameDir() + L"\\SWGBModern.log";
    DeleteFileW(file.c_str());
    FILE* ini = _wfopen((GameDir() + L"\\SWGBModern.ini").c_str(), L"w");
    fprintf(ini, "[Debug]\nLog=1\nLogFolder=%ls\n", GameDir().c_str());
    fclose(ini);
    HANDLE both[2];
    for (int i = 0; i < 2; i++) {
        STARTUPINFOA si = {sizeof(si)};
        PROCESS_INFORMATION pi;
        std::string cmd = std::string("\"") + argv[0] + "\" " + (i ? "b" : "a");
        if (!CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return printf("not started\n"), 1;
        CloseHandle(pi.hThread); both[i] = pi.hProcess;
    }
    WaitForMultipleObjects(2, both, TRUE, 60000);
    LogEnabled();
    LOG("%s", std::string(100000, 'x').c_str());
    LOG("after it");
    FILE* f = _wfopen(file.c_str(), L"rb");
    if (!f) return printf("FAIL  no log\n"), 1;
    static char line[200000];
    int next[2] = {}, wrong = 0, last = 0;
    while (fgets(line, sizeof(line), f)) {
        char who; int n, end = 0;
        const char* t = strstr(line, "] ");
        last = t && !strcmp(t, "] after it\r\n");
        if (t && sscanf(t, "] writer %c line %d", &who, &n) == 2 && (who == 'a' || who == 'b') && n == next[who - 'a'] && (end = (int)strlen(t)) == 25 + n % 60) next[who - 'a']++;
        else if (!last && !(t && t[2] == 'x' && strlen(line) < 70000)) wrong++;
    }
    fclose(f);
    const bool ok = next[0] == kLines && next[1] == kLines && !wrong && last;
    printf("%s  %d and %d of %d lines are whole, %d damaged%s\n", ok ? "ok  " : "FAIL", next[0], next[1], kLines, wrong, last ? "" : ", the last one is missing");
    return !ok;
}
