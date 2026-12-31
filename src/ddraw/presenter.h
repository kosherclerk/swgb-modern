#pragma once
#include "renderer.h"
#include "rendererguard.h"

namespace swgbm {

// A line to type in, as a picture (inputline.h); client coordinates.
struct InputBox {
    LONG x, y, w, h;
    std::vector<uint32_t> pixels;
    bool SamePlace(const InputBox& o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
};

// Owns the backend and a dedicated presentation thread. The game thread only
// signals that the front buffer changed; Flip() additionally waits until the
// presenter has picked up the frame, which paces the game loop to the display
// (or to MaxFPS) without touching the simulation clock: the Genie engine
// advances the world by elapsed timeGetTime() * game speed, so fewer or more
// frames never change game speed.
class Presenter {
public:
    static Presenter& Get();
    void Start(HWND hwnd);
    void Stop();
    void FrameReady(bool flip);
    void Hurry(bool on) { hurry_ = on; }   // the game must not wait for the screen
    bool Hurried() const { return hurry_; }
    LONG Taken() const { return taken_; }  // pictures taken for the screen so far
    void Repaint() { InterlockedExchange(&repaint_, 1); FrameReady(false); }   // Windows lost some of the window's picture
    void DisplayChanged() { InterlockedExchange(&displayChanged_, 1); }   // monitor, resolution or refresh rate
    Viewport CurrentViewport();      // client-space rect the game image occupies
    void GameSize(int& w, int& h);
    const char* BackendName();
    // Overlay layer (videos, HD text/menus). Thread safe: the pixels are copied.
    // rect is in game-frame coordinates. Rows [y0,y1) changed (-1 = all).
    void SetOverlay(const uint32_t* bgraPremul, int w, int h, float x, float y, float rw, float rh, bool hideFrame,
                    int y0 = -1, int y1 = -1);
    void ClearOverlay();
    void SetInput(std::vector<InputBox> boxes);

private:
    static DWORD WINAPI ThreadMain(void*);
    void Run();
    std::unique_ptr<Renderer> CreateBackend(RendererGuard& guard);
    Viewport ComputeViewport(int cw, int ch, int gw, int gh);
    Viewport ViewportFor(const Frame& f, int cw, int ch);
    bool BlankFrame(Frame& f);
    bool UpdateText(const Frame& f, int cw, int ch);
    bool TakeOverlay();
    Overlay* AddInput(Overlay* texts, bool textsChanged, const Viewport& vp, const Frame& f, bool& changed);
    void LoadOptions(PresentOptions& opt, int& maxFps);
    bool autoFilter_ = true;             // Filter=auto: chosen for each frame from its size (render thread only)
    int measuredHz_ = 0;                 // rate of the screen the window is on, found by timing it (Wayland)
    bool measure_ = false;               // ... still to do
    volatile LONG scaleMode_ = 0;        // ScaleMode, reloaded live
    std::string rendererName_;

    HWND hwnd_ = nullptr;
    HANDLE thread_ = nullptr;
    HANDLE frameEvent_ = nullptr;     // game -> presenter: new content
    HANDLE consumedEvent_ = nullptr;  // presenter -> game: snapshot taken
    volatile LONG running_ = 0;
    volatile bool hurry_ = false;
    volatile LONG taken_ = 0;
    volatile LONG displayChanged_ = 0, repaint_ = 0;
    CRITICAL_SECTION ovLock_;
    Overlay ovShared_;        // written by producers under ovLock_
    bool ovChanged_ = false;
    Overlay ovRender_;        // presenter-thread copy handed to the backend
    std::vector<InputBox> input_;        // under ovLock_
    bool inputChanged_ = false;
    std::vector<InputBox> inputShown_;   // the presenter thread's
    Overlay inputOv_;                    // the text layer with the input lines on it
    const Overlay* lastOverlay_ = nullptr;
    Overlay textOv_;          // text layer at the output resolution (HD text, zoom; textoverlay.h)
    const char* backendName_ = "none";
    std::string backendKey_;             // its name in the settings
};

} // namespace swgbm
