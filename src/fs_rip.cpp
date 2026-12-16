#include "fs_rip.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <sstream>

#include "gba_bus.h"

// The ROM's m4a (MusicPlayer2000) song table, and the two structures a song is
// started through. Offsets are the sound driver's public layout; the table
// addresses are AZLE's (m4aSongNumStart at 0x08134708 reads them).
namespace fsr::rip {
namespace {

constexpr std::uint32_t kPlayers = 0x083C3A3Cu;    // {info, tracks, count}, 12 bytes each
constexpr std::uint32_t kSongs = 0x083C3BBCu;      // {header, player, player}, 8 bytes each
constexpr std::uint32_t kSoundInfoPtr = 0x03007FF0u;
constexpr std::uint32_t kIdent = 0x68736D53u;      // "Smsh"
constexpr std::uint32_t kPause = 0x80000000u;
constexpr std::uint32_t kTrackSize = 0x50u;

std::uint32_t players_count() { return (kSongs - kPlayers) / 12; }

// What MPlayStart does, written from outside between two frames.
bool start_song(gba::GbaBus& bus, int id) {
    const std::uint32_t header = bus.read32(kSongs + 8u * static_cast<std::uint32_t>(id));
    const std::uint32_t player = bus.read16(kSongs + 8u * static_cast<std::uint32_t>(id) + 4);
    if (header < 0x08000000u || player >= players_count()) return false;
    const std::uint32_t info = bus.read32(kPlayers + 12 * player);
    const std::uint32_t tracks = bus.read32(kPlayers + 12 * player + 4);
    const std::uint32_t capacity = bus.read8(kPlayers + 12 * player + 8);
    if (bus.read32(info + 0x34) != kIdent) return false;   // the driver is not up
    const std::uint32_t count = bus.read8(header);
    if (count == 0 || count > 16) return false;

    bus.write32(info + 0x34, kIdent + 1);
    bus.write32(info + 0x00, header);
    bus.write32(info + 0x04, 0);                                  // status
    bus.write8(info + 0x09, bus.read8(header + 2));               // priority
    bus.write32(info + 0x0C, 0);                                  // clock
    bus.write16(info + 0x1C, 150);                                // tempo
    bus.write16(info + 0x1E, 0x100);
    bus.write16(info + 0x20, 150);
    bus.write16(info + 0x22, 0);
    bus.write16(info + 0x24, 0);                                  // no fade
    bus.write32(info + 0x30, bus.read32(header + 4));             // voices
    for (std::uint32_t i = 0; i < capacity; ++i) {
        const std::uint32_t track = tracks + kTrackSize * i;
        bus.write32(track + 0x20, 0);                             // its channels
        if (i < count) {
            bus.write8(track + 0x00, 0xC0);                       // exists, to be started
            bus.write32(track + 0x40, bus.read32(header + 8 + 4 * i));
        } else {
            bus.write8(track + 0x00, 0);
        }
    }
    bus.write32(info + 0x34, kIdent);
    return true;
}

// Every player but `keep` paused, and no note left ringing when `silence`.
void quiet_others(gba::GbaBus& bus, int keep, bool silence) {
    const std::uint32_t mine =
        keep < 0 ? ~0u : bus.read16(kSongs + 8u * static_cast<std::uint32_t>(keep) + 4);
    for (std::uint32_t p = 0; p < players_count(); ++p) {
        const std::uint32_t info = bus.read32(kPlayers + 12 * p);
        if (p != mine && bus.read32(info + 0x34) == kIdent) {
            bus.write32(info + 0x04, bus.read32(info + 0x04) | kPause);
        }
    }
    if (!silence) return;
    const std::uint32_t sound = bus.read32(kSoundInfoPtr);
    if (sound < 0x02000000u || sound >= 0x04000000u) return;
    for (std::uint32_t c = 0; c < 12; ++c) bus.write8(sound + 0x50 + 0x40 * c, 0);
    const std::uint32_t cgb = bus.read32(sound + 0x1C);
    if (cgb >= 0x02000000u && cgb < 0x04000000u) {
        for (std::uint32_t c = 0; c < 4; ++c) bus.write8(cgb + 0x40 * c, 0);
    }
}

void put(std::ofstream& out, std::uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) out.put(static_cast<char>((value >> (8 * i)) & 0xFF));
}

bool write_wav(const std::string& path, const std::vector<std::int16_t>& samples,
               std::uint32_t rate) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    const std::uint32_t bytes = static_cast<std::uint32_t>(samples.size() * 2);
    out.write("RIFF", 4);
    put(out, 36 + bytes, 4);
    out.write("WAVEfmt ", 8);
    put(out, 16, 4);
    put(out, 1, 2);          // PCM
    put(out, 1, 2);          // mono
    put(out, rate, 4);
    put(out, rate * 2, 4);
    put(out, 2, 2);
    put(out, 16, 2);
    out.write("data", 4);
    put(out, bytes, 4);
    out.write(reinterpret_cast<const char*>(samples.data()), bytes);
    return out.good();
}

}  // namespace

Recorder::Recorder() {
    const char* text = std::getenv("FSR_RIP");   // "folder|id:frames,id:frames,..."
    if (!text || !*text) return;
    const std::string value = text;
    const std::size_t bar = value.find('|');
    if (bar == std::string::npos) return;
    folder_ = value.substr(0, bar);
    std::stringstream in(value.substr(bar + 1));
    for (std::string item; std::getline(in, item, ',');) {
        int id = -1, frames = 0;
        if (std::sscanf(item.c_str(), "%d:%d", &id, &frames) == 2 && id >= 0 && frames > 0) {
            jobs_.push_back({id, frames});
        }
    }
}

void Recorder::frame(gba::GbaBus& bus, unsigned tick) {
    if (!active() || tick < kWarmUp) {
        bus.audio().discard_output();
        return;
    }
    const Job& job = jobs_[next_];
    if (at_ == 0) {
        quiet_others(bus, job.id, true);
    } else if (at_ == kSettle) {
        bus.audio().discard_output();
        samples_.clear();
        started_ = start_song(bus, job.id);
        if (!started_) std::fprintf(stderr, "[fsr] rip: song %d not started\n", job.id);
    }
    quiet_others(bus, job.id, false);
    std::int16_t chunk[4096];
    while (const std::size_t n = bus.audio().drain_samples(chunk, 4096)) {
        if (at_ >= kSettle) samples_.insert(samples_.end(), chunk, chunk + n);
    }
    if (++at_ < kSettle + job.frames) return;
    int peak = 0;
    for (const std::int16_t s : samples_) peak = std::max(peak, std::abs(static_cast<int>(s)));
    char name[32];
    std::snprintf(name, sizeof(name), "/song%03d.wav", job.id);
    // Under another name until it is whole: the launcher reads these as they appear.
    const std::string done = folder_ + name, part = done + ".part";
    // A silent one is not kept: it would never be recorded again.
    std::error_code ec;
    if (started_ && peak > 0) {
        if (write_wav(part, samples_, bus.audio().sample_rate())) std::filesystem::rename(part, done, ec);
        else ec = std::make_error_code(std::errc::io_error);
        if (ec) std::fprintf(stderr, "[fsr] rip: cannot write %s\n", done.c_str());
    }
    std::fprintf(stderr, "[fsr] rip: song %d, %zu samples at %u Hz, peak %d\n", job.id,
                 samples_.size(), bus.audio().sample_rate(), peak);
    at_ = 0;
    ++next_;
}

}  // namespace fsr::rip
