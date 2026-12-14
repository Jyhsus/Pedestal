// Presentation-only frame interpolation: see fs_interp.h and DESIGN §10.
#include "fs_interp.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

#include "gba_bus.h"
#include "mod_function_hooks.h"
#include "mod_runtime.h"
#include "runtime_bus_bridge.h"

namespace fsr {
namespace {

std::uint16_t u16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }
void put16(std::uint8_t* p, std::uint16_t v) {
    p[0] = static_cast<std::uint8_t>(v);
    p[1] = static_cast<std::uint8_t>(v >> 8);
}
int wrap9(int d) {
    d &= 0x1FF;
    return d >= 256 ? d - 512 : d;
}
int wrap8(int d) {
    d &= 0xFF;
    return d >= 128 ? d - 256 : d;
}
// Regular (text) backgrounds of a display mode, as a bit mask.
unsigned regular_bgs(std::uint16_t dispcnt) {
    switch (dispcnt & 7) {
        case 0: return 0xF;
        case 1: return 0x3;
        default: return 0;
    }
}
constexpr int kMaxBgStep = 32;       // larger moves in one tick are cuts, not motion
constexpr int kMaxEntityStep = 32;   // likewise for an entity's screen movement

// The draw routines (fs_interp.h). The list routine's closers own no slots:
// 0x08000BDE / 0x08000BE4 start the next list; 0x08000BF0 hides the unused
// slots (its first entry ends a pass; it is entered once per hidden slot).
constexpr std::uint32_t kDrawSprite = 0x08000CFCu, kDrawShadow = 0x08000E6Cu, kDrawOther = 0x08000EFCu;
constexpr std::uint32_t kNextList1 = 0x08000BDEu, kNextList2 = 0x08000BE4u, kHideUnused = 0x08000BF0u;
constexpr std::uint32_t kCameraX = 0x03000470u;   // s16 x, then s16 y
bool draws(std::uint32_t pc) { return pc == kDrawSprite || pc == kDrawShadow || pc == kDrawOther; }

struct Obj {
    std::uint16_t a0, a1, a2;
    int x, y;
    bool shown;
};
Obj obj(const std::uint8_t* oam, unsigned i) {
    Obj o{u16(oam + i * 8), u16(oam + i * 8 + 2), u16(oam + i * 8 + 4), 0, 0, false};
    o.shown = (o.a0 & 0x0300) != 0x0200;
    const int x = o.a1 & 0x1FF, y = o.a0 & 0xFF;
    o.x = x >= 256 ? x - 512 : x;
    o.y = y >= 160 ? y - 256 : y;
    return o;
}

const std::uint8_t* guest(const gba::GbaBus& bus, std::uint32_t a, std::uint32_t n) {
    if ((a >> 24) == 0x03 && (a & 0xFFFFFF) + n <= 0x8000) return bus.iwram_ptr() + (a & 0x7FFF);
    if ((a >> 24) == 0x02 && (a & 0xFFFFFF) + n <= 0x40000) return bus.ewram_ptr() + (a & 0x3FFFF);
    return nullptr;
}

// Machine -> view, for the hooks. Changed only between sessions' ticks.
struct Link { const gba::GbaBus* bus; InterpView* view; };
std::array<Link, 4> g_links{};
constexpr const char* kHookIds[] = {"fsr.interp.sprite", "fsr.interp.shadow", "fsr.interp.other",
                                    "fsr.interp.next1",  "fsr.interp.next2",  "fsr.interp.hide"};
constexpr std::uint32_t kHookAddrs[] = {kDrawSprite, kDrawShadow, kDrawOther, kNextList1, kNextList2, kHideUnused};

int on_draw_call(std::uint32_t addr, int /*thumb*/, ArmCpuState* cpu) {
    const gba::GbaBus* bus = gbarecomp::active_bus();
    for (const Link& l : g_links) {
        if (l.bus == bus && l.view) {
            l.view->draw_call(addr, cpu->R[0], cpu->R[1], *bus);
            break;
        }
    }
    return 0;   // observe only: the routine always runs
}
void enable_hooks() {
    bool any = false;
    for (const Link& l : g_links) any |= l.view != nullptr;
    for (const char* id : kHookIds) gba_mod_set_function_hook_enabled(id, any ? 1 : 0);
}
const bool registered = [] {
    for (std::size_t i = 0; i < std::size(kHookIds); ++i) {
        gba_mod_register_function_entry_plugin(kHookIds[i], kHookAddrs[i], 1, &on_draw_call);
    }
    gba_mod_register_reset_callback(&enable_hooks);
    return true;
}();

}  // namespace

