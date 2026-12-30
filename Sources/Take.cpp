#include "Take.hpp"
#include <chrono>
#include <filesystem>
#include <sstream>
namespace ad {
static void little(std::ostream &o, uint32_t x, int n) {
    for (int i = 0; i < n; i++)
        o.put(char(x >> (i * 8)));
}
static void big(std::ostream &o, uint32_t x, int n) {
    for (int i = n - 1; i >= 0; i--)
        o.put(char(x >> (i * 8)));
}
static void wave(std::ofstream &o, int rate, int channels, int64_t frames) {
    uint32_t size = frames * 3 * channels;
    o.seekp(0);
    o << "RIFF";
    little(o, size + 36, 4);
    o << "WAVEfmt ";
    little(o, 16, 4);
    little(o, 1, 2);
    little(o, channels, 2);
    little(o, rate, 4);
    little(o, rate * channels * 3, 4);
    little(o, channels * 3, 2);
    little(o, 24, 2);
    o << "data";
    little(o, size, 4);
}
static void vlq(std::ostream &out, uint32_t n) {
    if (n >> 7)
        vlq(out, n >> 7);
    out.put(char((n & 127) | 0x80));
}
static void delta(std::ostream &out, uint32_t n) {
    if (n >> 7)
        vlq(out, n >> 7);
    out.put(char(n & 127));
}
static void pcm(std::ostream &out, float x) {
    little(out, int32_t(std::round(clamp(x, -1.f, 1.f) * 8388607)), 3);
}
bool Take::start(const std::string &dir, int sampleRate, float bpm) {
    if (worker.joinable())
        return false;
    path = dir + "/";
    std::error_code err;
    for (const auto *f : {"Guitar.wav", "Drums.wav", "Drums.mid"})
        if (std::filesystem::exists(path + f, err) || err)
            return false;
    di.open(path + "Guitar.wav", std::ios::binary);
    drums.open(path + "Drums.wav", std::ios::binary);
    if (!di || !drums) {
        di.close();
        drums.close();
        return false;
    }
    audio.reset();
    hits.reset();
    origin = -1;
    lost = 0;
    length = 0;
    done = false;
    ok = true;
    rate = sampleRate;
    tempo = bpm;
    worker = std::thread([this] { consume(); });
    enabled = true;
    return true;
}
bool Take::stop() {
    if (!worker.joinable())
        return true;
    enabled = false;
    while (writing)
        std::this_thread::yield();
    done = true;
    worker.join();
    return ok && !lost;
}
void Take::consume() {
    wave(di, rate, 1, 0);
    wave(drums, rate, 2, 0);
    std::vector<Hit> events;
    int64_t frames = 0;
    for (;;) {
        bool final = done;
        Frame f;
        while (audio.pop(f)) {
            if (frames >= 715827870 || !di || !drums) {
                ok = false;
                ++lost;
                break;
            }
            pcm(di, f.input);
            pcm(drums, f.l);
            pcm(drums, f.r);
            ++frames;
        }
        length = frames;
        Hit h;
        while (hits.pop(h)) {
            events.push_back(h);
            h.frame += rate / 50;
            h.velocity = 0;
            events.push_back(h);
        }
        if (final || !ok)
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    wave(di, rate, 1, frames);
    wave(drums, rate, 2, frames);
    di.close();
    drums.close();
    // A constant tick scale keeps MIDI transients aligned to the original
    // take, even if the live clock changes tempo.
    std::stable_sort(events.begin(), events.end(), [](Hit a, Hit b) { return a.frame < b.frame; });
    std::ostringstream track;
    uint32_t micros = std::lround(60e6 / tempo);
    track.write("\0\xff\x51\x03", 4);
    big(track, micros, 3);
    int64_t last = 0;
    for (auto h : events) {
        int64_t tick = std::llround(h.frame * 960e6 / (rate * double(micros)));
        delta(track, tick - last);
        last = tick;
        track.put(h.velocity ? char(0x99) : char(0x89));
        track.put(notes[h.drum]);
        track.put(h.velocity);
    }
    track.write("\0\xff\x2f\0", 4);
    auto bytes = track.str();
    std::ofstream file(path + "Drums.mid", std::ios::binary);
    file << "MThd";
    big(file, 6, 4);
    big(file, 0, 2);
    big(file, 1, 2);
    big(file, 960, 2);
    file << "MTrk";
    big(file, bytes.size(), 4);
    file << bytes;
    file.close();
    ok = ok && file && di && drums;
}
} // namespace ad
