// Creates a DirectPlay session over TCP/IP, as the game does for a network game, and joins it from a second
// process on the same PC. For tools/test/distro.sh.
// Exit code: 0 both work, 1 no session could be created, 2 it could not be joined.
#define INITGUID
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <dplay.h>
#include <dplobby.h>

static const GUID App = { 0x5d1f2a60, 0x3b1c, 0x4a77, { 0x9c, 0x11, 0x20, 0x26, 0x12, 0x27, 0x00, 0x01 } };
static GUID Found; static int Sessions;

static int Step(const char *what, HRESULT hr) { printf("%s: %08lx\n", what, (unsigned long)hr); fflush(stdout); return SUCCEEDED(hr); }

static BOOL CALLBACK Session(LPCDPSESSIONDESC2 d, LPDWORD timeout, DWORD flags, LPVOID context)
{
    if (flags & DPESC_TIMEDOUT) return FALSE;
    Found = d->guidInstance; Sessions++; return TRUE;
}

static void Wait(DWORD ms)
{
    MSG m; DWORD until = GetTickCount() + ms;
    while ((LONG)(until - GetTickCount()) > 0) { while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(10); }
}

int main(int argc, char **argv)
{
    int join = argc > 1 && !strcmp(argv[1], "join"), i;
    IDirectPlay4A *dp = NULL; IDirectPlayLobby3A *lobby = NULL;
    char address[256], ip[] = "127.0.0.1"; DWORD size = sizeof address;
    DPCOMPOUNDADDRESSELEMENT parts[2] = { { DPAID_ServiceProvider, sizeof(GUID), (void *)&DPSPGUID_TCPIP }, { DPAID_INet, sizeof ip, ip } };
    DPSESSIONDESC2 s = { sizeof s }; DPNAME name = { sizeof name }; DPID player = 0;

    CoInitialize(NULL);
    if (!Step("DirectPlay", CoCreateInstance(&CLSID_DirectPlay, NULL, CLSCTX_INPROC_SERVER, &IID_IDirectPlay4A, (void **)&dp))) return 1;
    if (!Step("lobby", CoCreateInstance(&CLSID_DirectPlayLobby, NULL, CLSCTX_INPROC_SERVER, &IID_IDirectPlayLobby3A, (void **)&lobby))) return 1;
    if (!Step("address", IDirectPlayLobby_CreateCompoundAddress(lobby, parts, 2, address, &size))) return 1;
    if (!Step("TCP/IP", IDirectPlayX_InitializeConnection(dp, address, 0))) return 1;
    s.guidApplication = App; s.dwMaxPlayers = 8; s.lpszSessionNameA = (char *)"test"; name.lpszShortNameA = (char *)(join ? "guest" : "host");
    if (join)
    {
        for (i = 0; i < 10 && !Sessions; i++) if (!Step("search", IDirectPlayX_EnumSessions(dp, &s, 1000, Session, NULL, 0))) return 2;
        if (!Sessions) { puts("no session found"); return 2; }
        s.guidInstance = Found;
        if (!Step("join", IDirectPlayX_Open(dp, &s, DPOPEN_JOIN))) return 2;
        if (!Step("guest", IDirectPlayX_CreatePlayer(dp, &player, &name, NULL, NULL, 0, 0))) return 2;
        Wait(500); IDirectPlayX_Close(dp); return 0;
    }
    if (!Step("create", IDirectPlayX_Open(dp, &s, DPOPEN_CREATE))) return 1;
    if (!Step("host", IDirectPlayX_CreatePlayer(dp, &player, &name, NULL, NULL, 0, 0))) return 1;
    {
        char line[MAX_PATH + 16]; STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi; DWORD code = 2;
        line[0] = '"'; GetModuleFileNameA(NULL, line + 1, MAX_PATH); strcat(line, "\" join");
        if (!CreateProcessA(NULL, line, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) return 2;
        for (i = 0; i < 400 && WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT; i++) Wait(100);
        GetExitCodeProcess(pi.hProcess, &code);
        if (code == STILL_ACTIVE) { TerminateProcess(pi.hProcess, 2); code = 2; }
        printf("guest ended with %lu\n", (unsigned long)code);
        IDirectPlayX_Close(dp); return code ? 2 : 0;
    }
}
