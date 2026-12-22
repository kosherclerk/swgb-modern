// Which renderers are left out after failures (src/ddraw/rendererguard.h).
#include "../../src/ddraw/rendererguard.h"
using swgbm::RendererGuard;
static int bad = 0;
static void is(const char* what, bool got, bool want) { if (got != want) { printf("FAIL %s\n", what); bad++; } }
int main() {
    const std::wstring f = L"guard.start";
    auto crash = [&](const char* set, const char* name) { auto* g = new RendererGuard(f, set); g->Starting(name); };   // never freed, like a crash
    auto left = [&](const char* set, const char* name) { RendererGuard g(f, set); return g.LeftOut(name); };
    DeleteFileW(f.c_str());
    crash("auto", "d3d11"); is("one crash is forgiven", left("auto", "d3d11"), false);
    crash("auto", "d3d11"); is("two crashes leave it out", left("auto", "d3d11"), true);
    is("the others stay", left("auto", "opengl"), false);
    { RendererGuard g(f, "auto"); g.Starting("opengl"); g.Shown(1000); g.Shown(3000); }
    is("still left out after a good start of another", left("auto", "d3d11"), true);
    is("a new choice forgets it", left("d3d11", "d3d11"), false);
    { FILE* h = _wfopen(f.c_str(), L"w"); fprintf(h, "auto %lld\nd3d11 2\n", (long long)time(nullptr) - 8 * 24 * 3600); fclose(h); }
    is("a week later it is tried again", left("auto", "d3d11"), false);
    { FILE* h = _wfopen(f.c_str(), L"wb"); for (int i = 0; i < 5000; i++) fputc(i * 37 % 255 + 1, h); fclose(h); }
    is("a damaged file changes nothing", left("auto", "d3d11"), false);
    DeleteFileW(f.c_str());
    crash("auto", "d3d11");
    { RendererGuard g(f, "auto"); g.Starting("d3d11"); g.Shown(1000); g.Shown(2500); }   // ends early, but by itself
    is("a good start clears the count", GetFileAttributesW(f.c_str()) == INVALID_FILE_ATTRIBUTES, true);
    { RendererGuard g(f, "auto"); g.Starting("d3d11"); g.NotStarted(); }
    is("not available is no crash", GetFileAttributesW(f.c_str()) == INVALID_FILE_ATTRIBUTES, true);
    crash("auto", "software"); crash("auto", "software"); is("software always stays", left("auto", "software"), false);
    { RendererGuard g(f, "auto");
      g.Failed("d3d11", 100000); g.Failed("d3d11", 101000); is("two failed pictures", g.LeftOut("d3d11"), false);
      g.Failed("d3d11", 102000); is("three failed pictures", g.LeftOut("d3d11"), true); }
    { RendererGuard g(f, "auto"); for (int i = 1; i < 9; i++) g.Failed("d3d11", i * 100000ull); is("a reset now and then", g.LeftOut("d3d11"), false); }
    DeleteFileW(f.c_str());
    printf(bad ? "%d failed\n" : "ok\n", bad);
    return bad;
}
