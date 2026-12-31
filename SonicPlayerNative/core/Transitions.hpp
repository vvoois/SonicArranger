#pragma once

#include "Replay.hpp"
#include <algorithm>
#include <cstdint>
#include <deque>
#include <memory>
#include <stdexcept>
#include <vector>

namespace sa {

// A gain of 65536 represents unity in Q16 fixed point. No floating-point
// arithmetic is used by the transition layer; replay itself is unchanged.
constexpr int GainOne = 65536;

struct GainRamp {
    int value = GainOne, from = GainOne, target = GainOne;
    uint32_t length = 0, position = 0;

    void set(int g, uint32_t frames) {
        if (g < 0 || g > GainOne)
            throw std::invalid_argument("Invalid gain");
        from = value;
        target = g;
        length = frames;
        position = 0;
        if (!frames) value = g;
    }

    // The last output frame reaches the target exactly. Retargeting starts
    // from the last emitted gain, rather than jumping back to the old origin.
    int step() {
        if (position < length) {
            ++position;
            value = int((int64_t(from) * (length - position) +
                         int64_t(target) * position) / length);
        }
        return value;
    }

    bool finished() const { return position == length; }
};

inline int16_t ScalePcm(int16_t value, int gain) {
    return static_cast<int16_t>(int64_t(value) * gain / GainOne);
}

// Complementary linear weights sum to unity. Their convex combination
// cannot overflow PCM16, even when both input samples are full scale.
inline int16_t CrossPcm(int16_t a, int16_t b, int incoming) {
    return static_cast<int16_t>((int64_t(a) * (GainOne - incoming) +
                                 int64_t(b) * incoming) / GainOne);
}

// Shared desktop/native player transition mixer. Each deck owns an independent
// replay state. The original signed PCM8 output is promoted to PCM16 before
// applying fades. Nothing here modifies instruments, envelopes or SA data.
// Calls must be serialized. Buffers allocate: use a host render/worker thread,
// not a hard-real-time callback. One next deck may be queued at a time.
class TransitionMixer {
public:
    using Engine = std::shared_ptr<Player>;

    // Absolute output frame offsets, used by the UI to follow the audible
    // deck rather than the render-ahead position of its replay engine.
    struct Switch {
        Engine engine;
        uint64_t start, at;  // incoming first frame, promotion frame
    };

    Engine current, next;
    GainRamp gain;
    uint64_t emitted = 0;
    bool repeat = false;
    std::deque<Switch> switches;

    explicit TransitionMixer(Engine e) : current(std::move(e)) {
        if (!current) throw std::invalid_argument("No replay engine");
        channels = current->Channels;
        rate = current->SampleRate;
    }

    bool busy() const { return bool(next) || terminal || crossing || stopping; }

    // Replace an unstarted automatic plan without discarding the decoded
    // outgoing PCM tail. Its first sample is still the next output frame.
    bool inOverlap() const { return crossing; }
    bool hasIncoming() const { return bool(next); }
    bool cancelScheduled() {
        if (crossing || stopping) return false;
        next.reset();
        terminal = autoEnd = incomingEnded = false;
        requested = 0;
        return true;
    }

    bool setScheduledDuration(uint32_t frames) {
        if (crossing || stopping || (!next && !terminal) || frames > uint32_t(rate)*30u)
            return false;
        requested = frames;
        return true;
    }

    // User-directed navigation starts at the next output frame, including
    // when an earlier overlap or fade-stop is already running. In that case
    // freeze the old MIX (not just one of its decks) for the new fade length.
    // This bounded PCM snapshot avoids discontinuities and unbounded nesting
    // of replay engines when the user repeatedly presses Next. The host must
    // collect existing promotion events before calling this method.
    void queueImmediate(Engine e, uint32_t frames) {
        if (!e || e == current || e == next || e->Channels != channels ||
            e->SampleRate != rate || frames > uint32_t(rate)*30u)
            throw std::invalid_argument("Invalid immediate transition");
        if (!switches.empty())
            throw std::logic_error("Collect previous switch events first");
        if (!cancelScheduled()) {
            const uint64_t origin = emitted;
            std::vector<int16_t> outgoing;
            render(outgoing, frames);
            // These are previewed samples, not yet submitted to the device.
            // Any old promotion within this snapshot is superseded by e.
            emitted = origin;
            switches.clear();
            tail.assign(outgoing.begin(), outgoing.end());
            next.reset();
            ended = true;
            incomingEnded = autoEnd = terminal = crossing = stopping = false;
            requested = crossLength = crossPos = 0;
            gain = GainRamp{}; // snapshot already contains its old master gain
        }
        queue(std::move(e), frames, false);
    }

    void queue(Engine e, uint32_t frames, bool automatic) {
        if (busy() || !e || e == current || e->Channels != channels ||
            e->SampleRate != rate || frames > uint32_t(rate) * 30u)
            throw std::invalid_argument("Invalid or busy transition");
        next = std::move(e);
        requested = frames;
        autoEnd = automatic;
        incomingEnded = false;
        repeat = false;
    }

    void fadeAtEnd(uint32_t frames) {
        if (busy() || frames > uint32_t(rate) * 30u)
            throw std::invalid_argument("Invalid or busy transition");
        terminal = true;
        requested = frames;
        autoEnd = true;
        repeat = false;
    }