void interp_attach(const gba::GbaBus* bus, InterpView* view) {
    for (Link& l : g_links) {
        if (l.bus == bus) l = {nullptr, nullptr};
    }
    if (view) {
        for (Link& l : g_links) {
            if (!l.bus) {
                l = {bus, view};
                break;
            }
        }
    }
    enable_hooks();
}

InterpView::InterpView() : renderer_(std::make_unique<gba::GbaPpu>()) { owner_.fill(-1); }
InterpView::~InterpView() = default;

void InterpView::restored() noexcept {
    calls_.clear();
    completed_.clear();
    shown_next_.clear();
    std::lock_guard<std::mutex> hold(lock_);
    frames_ = 0;
    ++generation_;
}

void InterpView::draw_call(std::uint32_t pc, std::uint32_t r0, std::uint32_t entity, const gba::GbaBus& bus) {
    Call c{pc, r0, entity, 0, 0, 0, 0, false};
    if (draws(pc)) {
        if (const std::uint8_t* e = guest(bus, entity, 0x38)) {
            c.fixed = (e[0] & 0x02) != 0;
            std::memcpy(&c.x, e + 0x30, 4);
            std::memcpy(&c.y, e + 0x34, 4);
        }
        if (const std::uint8_t* cam = guest(bus, kCameraX, 4)) {
            std::memcpy(&c.cam_x, cam, 2);
            std::memcpy(&c.cam_y, cam + 2, 2);
        }
    }
    // The hook fires twice per entry.
    if (!calls_.empty() && calls_.back().pc == c.pc && calls_.back().slot == c.slot && calls_.back().entity == c.entity) {
        return;
    }
    // A pass ends at 0x08000BF0; a mode that never gets there must not grow
    // the list without end (a pass has at most 128 slots).
    if (calls_.size() >= 4096) calls_.clear();
    calls_.push_back(c);
    // A pass ends when the unused slots get hidden; it may straddle ticks.
    if (pc == kHideUnused) {
        if (calls_.size() > 1) completed_.swap(calls_);
        calls_.clear();
    }
}

void InterpView::scanline(const gba::GbaPpu&, std::uint32_t y, std::uint16_t dispcnt, const std::uint8_t* io,
                          const std::uint8_t* vram, const std::uint8_t* oam, const std::uint8_t* pal) {
    if (y >= 160) return;
    building_.dispcnt[y] = dispcnt;
    std::memcpy(building_.io[y].data(), io, 0x60);
    if (y == 0) {
        std::memcpy(building_.oam.data(), oam, 0x400);
        // The game's sprite buffer is copied to OAM in vblank: this OAM shows
        // the last pass finished before the previous frame's last line (measured
        // 9 Dec 2026: a pass that ends during vblank shows a frame later).
        building_.pass = shown_next_;
    }
    if (y == 159) {
        shown_next_ = completed_;
        std::memcpy(building_.vram.data(), vram, building_.vram.size());
        std::memcpy(building_.pal.data(), pal, 0x400);
    }
}

void InterpView::frame_ready() {
    std::lock_guard<std::mutex> hold(lock_);
    ready_at_ = std::chrono::steady_clock::now();
    if (frames_ > 0) {
        previous_io_ = newest_.io;
        previous_oam_ = newest_.oam;
        previous_pass_.swap(newest_.pass);
        previous_dispcnt_ = newest_.dispcnt[80];
    }
    newest_ = building_;
    ++frames_;
    ++generation_;
    compute_motion();
}

InterpStats InterpView::stats() {
    std::lock_guard<std::mutex> hold(lock_);
    return stats_;
}

