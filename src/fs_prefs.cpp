#include "fs_prefs.h"

#include <fstream>
#include <system_error>

namespace fsr::prefs {
namespace {

std::string trim(const std::string& s) {
    const std::size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    return s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}

// A decimal number in [low, high], or false.
bool number(const std::string& text, int low, int high, int& out) {
    if (text.empty() || text.size() > 3) return false;
    int value = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') return false;
        value = value * 10 + (c - '0');
    }
    if (value < low || value > high) return false;
    out = value;
    return true;
}

// "none" gives -1 (kNoPad, and "nobody" for the keyboard); N in 1..high gives N - 1.
bool position(const std::string& text, int high, int& out) {
    if (text == "none") {
        out = -1;
        return true;
    }
    int value = 0;
    if (!number(text, 1, high, value)) return false;
    out = value - 1;
    return true;
}

std::string position_text(int value) {
    return value < 0 ? std::string("none") : std::to_string(value + 1);
}

}  // namespace

void load(const std::filesystem::path& file, LocalPlan& plan) {
    std::ifstream in(file);
    if (!in) return;
    const auto pads_before = plan.pad;
    const int keyboard_before = plan.keyboard;
    std::string line;
    while (std::getline(in, line)) {
        line = line.substr(0, line.find_first_of("#;"));
        const std::size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        const std::string key = trim(line.substr(0, equals));
        const std::string value = trim(line.substr(equals + 1));
        if (key == "players") {
            number(value, 2, kLocalMaxPlayers, plan.players);
        } else if (key == "keyboard") {
            position(value, kLocalMaxPlayers, plan.keyboard);
        } else if (key == "scale") {
            if (value == "fit" || value == "integer") plan.integer_scale = value == "integer";
        } else if (key == "pixels") {
            if (value == "sharp" || value == "smooth") plan.soft_pixels = value == "smooth";
        } else if (key == "fps") {
            if (value == "on" || value == "off") plan.fps = value == "on";
        } else if (key == "view") {
            if (value == "3:2" || value == "16:9") plan.wide = value == "16:9";
        } else if (key == "smooth") {
            if (value == "on" || value == "off") plan.smooth = value == "on";
        } else if (key == "smooth_hz") {
            if (value == "auto") plan.smooth_hz = 0;
            else number(value, 61, 999, plan.smooth_hz);
        } else if (key == "speed") {
            if (value == "original" || value == "60") plan.tick60 = value == "60";
        } else if (key.size() == 4 && key.compare(0, 3, "pad") == 0 && key[3] >= '1' &&
                   key[3] < '1' + kLocalMaxPlayers) {
            position(value, kMaxPadPosition, plan.pad[key[3] - '1']);
        }
    }
    // Checked once everything is read: the keys may come in any order.
    if (plan.keyboard >= plan.players) plan.keyboard = keyboard_before;
    for (int a = 0; a < kLocalMaxPlayers; ++a) {
        for (int b = a + 1; b < kLocalMaxPlayers; ++b) {
            if (plan.pad[a] != kNoPad && plan.pad[a] == plan.pad[b]) {
                plan.pad = pads_before;
                return;
            }
        }
    }
}

bool save(const std::filesystem::path& file, const LocalPlan& plan, std::string* error) {
    std::filesystem::path temporary = file;
    temporary += ".tmp";
    std::error_code ec;
    {
        std::ofstream out(temporary, std::ios::trunc);
        out << "# FourSwordsRecomp: choices of the Multiplayer > Local page.\n"
               "# Delete this file to go back to the defaults.\n"
               "version = 1\n"
            << "players = " << plan.players << '\n';
        for (int p = 0; p < kLocalMaxPlayers; ++p) {
            out << "pad" << p + 1 << " = " << position_text(plan.pad[p]) << '\n';
        }
        out << "keyboard = " << position_text(plan.keyboard) << '\n'
            << "scale = " << (plan.integer_scale ? "integer" : "fit") << '\n'
            << "view = " << (plan.wide ? "16:9" : "3:2") << '\n'
            << "pixels = " << (plan.soft_pixels ? "smooth" : "sharp") << '\n'
            << "fps = " << (plan.fps ? "on" : "off") << '\n'
            << "smooth = " << (plan.smooth ? "on" : "off") << '\n'
            << "smooth_hz = " << (plan.smooth_hz ? std::to_string(plan.smooth_hz) : "auto") << '\n'
            << "speed = " << (plan.tick60 ? "60" : "original") << '\n';
        out.close();
        if (!out) {
            if (error) *error = "cannot write " + temporary.string();
            std::filesystem::remove(temporary, ec);
            return false;
        }
    }
    std::filesystem::rename(temporary, file, ec);
    if (ec) {
        if (error) *error = "cannot replace " + file.string() + ": " + ec.message();
        std::filesystem::remove(temporary, ec);
        return false;
    }
    return true;
}

