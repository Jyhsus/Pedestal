// Presentation-only frame interpolation for local multiplayer (DESIGN §10).
// Opt-in with FSR_INTERP=1, 3:2 view only.
//
// The game keeps its own 59.73 Hz tick; only the pictures shown between ticks
// change. Each GBA gets a host-only PPU observer that keeps the per-line
// registers of the last two finished frames plus VRAM, OAM and palette of the
// newest one. Between ticks the view is drawn again by a private PPU, with:
//  - every regular background's scroll moved part of the way back toward the
//    previous frame;
//  - every sprite moved by its entity. The game draws its entities through a
//    few ROM routines (0x08000CFC, 0x08000E6C, 0x08000EFC: r0 = next OAM slot,
//    r1 = entity). Function hooks that always decline record each call, the
//    entity's 16.16 position (+0x30, +0x34) and the camera (0x03000470). An
//    entity owns the OAM slots from its r0 + 8 to the next call's, so all its
//    pieces move together. Sprites with no entity (HUD) are not moved.
// Shadows are drawn every other frame (fake transparency); shown 2-3 times per
// tick they would strobe, so they are drawn at half strength.
//
// Nothing here is read by the guest: the hooks only read memory and always let
// the routine run. Checked 9 Dec 2026 with replays of 2, 3 and 4 GBAs (state
// lines identical to the recorded sessions).
#pragma once

#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <type_traits>
#include <vector>

#include "gba_ppu.h"

namespace gba { class GbaBus; }

namespace fsr {

// Running totals of one view, for the session log.
struct InterpStats {
    // Entities seen in both frames whose first piece kept its tile, and of
    // them how many moved on screen exactly as entity minus camera says.
    unsigned long long checked = 0, agree_x = 0, agree_y = 0;
    // Frames whose camera move was compared with BG1's, and how many differed.
    unsigned long long camera_frames = 0, camera_off = 0;
    // Entities that jumped too far to move, and entities new in a frame.
    unsigned long long too_far = 0, fresh = 0;
    // The newest frame: sprites that move with an entity, sprites shown.
    unsigned matched = 0, visible = 0;
    bool cut = true;   // the newest frame is not interpolated (mode change, start)
};

class InterpView final : public gba::GbaPpu::PresentationObserver {
public:
    InterpView();
    ~InterpView() override;

    void scanline(const gba::GbaPpu&, std::uint32_t y, std::uint16_t dispcnt, const std::uint8_t* io,
                  const std::uint8_t* vram, const std::uint8_t* oam, const std::uint8_t* pal) override;
    void frame_ready() override;
    void restored() noexcept override;

    // From the draw-routine hooks, on the GBA's thread.
    void draw_call(std::uint32_t pc, std::uint32_t r0, std::uint32_t entity, const gba::GbaBus& bus);

    // The picture at alpha (0 = previous frame's positions, 1 = newest frame),
    // 240x160 RGB888; nullptr until a frame is known. One caller at a time;
    // safe while the GBA runs on another thread.
    const std::uint8_t* render(double alpha);
    // The picture for now: alpha from the time since the newest frame was
    // ready, over one tick.
    const std::uint8_t* render_now(double tick_ms);

    InterpStats stats();

private:
    struct Call {
        std::uint32_t pc, slot, entity;
        std::int32_t x, y;     // 16.16 world position (screen position if fixed)
        std::int16_t cam_x, cam_y;
        bool fixed;            // screen-relative entity: the camera does not move it
    };
    struct Frame {
        std::array<std::uint16_t, 160> dispcnt{};
        std::array<std::array<std::uint8_t, 0x60>, 160> io{};
        std::vector<std::uint8_t> vram = std::vector<std::uint8_t>(0x18000);
        std::array<std::uint8_t, 0x400> oam{};
        std::array<std::uint8_t, 0x400> pal{};
        std::vector<Call> pass;     // the draw pass whose sprites this OAM shows
    };
    struct Motion {             // per call of the newest pass
        bool moves = false;
        std::int64_t x = 0, y = 0;     // newest 16.16 position
        std::int32_t dx = 0, dy = 0;   // 16.16 world movement since the previous frame
        int cdx = 0, cdy = 0;          // camera movement (0 if fixed)
        int step_x = 0, step_y = 0;    // whole-pixel screen movement, for ghosts
    };
    struct Ghost { std::uint16_t a0, a1, a2; int x, y; int call; };
    using BgDelta = std::array<std::array<std::array<int, 2>, 4>, 160>;