    void fadeStop(uint32_t frames) {
        // If a mix is already audible, preserve it and ramp the whole mix
        // down. Otherwise discard the queued incoming deck immediately.
        if (!crossing) {
            next.reset();
            terminal = false;
            autoEnd = false;
            incomingEnded = false;
        }
        gain.set(0, frames);
        stopping = true;
    }

    // Pull up to 'frames' interleaved output frames. A short result means
    // playback ended (or faded to a stop). The caller owns device buffering.
    void render(std::vector<int16_t>& out, uint32_t frames, bool stopAtSwitch = false) {
        out.clear();
        out.reserve(size_t(frames) * channels);
        const size_t initialSwitches = switches.size();
        while (out.size() / channels < frames) {
            if (stopping && gain.finished()) break;
            const unsigned remaining = frames - unsigned(out.size() / channels);
            if (!crossing) {
                if ((next || terminal) && autoEnd) {
                    // Retain a sliding tail of requested frames. Once EOF
                    // is observed, the actual tail (not an estimated song
                    // duration) is the material to fade or crossfade.
                    fillTail(size_t(requested + remaining) * channels, false);
                    if (!ended || tail.size() / channels > requested) {
                        unsigned n = unsigned(std::min<size_t>(remaining,
                            tail.size() / channels - (ended ? requested : 0)));
                        if (!ended)
                            n = std::min(n, unsigned(tail.size() / channels - requested));
                        if (n) { emitTail(out, n); continue; }
                    }
                    if (!ended) continue;
                    begin(std::min<unsigned>(requested, unsigned(tail.size() / channels)));
                } else if (next) {
                    begin(requested);
                } else {
                    fillTail(size_t(remaining) * channels, repeat);
                    unsigned n = unsigned(std::min<size_t>(remaining, tail.size() / channels));
                    if (!n) break;
                    emitTail(out, n);
                    continue;
                }
                if (!crossing) {
                    if (stopAtSwitch && switches.size() != initialSwitches) break;
                    continue;
                }
            }

            unsigned n = std::min(remaining, crossLength - crossPos);
            if (stopping) n = std::min(n, gain.length - gain.position);
            if (!autoEnd) fillTail(size_t(n) * channels, false);
            std::vector<int16_t> incoming;
            if (next && !incomingEnded) {
                read(next, incoming, n, false);
                if (incoming.size() / channels < n) incomingEnded = true;
            }
            // Apply one identical gain pair to all channels of each frame.
            // A deck that ends early contributes silence to the rest of the
            // overlap. This also implements fade-out with no incoming deck.
            for (unsigned f = 0; f < n; ++f) {
                const int g = int(uint64_t(++crossPos) * GainOne / crossLength);
                const int master = gain.step();
                for (int c = 0; c < channels; ++c) {
                    int16_t a = 0, b = 0;
                    if (!tail.empty()) { a = tail.front(); tail.pop_front(); }
                    const size_t k = size_t(f) * channels + c;
                    if (k < incoming.size()) b = incoming[k];
                    out.push_back(ScalePcm(CrossPcm(a, b, g), master));
                }
                ++emitted;
            }
            if (crossPos == crossLength) {
                promote();
                if (stopAtSwitch && switches.size() != initialSwitches) break;
            }
        }
    }

private:
    int channels, rate;
    bool ended = false, incomingEnded = false, autoEnd = false;
    bool terminal = false, crossing = false, stopping = false;
    uint32_t requested = 0, crossLength = 0, crossPos = 0;
    uint64_t incomingStart = 0;
    std::deque<int16_t> tail;

    static void read(const Engine& e, std::vector<int16_t>& out, unsigned n, bool loop) {
        while (n) {
            auto b = e->Read(loop, int(std::min<unsigned>({n, unsigned(e->SampleRate), 4096u})));
            unsigned got = unsigned(b.size() / e->Channels);
            for (int i = 0; i < b.size(); ++i) out.push_back(int16_t(S8(b[i]) * 256));
            if (!got) break;
            n -= got;
        }
    }

    void fillTail(size_t wanted, bool loop) {
        while (!ended && tail.size() < wanted) {
            unsigned n = unsigned(std::min<size_t>((wanted - tail.size()) / channels, 4096u));
            if (!n) break;
            std::vector<int16_t> data;
            read(current, data, n, loop);
            tail.insert(tail.end(), data.begin(), data.end());
            if (data.size() / channels < n) ended = true;
        }
    }

    void emitTail(std::vector<int16_t>& out, unsigned n) {
        for (unsigned f = 0; f < n; ++f) {
            if (stopping && gain.finished()) break;
            const int g = gain.step();
            for (int c = 0; c < channels; ++c) {
                out.push_back(ScalePcm(tail.front(), g));
                tail.pop_front();
            }
            ++emitted;
        }
    }

    void begin(unsigned n) {
        crossLength = n;
        crossPos = 0;
        incomingStart = emitted;
        crossing = true;
        if (!n) promote(); // zero duration = gapless deck change
    }

    void promote() {
        tail.clear();
        crossing = false;
        autoEnd = false;
        terminal = false;
        if (next) {
            current = std::move(next);
            ended = incomingEnded;
            incomingEnded = false;
            switches.push_back({current, incomingStart, emitted});
        } else {
            ended = true;
        }
    }
};

} // namespace sa
