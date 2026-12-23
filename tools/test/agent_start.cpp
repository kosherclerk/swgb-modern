// Test only: starts a game program with agent.dll in it, prints its process id.
// usage: agent_start <agent.dll> <program> [arguments]     (32-bit, like the game)
#include <windows.h>
#include <cstdio>
#include <string>

int wmain(int n, wchar_t** a) {
    if (n < 3) return 2;
    std::wstring line = L"\"" + std::wstring(a[2]) + L"\"";
    for (int i = 3; i < n; i++) line += L" " + std::wstring(a[i]);
    STARTUPINFOW si = {sizeof(si)};
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(a[2], line.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, nullptr, &si, &pi)) return printf("start: %lu\n", GetLastError()), 1;
    // kernel32 is at the same address in every 32-bit process
    const SIZE_T size = (wcslen(a[1]) + 1) * sizeof(wchar_t);
    void* at = VirtualAllocEx(pi.hProcess, nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    DWORD loaded = 0;
    if (at && WriteProcessMemory(pi.hProcess, at, a[1], size, nullptr))
        if (HANDLE t = CreateRemoteThread(pi.hProcess, nullptr, 0, (LPTHREAD_START_ROUTINE)(void*)LoadLibraryW, at, 0, nullptr)) {
            WaitForSingleObject(t, 20000);
            GetExitCodeThread(t, &loaded);
        }
    if (!loaded) { TerminateProcess(pi.hProcess, 1); printf("agent.dll was not loaded\n"); return 1; }
    printf("%lu\n", pi.dwProcessId);
    fflush(stdout);
    ResumeThread(pi.hThread);
    return 0;
}