void InterpView::owners(const std::vector<Call>& pass, std::array<int, 128>& owner) {
    owner.fill(-1);
    for (std::size_t k = 0; k < pass.size(); ++k) {
        if (!draws(pass[k].pc)) continue;
        const unsigned from = pass[k].slot + 8;
        const unsigned to = k + 1 < pass.size() ? pass[k + 1].slot + 8 : from;
        for (unsigned i = from; i < to && i < 128; ++i) owner[i] = static_cast<int>(k);
    }
}

void InterpView::compute_motion() {
    stats_.cut = frames_ < 2 || (newest_.dispcnt[80] & 0xFF07) != (previous_dispcnt_ & 0xFF07);
    for (auto& line : bg_delta_) for (auto& bg : line) bg = {0, 0};
    const std::vector<Call>& now = newest_.pass;
    motion_.assign(now.size(), Motion{});
    owners(now, owner_);
    shadow_now_.fill(false);
    shadow_prev_.clear();
    stats_.matched = stats_.visible = 0;
    for (unsigned i = 0; i < 128; ++i) stats_.visible += obj(newest_.oam.data(), i).shown;
    if (stats_.cut) return;
    for (unsigned y = 0; y < 160; ++y) {
        const unsigned bgs = regular_bgs(newest_.dispcnt[y]);
        for (unsigned bg = 0; bg < 4; ++bg) {
            if (!(bgs & (1u << bg))) continue;
            const int dx = wrap9(u16(&newest_.io[y][0x10 + bg * 4]) - u16(&previous_io_[y][0x10 + bg * 4]));
            const int dy = wrap9(u16(&newest_.io[y][0x12 + bg * 4]) - u16(&previous_io_[y][0x12 + bg * 4]));
            if (std::abs(dx) <= kMaxBgStep && std::abs(dy) <= kMaxBgStep) bg_delta_[y][bg] = {dx, dy};
        }
    }
    // Each entity drawn in both frames moves by its own movement minus the camera's.
    std::array<int, 128> before_owner{};
    owners(previous_pass_, before_owner);
    std::vector<int> first_slot(previous_pass_.size(), -1);
    for (int i = 127; i >= 0; --i) {
        if (before_owner[i] >= 0) first_slot[before_owner[i]] = i;
    }
    bool cam_checked = false;
    for (std::size_t k = 0; k < now.size(); ++k) {
        const Call& c = now[k];
        if (!draws(c.pc)) continue;
        int p = -1;
        for (std::size_t j = 0; j < previous_pass_.size(); ++j) {
            if (previous_pass_[j].pc == c.pc && previous_pass_[j].entity == c.entity) {
                p = static_cast<int>(j);
                break;
            }
        }
        if (p < 0) {
            ++stats_.fresh;
            continue;
        }
        const Call& b = previous_pass_[p];
        Motion& m = motion_[k];
        m.x = c.x;
        m.y = c.y;
        m.dx = static_cast<std::int32_t>(static_cast<std::uint32_t>(c.x) - static_cast<std::uint32_t>(b.x));
        m.dy = static_cast<std::int32_t>(static_cast<std::uint32_t>(c.y) - static_cast<std::uint32_t>(b.y));
        if (!c.fixed) {
            m.cdx = static_cast<std::int16_t>(c.cam_x - b.cam_x);
            m.cdy = static_cast<std::int16_t>(c.cam_y - b.cam_y);
        }
        m.step_x = static_cast<int>((m.x >> 16) - ((m.x - m.dx) >> 16)) - m.cdx;
        m.step_y = static_cast<int>((m.y >> 16) - ((m.y - m.dy) >> 16)) - m.cdy;
        if (std::abs(m.step_x) > kMaxEntityStep || std::abs(m.step_y) > kMaxEntityStep) {
            ++stats_.too_far;
            continue;
        }
        m.moves = true;
        if (!c.fixed && !cam_checked) {   // the camera against the backgrounds, once per frame
            cam_checked = true;
            ++stats_.camera_frames;
            bool any = false;
            for (unsigned bg = 0; bg < 4; ++bg) any |= bg_delta_[80][bg][0] == m.cdx && bg_delta_[80][bg][1] == m.cdy;
            stats_.camera_off += !any;
        }
        // Check: the first piece, if its tile did not change, moved as predicted.
        int first_now = -1;
        for (unsigned i = 0; i < 128; ++i) {
            if (owner_[i] == static_cast<int>(k)) {
                first_now = static_cast<int>(i);
                break;
            }
        }
        const int first_before = first_slot[p];
        if (first_now >= 0 && first_before >= 0) {
            const Obj a = obj(newest_.oam.data(), first_now), o = obj(previous_oam_.data(), first_before);
            if (a.shown && o.shown && a.a2 == o.a2 && (a.a1 & 0x3000) == (o.a1 & 0x3000)) {
                ++stats_.checked;
                stats_.agree_x += wrap9(a.x - o.x) == m.step_x;
                stats_.agree_y += wrap8(a.y - o.y) == m.step_y;
            }
        }
    }
    for (unsigned i = 0; i < 128; ++i) {
        if (owner_[i] >= 0 && motion_[owner_[i]].moves) ++stats_.matched;
        if (owner_[i] >= 0 && now[owner_[i]].pc == kDrawShadow && obj(newest_.oam.data(), i).shown) {
            shadow_now_[i] = true;
        }
    }
    // The previous frame's shadows, with whatever entity they followed.
    for (unsigned i = 0; i < 128; ++i) {
        const int b = before_owner[i];
        if (b < 0 || previous_pass_[b].pc != kDrawShadow) continue;
        const Obj o = obj(previous_oam_.data(), i);
        if (!o.shown) continue;
        int call = -1;
        for (std::size_t k = 0; k < now.size(); ++k) {
            if (now[k].pc == kDrawShadow && now[k].entity == previous_pass_[b].entity && motion_[k].moves) {
                call = static_cast<int>(k);
                break;
            }
        }
        shadow_prev_.push_back({o.a0, o.a1, o.a2, o.x, o.y, call});
    }
}

