// fs_rip.h — records songs and sounds of the player's own ROM to WAV files, by
// starting them on a running GBA between two frames. Nothing of it is shipped:
// the files are made on the player's PC. Off unless FSR_RIP is set (fs_sounds.h sets it).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gba {
class GbaBus;
}

namespace fsr::rip {

class Recorder {
public:
    Recorder();
    bool active() const { return next_ < jobs_.size(); }
    // After each frame of the GBA that records; takes its audio.
    void frame(gba::GbaBus& bus, unsigned tick);

private:
    struct Job {
        int id;
        int frames;
    };
    static constexpr unsigned kWarmUp = 200;    // the game brings the sound driver up
    static constexpr int kSettle = 30;         // what rang before dies away
    std::string folder_;
    std::vector<Job> jobs_;
    std::size_t next_ = 0;
    int at_ = 0;
    bool started_ = false;
    std::vector<std::int16_t> samples_;
};

}  // namespace fsr::rip
