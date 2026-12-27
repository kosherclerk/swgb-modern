// ddraw.dll and dsound.dll write to one log. Here two programs do the same, as fast as they
// can: every line must be there, whole. The third part is a line longer than the buffer.
#include "../../src/common/common.h"
#include <map>
#include <stdlib.h>
#include <string.h>
using namespace swgbm;

int main(int argc, char** argv) {
    enum { kLines = 20000 };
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