// How far a call's sprites are drawn from their newest place, `back` of the way
// to the previous frame: the entity's sub-pixel position rounded down, against
// the camera rounded as the backgrounds are.
void InterpView::shift_of(const std::vector<Motion>& motion, int call, double back, int& ox, int& oy) {
    ox = oy = 0;
    if (call < 0 || !motion[call].moves) return;
    const Motion& m = motion[call];
    const std::int64_t x = m.x - std::llround(back * m.dx), y = m.y - std::llround(back * m.dy);
    ox = static_cast<int>((x >> 16) - (m.x >> 16)) + static_cast<int>(std::lround(back * m.cdx));
    oy = static_cast<int>((y >> 16) - (m.y >> 16)) + static_cast<int>(std::lround(back * m.cdy));
}

const std::uint8_t* InterpView::render_now(double tick_ms) {
    std::chrono::steady_clock::time_point ready;
    {
        std::lock_guard<std::mutex> hold(lock_);
        ready = ready_at_;
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - ready).count();
    return render(ms / tick_ms);
}

const std::uint8_t* InterpView::render(double alpha) {
    // The newest frame is copied once (about 120 KB), so the GBA's thread never
    // waits for a picture being drawn.
    {
        std::lock_guard<std::mutex> hold(lock_);
        if (frames_ < 1) return nullptr;
        if (snap_gen_ != generation_) {
            snap_gen_ = generation_;
            snap_.dispcnt = newest_.dispcnt;
            snap_.io = newest_.io;
            std::memcpy(snap_.vram.data(), newest_.vram.data(), snap_.vram.size());
            snap_.oam = newest_.oam;
            snap_.pal = newest_.pal;
            snap_cut_ = stats_.cut;
            snap_bg_delta_ = bg_delta_;
            snap_owner_ = owner_;
            snap_motion_ = motion_;
            snap_shadow_now_ = shadow_now_;
            snap_shadow_prev_ = shadow_prev_;
            drawn_back_ = -1;
        }
    }
    alpha = alpha < 0 ? 0 : alpha > 1 ? 1 : alpha;
    const double back = snap_cut_ ? 0.0 : 1.0 - alpha;   // how far toward the previous frame
    if (back == drawn_back_ && drawn_) return drawn_;   // nothing moved since the last picture
    oam_out_ = snap_.oam;
    if (back > 0) {
        for (unsigned i = 0; i < 128; ++i) {
            int ox, oy;
            shift_of(snap_motion_, snap_owner_[i], back, ox, oy);
            if (!ox && !oy) continue;
            const Obj o = obj(snap_.oam.data(), i);
            if (!o.shown) continue;
            put16(&oam_out_[i * 8], static_cast<std::uint16_t>((o.a0 & 0xFF00) | ((o.y + oy) & 0xFF)));
            put16(&oam_out_[i * 8 + 2], static_cast<std::uint16_t>((o.a1 & 0xFE00) | ((o.x + ox) & 0x1FF)));
        }
    }
    bool all_regular = true;   // text modes only: any line can be drawn on its own
    for (unsigned y = 0; y < 160; ++y) all_regular &= (snap_.dispcnt[y] & 7) == 0;
    const auto draw = [&](const std::uint8_t* oam, unsigned from, unsigned to) {
        for (unsigned y = from; y < to; ++y) {
            line_io_ = snap_.io[y];
            if (back > 0) {
                for (unsigned bg = 0; bg < 4; ++bg) {
                    const auto& d = snap_bg_delta_[y][bg];
                    if (!d[0] && !d[1]) continue;
                    const int h = u16(&line_io_[0x10 + bg * 4]) - static_cast<int>(std::lround(back * d[0]));
                    const int v = u16(&line_io_[0x12 + bg * 4]) - static_cast<int>(std::lround(back * d[1]));
                    put16(&line_io_[0x10 + bg * 4], static_cast<std::uint16_t>(h & 0x1FF));
                    put16(&line_io_[0x12 + bg * 4], static_cast<std::uint16_t>(v & 0x1FF));
                }
            }
            renderer_->render_scanline(y, snap_.dispcnt[y], line_io_.data(), snap_.vram.data(), oam,
                                       snap_.pal.data());
        }
        renderer_->mark_framebuffer_latched();
        return renderer_->latched_framebuffer();
    };
    const std::uint8_t* first = draw(oam_out_.data(), 0, 160);
    drawn_back_ = back;
    drawn_ = first;
    bool shadows = !snap_shadow_prev_.empty();
    for (bool f : snap_shadow_now_) shadows |= f;
    if (!shadows || snap_cut_) return first;
    // The other half: the newest frame's shadows hidden, the previous frame's
    // put back (in free slots at the end, behind the rest). Only the lines the
    // shadows cover are drawn again and averaged (all lines outside mode 0).
    static constexpr int kObjHeight[4][4] = {{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}, {8, 8, 8, 8}};
    int lo = 160, hi = 0;
    const auto cover = [&](std::uint16_t a0, std::uint16_t a1, int y) {
        int h = kObjHeight[a0 >> 14][a1 >> 14];
        if (a0 & 0x0200) h *= 2;   // affine double size
        lo = std::min(lo, std::max(0, y));
        hi = std::max(hi, std::min(160, y + h));
    };
    std::memcpy(blend_.data(), first, blend_.size());
    oam_alt_ = oam_out_;
    for (unsigned i = 0; i < 128; ++i) {
        if (!snap_shadow_now_[i]) continue;
        const Obj o = obj(oam_out_.data(), i);
        cover(o.a0, o.a1, o.y);
        put16(&oam_alt_[i * 8], 0x0200);
    }
    unsigned slot = 128;
    for (const Ghost& g : snap_shadow_prev_) {
        while (slot > 0 && (u16(&oam_alt_[(slot - 1) * 8]) & 0x0300) != 0x0200) --slot;
        if (slot == 0) break;
        --slot;
        int ox = 0, oy = 0, sx = 0, sy = 0;
        if (g.call >= 0) {
            shift_of(snap_motion_, g.call, back, ox, oy);
            sx = snap_motion_[g.call].step_x;
            sy = snap_motion_[g.call].step_y;
        }
        const int x = g.x + sx + ox, y = g.y + sy + oy;
        put16(&oam_alt_[slot * 8], static_cast<std::uint16_t>((g.a0 & 0xFF00) | (y & 0xFF)));
        put16(&oam_alt_[slot * 8 + 2], static_cast<std::uint16_t>((g.a1 & 0xFE00) | (x & 0x1FF)));
        put16(&oam_alt_[slot * 8 + 4], g.a2);
        cover(g.a0, g.a1, (y & 0xFF) >= 160 ? (y & 0xFF) - 256 : (y & 0xFF));
    }
    if (!all_regular) {
        lo = 0;
        hi = 160;
    }
    drawn_ = blend_.data();
    if (lo >= hi) return drawn_;
    const std::uint8_t* second = draw(oam_alt_.data(), static_cast<unsigned>(lo), static_cast<unsigned>(hi));
    for (std::size_t k = static_cast<std::size_t>(lo) * 240 * 3; k < static_cast<std::size_t>(hi) * 240 * 3; ++k) {
        blend_[k] = static_cast<std::uint8_t>((blend_[k] + second[k] + 1) >> 1);
    }
    return drawn_;
}