namespace {

// Loads the file, lets `change` set some fields and writes it back.
template <typename Change>
bool store(const std::filesystem::path& file, const Change& change, std::string* error) {
    // A file that is there but cannot be read now is left alone: saving over it
    // would put the Local page's other choices back to the defaults.
    std::error_code ec;
    if (std::filesystem::exists(file, ec) && !std::ifstream(file)) {
        if (error) *error = "cannot read " + file.string();
        return false;
    }
    LocalPlan kept;
    load(file, kept);
    change(kept);
    return save(file, kept, error);
}

}  // namespace

bool store_picture(const std::filesystem::path& file, const LocalPlan& plan, std::string* error) {
    return store(file, [&](LocalPlan& kept) {
        kept.smooth = plan.smooth;
        kept.smooth_hz = plan.smooth_hz;
        kept.tick60 = plan.tick60;
    }, error);
}

bool store_view(const std::filesystem::path& file, const LocalPlan& plan, std::string* error) {
    return store(file, [&](LocalPlan& kept) {
        kept.integer_scale = plan.integer_scale;
        kept.wide = plan.wide;
        kept.soft_pixels = plan.soft_pixels;
        kept.fps = plan.fps;
    }, error);
}

bool save_session(const std::filesystem::path& file, const LocalPlan& plan) {
    std::ofstream out(file, std::ios::trunc | std::ios::binary);
    out << plan.players << ' ' << plan.keyboard << ' ' << plan.by_join << ' ' << plan.integer_scale << ' '
        << plan.wide << ' ' << plan.soft_pixels << ' ' << plan.fps << ' ' << plan.smooth << ' '
        << plan.smooth_hz << ' ' << plan.tick60 << '\n';
    for (int p = 0; p < kLocalMaxPlayers; ++p) {
        const Joined& joined = plan.joined[p];
        out << plan.file[p] << ' ' << plan.pad[p] << ' ' << static_cast<int>(joined.device) << ' '
            << joined.pad.light << '\n' << joined.pad.path << '\n' << joined.pad.guid << '\n';
    }
    out.close();
    return static_cast<bool>(out);
}

bool load_session(const std::filesystem::path& file, LocalPlan& plan) {
    std::ifstream in(file, std::ios::binary);
    LocalPlan read = plan;
    in >> read.players >> read.keyboard >> read.by_join >> read.integer_scale >> read.wide >>
        read.soft_pixels >> read.fps >> read.smooth >> read.smooth_hz >> read.tick60;
    for (int p = 0; p < kLocalMaxPlayers; ++p) {
        Joined& joined = read.joined[p];
        int device = -1;
        in >> read.file[p] >> read.pad[p] >> device >> joined.pad.light;
        if (!in || device < 0 || device > static_cast<int>(Device::Keyboard)) return false;
        joined.device = static_cast<Device>(device);
        in.ignore(1);
        std::getline(in, joined.pad.path);
        std::getline(in, joined.pad.guid);
    }
    if (!in || read.players < 2 || read.players > kLocalMaxPlayers) return false;
    plan = read;
    return true;
}

void apply_flags(const LocalFlags& flags, LocalPlan& plan) {
    if (!flags.scale.empty()) plan.integer_scale = flags.scale == "integer";
    if (!flags.view.empty()) plan.wide = flags.view == "16:9";
    if (!flags.keyboard.empty()) position(flags.keyboard, kLocalMaxPlayers, plan.keyboard);
}

}  // namespace fsr::prefs