    void compute_motion();
    static void owners(const std::vector<Call>& pass, std::array<int, 128>& owner);
    static void shift_of(const std::vector<Motion>& motion, int call, double back, int& ox, int& oy);

    std::mutex lock_;   // frame_ready / restored (GBA thread) against render and stats
    std::chrono::steady_clock::time_point ready_at_{};
    // GBA thread only.
    Frame building_;
    std::vector<Call> calls_, completed_, shown_next_;   // recording, last finished, shown next frame
    // Under lock_.
    Frame newest_;
    std::array<std::array<std::uint8_t, 0x60>, 160> previous_io_{};
    std::array<std::uint8_t, 0x400> previous_oam_{};
    std::vector<Call> previous_pass_;
    std::uint16_t previous_dispcnt_ = 0;
    unsigned frames_ = 0;              // frames since the start or a restore
    std::uint64_t generation_ = 0;     // bumped by every new frame and restore
    BgDelta bg_delta_{};
    std::array<int, 128> owner_{};     // newest OAM slot -> call of the newest pass, or -1
    std::vector<Motion> motion_;
    std::array<bool, 128> shadow_now_{};
    std::vector<Ghost> shadow_prev_;
    InterpStats stats_;
    // render()'s own copy of the newest frame (the presenting thread's only).
    Frame snap_;
    std::uint64_t snap_gen_ = 0;
    bool snap_cut_ = true;
    BgDelta snap_bg_delta_{};
    std::array<int, 128> snap_owner_{};
    std::vector<Motion> snap_motion_;
    std::array<bool, 128> snap_shadow_now_{};
    std::vector<Ghost> snap_shadow_prev_;
    double drawn_back_ = -1;           // the last picture's `back`, to reuse it
    const std::uint8_t* drawn_ = nullptr;
    std::unique_ptr<gba::GbaPpu> renderer_;
    std::array<std::uint8_t, 0x60> line_io_{};
    std::array<std::uint8_t, 0x400> oam_out_{}, oam_alt_{};
    std::vector<std::uint8_t> blend_ = std::vector<std::uint8_t>(240 * 160 * 3);
};

// A few persistent threads that draw the views of one picture at once.
class InterpPool {
public:
    explicit InterpPool(unsigned threads);
    ~InterpPool();
    InterpPool(const InterpPool&) = delete;
    InterpPool& operator=(const InterpPool&) = delete;
    // Calls job(0..count-1), spread over the pool and the calling thread;
    // returns when all are done and rethrows the first exception. Not reentrant.
    template <class Job> void run(unsigned count, Job&& job) {
        run_erased(count, [](void* ctx, unsigned i) { (*static_cast<std::remove_reference_t<Job>*>(ctx))(i); },
                   &job);
    }

private:
    void run_erased(unsigned count, void (*fn)(void*, unsigned), void* ctx);
    void work();
    std::mutex lock_;
    std::condition_variable wake_, done_;
    std::vector<std::thread> threads_;
    void (*fn_)(void*, unsigned) = nullptr;
    void* ctx_ = nullptr;
    unsigned count_ = 0, next_ = 0, finished_ = 0;
    std::uint64_t round_ = 0;
    std::exception_ptr failure_;
    bool stop_ = false;
};

// One persistent thread that runs a job (the GBAs' tick) while the caller
// keeps presenting. start() -> poll done() -> finish() (rethrows).
class BackgroundJob {
public:
    BackgroundJob();
    ~BackgroundJob();
    BackgroundJob(const BackgroundJob&) = delete;
    BackgroundJob& operator=(const BackgroundJob&) = delete;
    void start(std::function<void()> job);
    bool done();
    void finish();

private:
    void work();
    std::mutex lock_;
    std::condition_variable wake_, done_cv_;
    std::function<void()> job_;
    std::exception_ptr failure_;
    bool pending_ = false, stop_ = false;
    std::thread thread_;
};

// Connects machine `bus`'s draw-routine hooks to `view` (nullptr disconnects)
// and enables the hooks while any view is connected.
void interp_attach(const gba::GbaBus* bus, InterpView* view);

}  // namespace fsr