InterpPool::InterpPool(unsigned threads) {
    for (unsigned i = 0; i < threads; ++i) threads_.emplace_back([this] { work(); });
}

InterpPool::~InterpPool() {
    {
        std::lock_guard<std::mutex> hold(lock_);
        stop_ = true;
    }
    wake_.notify_all();
    for (std::thread& t : threads_) t.join();
}

void InterpPool::run_erased(unsigned count, void (*fn)(void*, unsigned), void* ctx) {
    if (count == 0) return;
    std::unique_lock<std::mutex> hold(lock_);
    fn_ = fn;
    ctx_ = ctx;
    count_ = count;
    next_ = 0;
    finished_ = 0;
    failure_ = nullptr;
    ++round_;
    wake_.notify_all();
    while (next_ < count_) {   // the calling thread helps
        const unsigned i = next_++;
        hold.unlock();
        std::exception_ptr failure;
        try {
            fn(ctx, i);
        } catch (...) {
            failure = std::current_exception();
        }
        hold.lock();
        if (failure && !failure_) failure_ = failure;
        ++finished_;
    }
    // Every job ends before the caller's job object goes away, even after a throw.
    done_.wait(hold, [&] { return finished_ == count_; });
    fn_ = nullptr;
    if (failure_) std::rethrow_exception(std::exchange(failure_, nullptr));
}

void InterpPool::work() {
    std::uint64_t seen = 0;
    std::unique_lock<std::mutex> hold(lock_);
    for (;;) {
        wake_.wait(hold, [&] { return stop_ || (round_ != seen && fn_ && next_ < count_); });
        if (stop_) return;
        seen = round_;
        while (fn_ && next_ < count_) {
            const unsigned i = next_++;
            auto* fn = fn_;
            void* ctx = ctx_;
            hold.unlock();
            std::exception_ptr failure;
            try {
                fn(ctx, i);
            } catch (...) {
                failure = std::current_exception();
            }
            hold.lock();
            if (failure && !failure_) failure_ = failure;
            if (++finished_ == count_) done_.notify_all();
        }
    }
}

BackgroundJob::BackgroundJob() : thread_([this] { work(); }) {}

BackgroundJob::~BackgroundJob() {
    {
        std::lock_guard<std::mutex> hold(lock_);
        stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

void BackgroundJob::start(std::function<void()> job) {
    {
        std::lock_guard<std::mutex> hold(lock_);
        job_ = std::move(job);
        failure_ = nullptr;
        pending_ = true;
    }
    wake_.notify_one();
}

bool BackgroundJob::done() {
    std::lock_guard<std::mutex> hold(lock_);
    return !pending_;
}

void BackgroundJob::finish() {
    std::unique_lock<std::mutex> hold(lock_);
    done_cv_.wait(hold, [&] { return !pending_; });
    if (failure_) std::rethrow_exception(std::exchange(failure_, nullptr));
}

void BackgroundJob::work() {
    std::unique_lock<std::mutex> hold(lock_);
    for (;;) {
        wake_.wait(hold, [&] { return stop_ || (pending_ && job_); });
        if (stop_) return;
        std::function<void()> job = std::move(job_);
        job_ = nullptr;
        hold.unlock();
        std::exception_ptr failure;
        try {
            job();
        } catch (...) {
            failure = std::current_exception();
        }
        hold.lock();
        failure_ = failure;
        pending_ = false;
        done_cv_.notify_all();
    }
}

}  // namespace fsr
