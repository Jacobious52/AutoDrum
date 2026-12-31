#include "Jam.hpp"
#include "Patterns.hpp"
#include <fstream>
#include <cstring>

uint16_t adKickPattern(int style) {
    return style >= 0 && style < ad::StyleCount ? ad::patterns::parts[style].bars[0] : 0;
}

namespace ad {
// Prepare a parallel attack layer once at the kit's native sample rate.
// Each hit gets its own envelope so ringing cymbals and rapid doubles
// cannot mask a new attack. Only the difference is mixed in at playback.
static void preparePunch(Sample &s, int drum) {
    if (drum != Kick && drum != Snare && !(drum >= High && drum <= Floor))
        return;
    constexpr double rate = 44100;
    bool kick = drum == Kick, snare = drum == Snare;
    double weight = kick ? 83 : snare ? 195 : (drum == Floor ? 85 : 120);
    double presence = kick ? 3650 : snare ? 4850 : 3200;
    s.punchDelta.resize(s.data.size());
    for (int ch = 0; ch < 2; ++ch) {
        Filter body, scoop, snap;
        body.setup(2, weight, .95, kick ? 2.6 : 3.2, rate);
        scoop.setup(2, kick ? 320 : 560, .85, -2.6, rate);
        snap.setup(2, presence, .85, kick ? 5.6 : 4.2, rate);
        float attack = 1, sustain = 1;
        const float decay = std::exp(-1 / (rate * (snare ? .012 : .017)));
        const float tail = std::exp(-1 / (rate * (kick ? .071 : .095)));
        for (int i = ch; i < 2 * s.length; i += 2) {
            float dry = s.data[i];
            float eq = snap.tick(scoop.tick(body.tick(dry)));
            float shaped = eq * (.60f + .51f * sustain + .64f * attack);
            s.punchDelta[i] = .90f * std::tanh(shaped / .90f) - dry;
            attack *= decay;
            sustain *= tail;
        }
    }
}

bool Kit::load(const char *file) {
    std::ifstream in(file, std::ios::binary);
    char h[4];
    if (!in.read(h, 4) || std::memcmp(h, "ADK1", 4))
        return false;
    for (int n = 0; n < Count * 8 - 2; ++n) {
        uint32_t v[4];
        if (!in.read((char *)v, sizeof v) || v[0] >= Count || v[1] > 1 ||
            v[2] >= (v[0] == Ride ? 3u : 4u) || v[3] < 64 || v[3] > 44100 * 6)
            return false;
        auto &s = sounds[v[0]][v[1]][v[2]];
        if (s.length)
            return false;
        s.length = v[3];
        std::vector<int16_t> raw(s.length * 2);
        if (!in.read((char *)raw.data(), raw.size() * 2))
            return false;
        s.data.resize(raw.size() + 2);
        for (size_t j = 0; j < raw.size(); j++)
            s.data[j] = raw[j] * (1.f / 32768);
        preparePunch(s, v[0]);
    }
    return true;
}

void Spectrum::reset(double sr) {
    ratio = std::max(1, int(std::round(sr / 6000.)));
    for (unsigned i = 0; i < n; ++i) {
        const double phase = 2 * M_PI * i / n;
        window[i] = float(2. / n * (1 - std::cos(phase)));
        if (i < bins)
            roots[i] = Complex(std::cos(phase), -std::sin(phase));
        reverse[i] = (reverse[i / 2] >> 1) | ((i & 1) * bins);
    }
}

float Spectrum::pitch(double sr) const {
    // Test periodicity once per picked note, using the same ~6 kHz ring
    // as the FFT. The loudest partial alone is often an octave or two
    // above the string. Only trust a clear repeating waveform.
    std::array<float, n> x;
    for (int i = 0; i < n; ++i)
        x[i] = history[(head + n + i) % (2 * n)];
    constexpr int maxLag = n / 2;
    std::array<float, maxLag + 1> similarity{};
    float best = 0;
    for (int lag = 3; lag <= maxLag; ++lag) {
        float cross = 0, power = 0;
        for (int j = lag; j < n; ++j) {
            cross += x[j] * x[j - lag];
            power += x[j] * x[j] + x[j - lag] * x[j - lag];
        }
        similarity[lag] = 2 * cross / (power + 1e-12f);
        best = std::max(best, similarity[lag]);
    }
    for (int lag = 4; lag < maxLag; ++lag) {
        const float s = similarity[lag];
        if (s >= std::max(.78f, .9f * best) && s > similarity[lag-1] && s >= similarity[lag+1])
            return float(sr / (ratio * lag));
    }
    return 0;
}

bool Spectrum::periodic(double sr, float confidence, double highest) const {
    // One cycle of a down-tuned string can fill an entire FFT window.
    // Check for a repeating waveform over two windows. Smart can limit
    // this to low notes. Chord recognition includes upper strings.
    const int first = int(sr / (ratio * highest));
    const int last = std::min(n + 16, int(sr / (ratio * 41.)));
    for (int lag = first; lag <= last; ++lag) {
        float cross = 0, power = 0;
        for (int i = lag; i < 2 * n; ++i) {
            const float a = history[(head + i) % (2 * n)];
            const float b = history[(head + i - lag) % (2 * n)];
            cross += a * b;
            power += a * a + b * b;
        }
        if (2 * cross > confidence * power)
            return true;
    }
    return false;
}

bool Spectrum::changed(float gate, bool sustained) {
    // A 21 ms trailing Hann window at ~6 kHz. Fixed-size radix-2 FFT, no
    // allocations, locks, trig or lookahead on the live audio thread.
    std::array<Complex, n> data;
    for (int i = 0; i < n; ++i)
        data[reverse[i]] = history[(head + n + i) % (2 * n)] * window[i];
    for (int width = 1; width < n; width *= 2) {
        for (int start = 0; start < n; start += 2 * width) {
            for (int i = 0; i < width; ++i) {
                auto &a = data[start + i], &b = data[start + i + width];
                const auto z = b * roots[i * (bins / width)];
                b = a - z;
                a += z;
            }
        }
    }
    // Keep peaks in 8 ms blocks. Ignore the newest two blocks so an
    // emerging attack is compared to the ringing strings before it.
    const int slot = cycle / 4;
    if (cycle % 4 == 0)
        peaks[slot].fill(0);
    cycle = (cycle + 1) % 20;
    const auto &old = peaks[(slot + 1) % 5];
    const auto &middle = peaks[(slot + 2) % 5];
    const auto &recent = peaks[(slot + 3) % 5];
    float body = 0, past = 0, base[2]{}, rise[2]{};
    tone = {};
    float loudest = 0;
    for (int i = 1; i < bins; ++i) {
        const float ref = std::max({old[i], middle[i], recent[i]});
        const float energy = std::norm(data[i]);
        tone.power += energy;
        if (i <= 3)
            tone.low += energy;
        if (i <= 2)
            tone.bass += energy;
        if (energy > loudest) {
            tone.peak = i;
            loudest = energy;
        }
        const float level = std::sqrt(energy);
        peaks[slot][i] = std::max(peaks[slot][i], level);
        const int band = i < 14 ? 0 : 1; // Split at roughly 650 Hz.
        if (band == 0) {
            body += level * level;
            past += ref * ref;
        }
        base[band] += ref;
        rise[band] += std::max(0.f, level - 1.15f * ref);
    }
    // A rearticulated chord can change harmonics at nearly constant
    // volume. A low muted stroke often has little new treble. Reject
    // isolated bright scrapes and the drop in energy at a string release.
    const float bass = rise[0] / (base[0] + 3 * gate);
    const float treble = rise[1] / (base[1] + 1.8f * gate);
    const bool chord = body > .70f * past && bass > .054f && treble > .065f;
    const bool changedPitch = sustained && body > .3f * past && bass > .075f && treble > .18f;
    const bool bassNote = body > 1.3f * past && bass > .17f && treble > .012f;
    return (chord || changedPitch || bassNote) && body > 2.5f * gate * gate && treble < 1.f + 2.f * bass &&
           rise[0] + rise[1] > .095f * (base[0] + base[1] + 6 * gate);
}

void Detector::reset(double sr) {
    *this = Detector{};
    spectrum.reset(sr);
    rate = sr;
    hop = std::round(sr * .0005);
    decay = std::exp(-hop / (sr * .009));
    avg = 1 - std::exp(-hop / (sr * .032));
    hp = 1 - std::exp(-2 * M_PI * 35 / sr);
    body = 1 - std::exp(-2 * M_PI * 1500 / sr);
    age = static_cast<int>(sr);
}

float Detector::tick(float x, float gate) {
    dc += hp * (x - dc);
    x -= dc;
    // Remember spectral evidence briefly. The fast path below can still
    // trigger on the first half-millisecond of a clear pick.
    if (spectrum.tick(x, gate, age > rate * .30f && age < rate) && age > .070f * rate)
        spectral = int(.003f * rate);
    float high = std::abs(x - low);
    // The second difference isolates very short, bright pick transients.
    float diff = std::abs(x - 2 * prev + prev2);
    prev2 = prev;
    prev = x;
    detail += diff * diff;
    bite = std::max(bite, diff * float(rate / 48000));
    low += body * (x - low);
    peak.level = std::max(peak.level, std::abs(x));
    peak.treble = std::max(peak.treble, high);
    if (++count < hop)
        return 0;
    count = 0;
    age = std::min(age + hop, (int)rate);
    // The slow bed resists hum and ringing, the faster release follows
    // the gaps between adjacent muted strokes. A broadband transient can
    // retrigger on top of a still-ringing low string.
    const float a = peak.level, b = peak.treble;
    recent = std::max(a, recent * (1 - avg * .72f));
    float v = 0;
    // A valley between strokes lets fast palm mutes through, even while
    // we'd normally be merging the individual strings of a single strum.
    if (env.level < bed.level * .55f)
        valley = int(.014 * rate);
    valley = std::max(0, valley - hop);
    if (age > rate * .057f && a > gate) {
        bool strong = a > std::max(env.level * 1.48f, bed.level * 2.22f) && b > gate * .12f;
        bool pick = b > std::max(env.treble * 1.63f, bed.treble * 2.05f) &&
                    b > std::max(gate * .22f, bed.level * .102f);
        // A short burst of high-frequency energy can reveal a softer
        // pick over a sustained note. Reject isolated peaks in hiss.
        float edgeRatio = detail > noise * 6.f ? 1.54f : 1.87f;
        bool scratch = bite > std::max(gate * .38f, edge * edgeRatio) &&
                       bite > bed.level * (a > bed.level * .90f ? .04f : .085f);
        // The pick touching a low string often makes a bright tick before
        // the note. Confirm the body of that attack before firing. A hard
        // transient still qualifies in the very first half-millisecond hop.
        if (strong || (pick && b > held.treble * 1.4f)) {
            if (candidate <= 0) {
                before = bed.level;
                priorPeak = held.level;
                onsetHigh = onsetEdge = 0;
            }
            candidate = int(rate * .003);
        }
        onsetHigh = std::max(onsetHigh, b);
        onsetEdge = std::max(onsetEdge, bite);
        const float bodyGate = std::max(before * (onsetHigh < .15f * a ? 2.24f : 2.52f),
                                        std::min(.032f, gate * 3.2f));
        // A slow low-frequency thump before the first stroke can be
        // louder than the threshold. Check its edge relative to its body.
        const bool articulate = age < rate * .5f || onsetEdge > a * .009f ||
                                (a > 5.25f * gate && (a > 3.f * before || onsetHigh > .18f * a));
        const bool confirmed = candidate > 0 && articulate && a > bodyGate &&
                               (onsetHigh > gate * .5f || a > gate * 4.f);
        const bool ringing = priorPeak > before * 1.90f && a < priorPeak * 1.14f &&
                             env.level > bed.level && age < .90f * rate;
        const bool separate = age > rate * .105f || valley ||
                              (a > 2.2f * env.level && a > held.level * 1.5f);

        // A metal pick can produce a very bright contact tick 30–50 ms
        // before the full note. Require support relative to the string,
        // so turning up the input alone won't turn that tick into a kick.
        const bool bright = candidate > 0 && bite > std::max(gate * .16f, before * .085f);
        const bool supported = a > bed.level * .85f && (a > held.level * .60f || bite > bed.level * .10f)
                               && (age > .105f * rate || a > bed.level * 1.25f);
        const bool edgePick = bright || (scratch && (bite > bed.level * .17f || supported));

        // Only supplement a ringing signal. After a long hold, require
        // a stable, audible bed so releasing a string doesn't retrigger.
        const bool sustained = age < rate || (bed.level > 1.6f * gate && held.level < 1.84f * bed.level);
        const bool newChord = spectral && a > .93f * bed.level && bed.level > gate * .88f &&
                              sustained && (age > rate * .135f || valley);
        if ((confirmed && separate && !ringing) || edgePick || newChord) {
            age = 0;
            candidate = 0;
            v = clamp(.67f + .105f * std::log2(std::max(a, b * 2) / gate), .58f, 1.f);
        }
    }
    spectral = std::max(0, spectral - hop);
    candidate = std::max(0, candidate - hop);
    env.level = std::max(env.level * decay, a);
    env.treble = std::max(env.treble * decay, b);
    bed.level += avg * (env.level - bed.level);
    bed.treble += avg * (env.treble - bed.treble);
    edge = std::max(edge * (1 - avg), bite);
    noise += avg * (detail - noise);
    detail = bite = 0;
    // Hold both peaks across one whole cycle of a low-tuned string.
    bucket.treble = std::max(bucket.treble, b);
    bucket.level = std::max(bucket.level, a);
    if ((life += hop) >= rate * .012f) {
        life = 0;
        older = previous;
        previous = bucket;
        bucket = {};
    }
    held.treble = std::max({older.treble, previous.treble, bucket.treble});
    held.level = std::max({older.level, previous.level, bucket.level});
    peak = {};
    return v;
}

void GuitarPhrase::attack(int64_t frame, double sr, double interval, float force) {
    spaced = interval > .36;
    quick = interval < .18;
    accentHold = !lead || interval > .85 ? 0 : std::max(0, accentHold - 1);
    if (interval > 1.45) {
        melody = lowNotes = muted = lastPeak = 0;
        ringingLow = false;
        lastPitch = 0;
    }
    envelope = {};
    observation = 0;
    peakPower = 0;
    velocity = force;
    answered = !lead;
    due = frame + std::lround(.016 * sr);
}

void GuitarPhrase::measure(Tone tone, double age) {
    recent[cursor] = tone.power;
    cursor = (cursor + 1) % recent.size();
    if (due >= 0 && age >= .012)
        envelope[age < .028 ? 0 : age < .040 ? 1 : age <= .052 ? 2 : 3].add(tone.power);
}

bool GuitarPhrase::continuous(float threshold) const {
    // Normalized energy over about 176 ms, including the spaces between
    // picks. A connected run carries more energy through those spaces
    // than a train of short, equally loud palm mutes.
    float sum = 0, squares = 0;
    for (float v : recent) {
        sum += v;
        squares += v * v;
    }
    return sum * sum > threshold * recent.size() * squares;
}

float GuitarPhrase::recentMean(size_t back, size_t length) const {
    float sum = 0;
    for (size_t i = 0; i < length; ++i)
        sum += recent[(cursor + recent.size() - 1 - back - i) % recent.size()];
    return sum / length;
}

bool GuitarPhrase::lowAccent(Tone tone, float gate) {
    // On a low solo, bass is already present. Give one kick to a fresh
    // stroke after a break, while the decay test decides whether to
    // resume following. A single loud lead note cannot start a burst.
    if (answered || accentHold || due < 0 || observation > 3 ||
        tone.power < 2 * gate * gate || tone.bass < .065f * tone.power ||
        tone.low < .15f * tone.power || tone.peak > 6)
        return false;
    // FFT hops are about 2 ms. A pick after a rest clears the preceding
    // 40 ms by 13 dB. A damping click can also precede a strong pick by
    // a few tens of milliseconds, with a brief trough between the two.
    bool fresh = observation <= 2 && tone.power > 20.f * recentMean(5, 20);
    if (!fresh && observation >= 2) {
        const float trough = recentMean(5, 5);
        fresh = tone.power > 3.f * trough && recentMean(14, 9) > 2.7f * trough;
    }
    if (fresh) {
        answered = true;
        accentHold = 4;
    }
    return fresh;
}

bool GuitarPhrase::bassAttack(Tone tone, float gate) {
    if (lowLead)
        return lowAccent(tone, gate);
    // Low E can arrive while the detector is still merging the strings
    // of the last lead attack. Listen for the low band to reappear after
    // a clear interval. Require two FFT frames, then disarm until
    // the bass actually disappears. A ringing note cannot keep firing.
    // If there was no pick, require a stronger return relative to the
    // player's own riff. This rejects scrapes just before the low hit.
    const float floor = gate * gate;
    const bool freshPick = due >= 0 && observation == 0;
    // A direct jump from a ringing high string to a low one can mask
    // the pick transient. Allow that handoff for about 25 ms.
    if (tone.peak > 5 && tone.power > std::max(4.f * floor, .12f * riffPower) &&
        tone.bass < .02f * tone.power)
        trebleFrames = 13;
    else if (trebleFrames)
        --trebleFrames;
    const float required = riffPower * (freshPick || trebleFrames ? .16f : .8f);
    if (tone.power < .28f * floor || tone.bass < .025f * tone.power) {
        clearFrames = std::min(clearFrames + 1, 10);
        bassFrames = 0;
    } else if (tone.power > std::max(2.f * floor, required) &&
               tone.bass > std::max(.65f * floor, .105f * tone.power) &&
               tone.low > .19f * tone.power && tone.low - tone.bass > .038f * tone.power &&
               tone.peak >= 2 && tone.peak <= 6 && tone.bass > .38f * tone.low) {
        if (clearFrames == 10 && ++bassFrames >= 2) {
            clearFrames = bassFrames = 0;
            answered = true;
            return true;
        }
    } else {
        bassFrames = 0;
    }
    return false;
}

bool GuitarPhrase::inspect(const Detector &detector, float gate, int64_t onset, double sr) {
    // Most notes only need the first four observations. If another
    // attack interrupts a longer decay measurement, start afresh.
    static constexpr double next[] = {.022, .032, .052};
    due = observation < 3 ? onset + std::lround(next[observation] * sr) : -1;
    ++observation;
    const Tone tone = detector.tone();
    const float floor = gate * gate * .32f;
    peakPower = std::max(peakPower, tone.power);
    if (observation <= 2) {
        // During a solo, let a convincing low attack sound immediately,
        // even off the grid. A single low accent needn't end the solo.
        const float weight = observation == 1 ? .12f : .072f;
        if (!answered && !lowLead && tone.power > floor && tone.bass > weight * tone.power &&
            tone.low > .15f * tone.power &&
            (lowNotes || (tone.peak <= 6 && tone.bass > .4f * tone.low))) {
            answered = true;
            return true;
        }
        return false;
    }
    if (observation == 3) {
        body = tone;
        return false;
    }
    if (observation == 5) {
        // Check the waveform before the next attack bleeds into this
        // window on a fast line. Keep listening for a muted tail.
        pitched = detector.periodicLow(.93f);
        due = onset + std::lround(.082 * sr);
        return false;
    }
    const float power = body.power + tone.power;
    if (power < floor) {
        melody = std::max(0, melody - 1);
        return false;
    }
    const float bass = (body.bass + tone.bass) / power;
    const float low = (body.low + tone.low) / power;
    const float pitch = detector.pitch();
    const bool high = pitch >= 170 || (bass < .028f && low < .13f);
    const bool lower = pitch < 155 && !high && low > .09f;
    // The first bin can be dominated by a single 40–65 Hz fundamental.
    // A 12 ms slice may then contain only half a cycle. Let its tail
    // confirm the decay even when the middle slice crosses a trough.
    const bool deep = lower && bass > .55f && body.peak == 1;
    const float start = std::max(envelope[0].mean(), envelope[1].mean());
    const float middle = envelope[2].mean();
    // Very fast notes can overlap the tail window or interrupt it before
    // 82 ms. In that case require a stable, pitched body across the first
    // three windows instead. The same test rejects a rapid muted pedal.
    const bool stable = std::min(envelope[0].mean(), envelope[1].mean()) > .73f * start;
    bool fastLine = false;
    if (observation == 4 && !spaced && lower && stable && middle < 1.16f * start) {
        const bool joined = continuous(.71f);
        const bool evenBody = envelope[0].mean() > .86f * start &&
                              envelope[1].mean() > .85f * start;
        fastLine = (joined && evenBody && middle > .46f * start) ||
                   ((quick || joined) && middle > .70f * start &&
                    detector.periodicLow(.78f));
    }
    if (observation == 4 && lower && !fastLine && middle > (deep ? .36f : .54f) * start) {
        due = onset + std::lround(.064 * sr);
        return false;
    }
    // Compare averaged power, not one FFT snapshot at a trough of the
    // string. Ignore sudden rises from another string joining a chord.
    const float sustain = envelope[3].mean() / (std::max(start, middle) + 1e-12f);
    // For the lowest fundamentals, average the three early windows to
    // reduce phase bias. Keep the peak test above for a rising second note.
    const float average = (envelope[0].mean() + envelope[1].mean() + middle) / 3;
    const float support = deep ? envelope[3].mean() / (average + 1e-12f) : sustain;
    // A softly muted, down-tuned string can still ring strongly at 52 ms.
    // A dying tail distinguishes it from a fast line whose next attack
    // is already filling the last FFT window.
    const bool delayedAttack = envelope[0].mean() < .50f * start;
    const bool taper = observation == 6 && (support < .60f || delayedAttack) &&
                       tone.power < .32f * peakPower;
    const bool heldPitch = support > .62f && pitched && middle < (deep ? 1.36f : 1.15f) * start;
    ringingLow = fastLine || (observation == 6 && !taper && sustain < 1.25f &&
                 ((lowLead && sustain > .39f && middle > .65f * start) || heldPitch));
    const bool shortNote = !ringingLow && (taper || tone.power < .45f * peakPower ||
                             (lower && (observation == 4 || sustain < .36f)));
    const bool ringing = tone.power >= .68f * peakPower;
    const bool heavy = !ringingLow && bass > .065f && low > .14f && (shortNote || pitch < 115);
    const bool moving = pitch && lastPitch ? std::abs(pitch - lastPitch) > .055f * lastPitch
                                          : lastPeak && std::abs(lastPeak - body.peak) >= 2;
    lastPitch = pitch;
    lastPeak = body.peak;
    if (!lead && heavy) {
        // Don't let a single hard stroke set the threshold for soft ones.
        riffPower = riffPower ? .78f * riffPower + .22f * std::min(peakPower, riffPower * 3)
                              : peakPower;
    }
    // Repetitive damped strokes can be higher up the neck. A lone
    // harmonic or octave accent in a chug pattern is still a riff.
    muted = shortNote && !moving ? std::min(muted + 1, 3) : 0;
    if (ringingLow && spaced && melody < 2)
        ++melody;
    else if (ringingLow || (high && ringing))
        melody += 2;
    else if (!shortNote && (high || (pitch >= 115 && moving)))
        ++melody;
    else
        melody = std::max(0, melody - (heavy ? 4 : 1));
    if (!lead && melody >= 4) {
        lead = true;
        clearFrames = bassFrames = trebleFrames = 0;
        lowNotes = 0;
    }
    melody = std::min(4, melody);
    if (lead && ringingLow)
        lowLead = true;
    else if (high && ringing)
        lowLead = false;
    lowNotes = heavy ? std::min(2, lowNotes + 1) : 0;
    if (lead && (lowNotes == 2 || (heavy && shortNote) || muted >= 3)) {
        lead = lowLead = false;
        melody = 0;
    }
    return false;
}

void Tracker::remember(double sec) {
    if (count == capacity) {
        for (int i = 1; i < count; ++i)
            at[i - 1] = at[i];
        --count;
    }
    at[count++] = sec;
}

// Fit the pulse to the opening phrase before starting either clock.
// Try different numbers of sixteenths between the first and last strokes.
// Unlike averaging adjacent intervals, this also fits a missed or tied note.
Tracker::Pulse Tracker::acquire(double hint, const Opening *opening, bool halfTime) const {
    if (count < 4 || at[count - 1] - at[0] < .26)
        return {};
    struct Candidate {
        double tempo = 0, origin = 0, score = 1e9, errorMs = 0;
        int notes = 0;
        bool simple = false;
    } best;
    // Keep the work bounded on the audio thread. Also try dropping a stray
    // initial pick if it makes the fit substantially more convincing.
    const int begin = std::max(0, count - 11);
    for (int skip = begin; skip <= begin + 1 && count - skip >= 4; ++skip) {
        const double first = at[skip], span = at[count - 1] - first;
        const int n = count - skip;
        const int maxSteps = std::min(16 * n, int(15 * span) + 1);
        for (int steps = n - 1; steps <= maxSteps; ++steps) {
            const double tick = span / steps;
            if (tick < .063 || tick > .216)
                continue;
            int prev = 0, mostCommon = 0, frequencies[32]{};
            bool even = true;
            double sx = 0, sy = 0, sxx = 0, sxy = 0, syy = 0, unusual = 0;
            for (int i = skip + 1; i < count; ++i) {
                const double y = at[i] - first;
                const int x = int(y / tick + .5);
                const int gap = x - prev;
                if (gap < 1 || gap >= 32) {
                    prev = -1;
                    break;
                }
                prev = x;
                even &= (gap % 2 == 0);
                // In a slow opening, prefer whole beats and eighths to
                // several long, odd sixteenth rests. A chord held for three
                // beats is as useful for finding time as a two-beat one.
                if (gap >= 8)
                    unusual += gap % 4 == 0 ? 0. : 1.8;
                else if (gap != 1 && gap != 2 && gap != 4)
                    unusual += gap == 3 || gap == 6 ? .55 : 1.;
                mostCommon = std::max(mostCommon, ++frequencies[gap]);
                sx += x;
                sy += y;
                sxx += x * x;
                sxy += x * y;
                syy += y * y;
            }
            if (prev != steps)
                continue;
            // Repeated dotted eighths resolving to a straight subdivision
            // are a common syncopation. A string of isolated long gaps
            // should still pay the full penalty.
            for (int dotted : {3, 6}) {
                if (frequencies[dotted] >= 2 && frequencies[dotted * 2 / 3] &&
                    frequencies[dotted] + frequencies[dotted * 2 / 3] == n - 1)
                    unusual *= .35;
            }
            const double slope = (n * sxy - sx * sy) / (n * sxx - sx * sx);
            double tempo = 15 / slope;
            if (tempo < 74.5 || tempo > 220.5)
                continue;
            // For a straight opening, twice the subdivision count is
            // an equally good fit. Keep those exact positions when the
            // higher pulse is closer to the reference. Rounding each
            // stroke again on the finer grid can move one late strum
            // across a boundary and spuriously halve the locked tempo.
            if (tempo <= 110 && unusual == 0 && tempo * std::sqrt(2.) < hint)
                tempo *= 2;
            else if (even && tempo >= 150 && tempo > hint * std::sqrt(2.))
                tempo *= .5;
            const double origin = (sy - sx * slope) / n;
            const double mse = std::max(0., (syy - slope * sxy - origin * sy) * 1e6 / n);
            // Squared milliseconds. Favour a repeated subdivision over an
            // elaborate explanation of small variations in pick timing.
            const double varied = 1. - double(mostCommon) / (n - 1);
            const double score = mse + 465 * unusual / (n - 1) + 260 * varied +
                                 135 * std::abs(std::log2(tempo / hint)) + 185 * (skip - begin);
            if (score < best.score)
                best = {tempo, first + origin, score, std::sqrt(mse), n,
                        mostCommon == n - 1 && span / (n - 1) >= .18};
        }
    }
    // A softer first pick can cross the threshold later than all the
    // others. When only that first gap differs, confirm one more stroke
    // and project beat one back from the steady run. Keep its beat number.
    if (best.simple && best.notes == count && count <= 5) {
        const double interval = (at[count - 1] - at[1]) / (count - 2);
        const double offset = std::abs(at[1] - at[0] - interval);
        double spread = 0;
        for (int i = 2; i < count; ++i)
            spread = std::max(spread, std::abs(at[i] - at[i - 1] - interval));
        if (spread < .003 && offset > .012 && offset < .22 * interval) {
            if (count == 4)
                return {};
            const double steps = std::round(interval * best.tempo / 15);
            best.tempo = steps * 15 / interval;
            best.origin = at[1] - interval;
        }
    }
    // Let clear chugs in quickly. Fast runs, syncopation and loose timing
    // need more evidence before committing to a tempo for the whole jam.
    const bool uncertainFast = !halfTime && best.tempo >= 150 && best.score > 180 && best.errorMs >= 4;
    if (opening && count >= 6 && (count > 10 || uncertainFast || best.score > 305 || best.errorMs > 11)) {
        double tempo = opening->resolve(at, count, hint, halfTime);
        if (halfTime && tempo <= 110 && tempo * std::sqrt(2.) < hint)
            tempo *= 2;
        return {tempo, at[0], tempo > 0 && !halfTime ? Opening::division(at, count, tempo) : 1, true};
    }
    if (!best.tempo || (best.notes < 6 && (!best.simple || best.errorMs > 8)) ||
        (best.notes < 8 && best.errorMs > (best.simple ? 10 : 6)) ||
        (best.notes < 10 && best.errorMs > 14))
        return {};
    if (!halfTime && opening && best.simple && opening->detached() &&
        best.tempo >= 150 && best.tempo > 1.2 * hint) {
        // Exactly even, sparse chugs can fit two clocks equally well.
        // Favor eighths over quarters, keeping fast picking and any
        // explicitly fast reference intact.
        double gap = (at[count - 1] - at[count - best.notes]) / (best.notes - 1);
        if (gap * best.tempo >= 54)
            best.tempo *= .5;
    }
    return {clamp(best.tempo, 75., 220.), best.origin};
}

Tracker::Correction Tracker::follow(double position, double tempo, double scale, bool loose) {
    // Keep an unwrapped musical position for each reliable pick. Changing
    // subdivision must not renumber beats two and four of an ongoing bar.
    const double tick = 15 / tempo;
    const double sec = at[count - 1];
    if (!size && !loose) {
        for (int i = std::max(0, count - 5); i < count - 1; ++i) {
            double pos = position - (sec - at[i]) / tick;
            if (std::abs(pos - std::round(pos)) < .25 &&
                (!size || std::round(pos) > marks[size - 1].step))
                marks[size++] = {at[i], std::round(pos)};
        }
    }
    double grid = std::round(position);
    double phase = position - grid;
    const double gap = (sec - at[count - 2]) / tick;
    if (gap < .74 && std::abs(phase) > .25)
        return {tempo, 0};
    // A run of triplets shares quarter-note anchors with the straight
    // grid. Measure its phase in thirds without relabelling the tempo.
    auto thirds = [](double x) { return std::round(.75 * x) * (4. / 3); };
    bool triplet = false;
    if (count >= 3 && scale == 1) {
        double older = (at[count - 2] - at[count - 3]) / tick;
        double alt = position - thirds(position);
        if (std::abs(alt) < .25 && std::abs(alt) < std::abs(phase) &&
            std::abs(gap - thirds(gap)) < .29) {
            if (std::abs(older - thirds(older)) > .29)
                return {tempo, 0};
            grid = thirds(position);
            phase = alt;
            triplet = true;
        }
    }
    bool chained = false;
    if (size && !triplet) {
        auto prev = marks[size - 1];
        double delta = (sec - prev.time) / tick;
        double implied = prev.step + std::round(delta);
        if (std::abs(delta - std::round(delta)) < .35 && std::abs(implied - position) < .67 &&
            std::abs(std::round(implied) - implied) < .01) {
            chained = delta > 1.5;
            grid = implied;
            phase = position - grid;
        }
    }
    // Ignore isolated off-grid attacks for timing; they already got a kick.
    if ((loose || scale < 1) && std::abs(phase) > .32 && gap < 1.65)
        return {tempo, 0};
    if (std::abs(phase) > (chained ? .60 : .42) || (size && grid <= marks[size - 1].step))
        return {tempo, 0};
    if (size == int(marks.size())) {
        for (int i = 1; i < size; ++i)
            marks[i - 1] = marks[i];
        --size;
    }
    marks[size++] = {sec, grid};

    // Fit the recent onsets to their beat numbers. Weighting the latest
    // strokes more heavily follows a gradual tempo change while averaging
    // out the jitter in a single pick.
    double sw = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    int n = 0;
    for (int i = size - 1; i >= 0; --i) {
        double x = grid - marks[i].step, y = sec - marks[i].time;
        if (n >= 4 && y > (loose ? 2.4 : 1.10))
            break;
        double w = 1 / (1 + y);
        sw += w;
        sx += w * x;
        sy += w * y;
        sxx += w * x * x;
        sxy += w * x * y;
        ++n;
    }
    double change = 0;
    if (n >= (loose ? 5 : 3)) {
        double slope = (sxy * sw - sx * sy) / (sxx * sw - sx * sx);
        double residual = (sy - slope * sx) / sw / tick;
        if (slope > tick * .78 && slope < tick * 1.28) {
            double drift = tick / slope - 1;
            change = (loose ? .12 : .32) * drift;
            phase -= .35 * clamp(residual, -.20, .20);
        }
    }
    if (size >= 3 && !loose) {
        auto a = marks[size-3], b = marks[size-2];
        double first = (b.time - a.time) / (b.step - a.step) / tick - 1;
        double second = (sec - b.time) / (grid - b.step) / tick - 1;
        double slope = (sec - a.time) / (grid - a.step) / tick - 1;
        if (first * second > 0 && slope * phase > 0 && std::abs(phase) > .13 &&
            std::abs(slope) > .05 && std::abs(slope) < .21 && grid - a.step >= 3 * scale)
            change -= .32 * slope;
    }
    change = clamp(change, -.038, .038);
    return {clamp(tempo * (1 + change), 75 * scale, 220 * scale), (loose ? .19 : .58) * phase};
}

void Click::start(double sr, bool downbeat) {
    rate = sr;
    accent = downbeat;
    frame = 0;
    length = int(sr * .052);
    gain = accent ? 1.f : .76f;
}
void Click::release() {
    // A pick can arrive just after the click. Fade the remaining samples
    // in one millisecond without moving the next grid line.
    length = std::min(length, frame + int(rate * .001));
}
float Click::tick() {
    if (frame >= length)
        return 0;
    const double t = frame / rate;
    const double phase = 2 * M_PI * (accent ? 1650 : 1100) * t;
    const double envelope = std::min({1., t * 6000, (length - frame) * 1000 / rate});
    ++frame;
    return gain * envelope * (.78 * std::sin(phase) * std::exp(-110 * t) +
                              .27 * std::sin(phase * 2.57) * std::exp(-370 * t));
}

void Filter::setup(int kind, double hz, double q, double gain, double sr) {
    double w = 2 * M_PI * hz / sr, c = std::cos(w), alpha = std::sin(w) / (2 * q);
    double A = std::pow(10., gain / 40), a0 = 1 + alpha / A;
    a1 = -2 * c / a0;
    a2 = (1 - alpha / A) / a0;
    if (kind == 0) {
        b0 = b2 = (1 - c) * .5 / a0;
        b1 = 2 * b0;
    }
    if (kind == 1) {
        b0 = b2 = (1 + c) * .5 / a0;
        b1 = -2 * b0;
    }
    if (kind == 2) {
        b0 = (1 + alpha * A) / a0;
        b1 = a1;
        b2 = (1 - alpha * A) / a0;
    }
}
static inline float drive(float x) { return x / std::sqrt(1 + x * x); }
float Jam::random() {
    randomState ^= randomState << 13;
    randomState ^= randomState >> 17;
    randomState ^= randomState << 5;
    return float(randomState >> 8) / 16777216.f;
}
void Jam::reset(double rate, const Kit *samples, Observer *sink, bool demoMode) {
    *this = Jam{};
    sr = rate;
    kit = samples;
    observer = sink;
    preview = demoMode;
    detector.reset(sr);
    smooth = 1 - std::exp(-1 / (.004 * sr));
    release = 1 - std::exp(-1 / (.065 * sr));
    drumRelease = std::exp(-1 / (.040 * sr));
    drumAttack = 1 - std::exp(-1 / (.00042 * sr));
}
void Jam::rearm() {
    running = false;
    sections = {};
    styles = {};
    styleGuard = {};
    view.styleReason = ADListening;
    view.nextStyle = -1;
    view.section = view.sectionBars = 0;
    view.sectionQueued = view.learned = false;
    changeStyle(p.holdStyle ? p.style : verseStyle);
    click.release();
    step = 0;
    followDivision = 1;
    loose = false;
    triplet = -1;
    firstBar = 0;
    manualFill = view.fillQueued = false;
    tracker = {};
    opening = {};
    lastHand = -1;
    feel = {};
    view.feel = ADFeelRiff;
    lastLift = -16;
    openingAccent = false;
    phrase = {};
    view.lead = false;
    accents = {};
    riffAccent = -1;
    fillIndex = -1;
    backingKick = fillBar = lift = false;
    lastInterval = priorInterval = 0;
    view.phase = Waiting;
    view.beat = -1;
    view.progress = 0;
    view.bar = 0;
    view.bpm = 0;
    lastPick = lastKick = now - (int64_t)(sr * 10);
    density = 0;
    strength = .65f;
    for (auto &q : pending)
        q.due = -1;
    for (auto &v : voices)
        if (v.s)
            v.tail = .9994f;
}
void Jam::changeStyle(int style) {
    p.style = view.style = style;
    firstBar = running && view.phase != CountingIn ? step / 16 : 0;
    fillIndex = -1;
    fillBar = lift = false;
    triplet = -1;
    riffAccent = -1;
    accents = {};
}
void Jam::cueFill() {
    if (running && view.phase != CountingIn && p.style != Chugs)
        view.fillQueued = !view.fillQueued;
}
void Jam::set(ADParams params) {
    if (params.style < 0 || params.style >= StyleCount)
        params.style = Metalcore;
    if (params.autoStyle < ADManual || params.autoStyle > ADMetalOnly)
        params.autoStyle = ADManual;
    if (params.autoStyle) {
        // Auto owns the arrangement. A saved manual pair (even Kicks
        // only) must not enter while the player is using the follower.
        params.style = Groove;
        params.sectionMode = 0;
        params.chorusStyle = -1;
    } else
        params.holdStyle = 0;
    params.pedal = clamp(params.pedal, int(Follow), int(Band));
    if (params.chorusStyle < 0 || params.chorusStyle >= StyleCount || params.chorusStyle == Chugs)
        params.chorusStyle = -1;
    if (params.style == Chugs || (params.sectionMode != 1 && params.sectionMode != 4 &&
                                  params.sectionMode != 8 && params.sectionMode != 16))
        params.sectionMode = 0;
    params.drums = clamp(params.drums, 0.f, 4.f);
    params.punch = clamp(params.punch, 0.f, 1.f);
    params.clickLevel = clamp(params.clickLevel, 0.f, 1.f);
    params.bpm = clamp(params.bpm, 37.5f, 260.f);
    if (!now) {
        mixD = params.drums;
        punch = params.punch;
    }
    bool changed = params.tempoMode != p.tempoMode || params.bpm != p.bpm;
    bool lockChanged = params.lockTempo != p.lockTempo;
    if (params.autoStyle != p.autoStyle || (changed && params.autoStyle)) {
        styles = {};
        styleGuard = {};
        view.styleReason = ADListening;
        view.nextStyle = -1;
    }
    if (params.holdStyle)
        view.nextStyle = -1;
    if (params.threshold != p.threshold)
        gate = std::pow(10.f, params.threshold / 20);
    // Quantize live changes on the audio clock. The UI may re-send the
    // desired style when moving a fader, or select the current one to cancel.
    if ((preview && params.autoStyle != p.autoStyle) ||
        (verseStyle != params.style && (preview || params.style == Chugs || verseStyle == Chugs)))
        rearm();
    verseStyle = params.style;
    if (p.style != verseStyle && !params.holdStyle && (!running || view.phase == CountingIn))
        changeStyle(verseStyle);
    if (p.tempoMode != params.tempoMode && !preview && params.tempoMode != FixedTempo &&
        p.style != Chugs)
        rearm();
    if (params.pedal != p.pedal) {
        phrase = {};
        styleGuard = {};
        feel = {};
        view.feel = ADFeelRiff;
        openingAccent = false;
        view.lead = false;
        backingKick = lift = false;
        accents = {};
        riffAccent = -1;
    }
    params.style = p.style;
    p = params;
    if (view.phase == CountingIn && !useClick())
        rearm();
    if (running && lockChanged && !preview && p.tempoMode != FixedTempo) {
        tracker = {};
        view.phase = playingPhase();
    }
    if (changed && running) {
        tracker = {};
        double newTempo = p.bpm * tempoScale();
        double ratio = bpm / newTempo;
        next = now + (next - now) * ratio;
        bpm = newTempo;
        period = sr * 15 / bpm;
        view.bpm = bpm;
        if (view.phase != CountingIn)
            view.phase = playingPhase();
    }
}
void Jam::strike(int drum) {
    if (drum >= 0 && drum < Count)
        play(drum, .94f);
}
void Jam::hit(int drum, float velocity) {
    if (drum == Kick) {
        if (now - lastKick < sr * (p.pedal == Smart ? .050 : .041))
            return;
        lastKick = now;
    }
    if (sections.chorus && velocity > .5f)
        velocity *= drum == Kick ? 1.04f : 1.085f;
    velocity = clamp(velocity + (random() - .5f) * p.humanize * .19f, .16f, 1.f);
    // No jitter on reactive kicks or the first downbeat.
    if (drum != Kick && step > 0 && p.humanize > .01f) {
        for (auto &q : pending)
            if (q.due < 0) {
                q = {now + int64_t(sr * .006 * p.humanize * random()), drum, velocity};
                return;
            }
    }
    play(drum, velocity);
}
void Jam::play(int drum, float velocity) {
    ++view.hits[drum];
    if (observer)
        observer->note({now, (uint8_t)drum, (uint8_t)std::round(velocity * 127)});
    if (!kit)
        return;
    int layer = velocity >= (drum == Snare ? .78f : .75f);
    int rr = rotation[drum][layer]++ % (drum == Ride ? 3 : 4);
    const auto &s = kit->sounds[drum][layer][rr];
    float gain = velocity * (.66f + .34f * velocity);
    gain *= drum == Kick                      ? p.kick
            : drum == Snare                   ? p.snare
            : (drum >= High && drum <= Floor) ? p.toms
                                              : p.cymbals;
    Voice *slot = nullptr;
    double maxTime = -1;
    for (auto &v : voices) {
        if (!v.s) {
            slot = &v;
            continue;
        }
        if (drum == Hat && v.drum == Open)
            v.tail = .996f;
        if (drum == Kick && v.drum == Kick)
            v.tail = .9972f;
        if ((drum == China || drum == Crash || drum == Open) && v.drum == drum)
            v.tail = .99968f;
        if (!slot && v.pos > maxTime) {
            maxTime = v.pos;
        }
    }
    if (!slot)
        for (auto &v : voices)
            if (v.pos >= maxTime) {
                slot = &v;
                break;
            }
    double tune = 1, decay = 0;
    const bool shell = drum == Snare || (drum >= High && drum <= Floor);
    if (p.style == HardRock && shell) tune = .92;
    if (p.style == Punk && drum == Snare) tune = 1.08;
    if (p.style == NewWave && shell) {
        tune = drum == Snare ? .94 : .86;
        decay = .105;
    }
    if (p.style == Reggae || p.style == Funk) {
        if (drum == Snare) {
            tune = p.style == Funk ? 1.09 : 1.19;
            decay = p.style == Funk ? .13 : .067;
        } else if (drum == Kick) {
            tune = p.style == Funk ? 1.07 : .93;
            decay = .15;
        }
    }
    const float tail = decay > 0 ? float(std::exp(-1 / (sr * decay))) : 1;
    *slot = {&s, drum, gain, tail, 0, tune * 44100. / sr * (1 + (random() - .5) * .017 * p.humanize)};
}
void Jam::startClock(double tempo, double origin) {
    bpm = tempo;
    period = sr * 15 / bpm;
    running = true;
    step = std::max(0, int(std::round((now - origin) / period)));
    next = origin + step * period;
    if (playingPhase() == Locked || loose) {
        // Keep the first downbeat as the origin even for a late last stroke.
        if (next < now - .32 * period) {
            ++step;
            next += period;
        }
    } else if (std::abs(next - now) > .32 * period || next < now)
        next = now;
    if (p.autoStyle && view.phase == Learning && !p.holdStyle) {
        // The current pick will be observed below, after grid().
        int style = styles.seed(tracker.at, tracker.count - 1, origin / sr, period / sr,
                                (now - origin) / period, bpm, p.autoStyle, gate);
        if (style != p.style) changeStyle(style);
        view.styleReason = styles.reason();
    }
    view.bpm = bpm;
    view.phase = playingPhase();
    view.beat = ((step / 4) % 4);
    view.bar = step / 16 + 1;
}
void Jam::pick(float velocity) {
    ++view.picks;
    double gap = (now - lastPick) / sr;
    priorInterval = lastInterval;
    lastInterval = gap;
    lastSignal = lastPick = now;
    if (running && p.autoStyle && p.pedal != Smart)
        styleGuard.attack(now, sr, gap, velocity);
    if (!preview && running && p.pedal == Smart && p.style != Chugs) {
        phrase.attack(now, sr, gap, velocity);
        // Keep showing the player's attacks. The lead has its own kick
        // accompaniment and must not pull an unlocked clock off the riff.
        if (phrase.lead)
            return;
    }
    density = .65f * density + .35f * clamp(float((.32 - gap) * 4.4), 0.f, 1.f);
    strength = .5f * strength + .5f * velocity;
    const bool entering = view.phase == CountingIn;
    if (entering) {
        click.release();
        view.phase = Fixed;
    }
    if (p.style == Chugs || p.pedal == Follow || p.pedal == Smart ||
        (p.pedal == Sixteenths && (!running || entering)))
        pickKick(velocity);
    if (p.style == Chugs) {
        view.phase = Following;
        return;
    }
    if ((!running || entering) && !preview && p.sectionMode == 1) {
        sections.start();
        view.section = 1;
    }
    if (p.tempoMode == FixedTempo || preview) {
        if (!running)
            startClock(p.bpm * tempoScale(), now);
        else if (entering) {
            if (step % 16 != 0 && next > now && now - (next - period) <= .035 * sr) {
                // Just behind the click, the previous step carried no kit.
                // Play that step on entry while preserving all future beats.
                // Keep a pickup before beat one out of the bar count.
                --step;
                next -= period;
            }
            // Count-in bars don't use up the first crash or advance fills.
            // Keep the beat within the bar and the sample clock untouched.
            step %= 16;
            view.bar = 1;
        }
        return;
    }
    if (running && p.lockTempo)
        return;
    if (!running) {
        view.phase = Learning;
        if (!tracker.count) {
            hit(Crash, .54f + .27f * p.energy);
            lastHand = now;
        }
    }
    tracker.remember(now / sr);
    if (!running) {
        auto pulse = tracker.acquire(p.bpm, &opening, p.tempoMode == HalfTime);
        if (pulse.tempo > 0) {
            // Once the longer opening analysis has found a repeating
            // bar in the audio, keep that stronger meter evidence.
            if (p.autoStyle && p.tempoMode == AutoTempo && p.lockTempo && !pulse.loose)
                pulse.tempo = AutoStyle::openingTempo(tracker.at, tracker.count, pulse.tempo, p.autoStyle);
            followDivision = pulse.division;
            loose = pulse.loose;
            if (loose) {
                // Place the clock once, using the opening strokes as well
                // as the first one. A pickup can anticipate the downbeat.
                double tick = 15 * followDivision / (pulse.tempo * tempoScale());
                double drift = 0;
                for (int i = 1; i < tracker.count; ++i)
                    drift += .22 * std::remainder(tracker.at[i] - pulse.origin - drift, tick);
                double limit = std::min(.25 * tick, .036);
                pulse.origin += clamp(.5 * drift, -limit, limit);
            }
            startClock(pulse.tempo * tempoScale(), pulse.origin * sr);
            if (sections.mode == 1) sections.seed(period);
        } else if (tracker.count >= 5 && now - lastHand > .32 * sr && p.pedal == Smart) {
            // Give a loose opening a light pulse under the player's hand
            // before committing to a backbeat. No speculative clock reset.
            hit(Hat, .41f + .23f * p.energy);
            lastHand = now;
        }
        return;
    }
    if (tracker.count >= 2) {
        double remaining = (next - now) / period;
        auto update = tracker.follow((step - remaining) / followDivision, bpm / followDivision,
                                     tempoScale() / followDivision, loose);
        bpm = update.tempo * followDivision;
        period = sr * 15 / bpm;
        next = now + (remaining + update.phase * followDivision) * period;
        view.bpm = bpm;
    }
}
int Jam::kickStyle() const {
    // Picks are processed before grid() and can lead the downbeat slightly.
    // Honor rests on the incoming beat without moving the clock or the UI.
    if (running && step % 16 == 0 && next - now <= .5 * period)
        return sectionStyle(sections.nextChorus(p.sectionMode));
    return p.style;
}

bool Jam::returningChugs(int style) const {
    // A rock backbeat can still be finishing the bar when the guitar
    // returns to metal. Let the foot catch the run before changing the
    // hands. Leave straight strumming, leads and held styles alone.
    if (!p.autoStyle || p.holdStyle || style < Rock || style > Punk ||
        p.pedal != Smart || phrase.lead || view.feel == ADFeelOpen || !priorInterval)
        return false;
    const double longer = std::max(priorInterval, lastInterval) * sr / period;
    const double shorter = std::min(priorInterval, lastInterval) * sr / period;
    return longer < 2.35 && (view.feel == ADFeelMuted || shorter < 1.38);
}

void Jam::pickKick(float velocity) {
    float power = .52f + .22f * p.energy + .26f * velocity;
    // Leave room on beat one of a one-drop. The kit enters with hats.
    if (p.style == Reggae && p.pedal == Smart && !running)
        return;
    if (p.pedal == Smart && p.style != Chugs && running) {
        // If the player landed just behind a supporting kick, treat those
        // two attacks as one. Never delay a pick to quantize it.
        if (backingKick && lastPick - lastKick < clamp(.62 * period, .056 * sr, .082 * sr))
            return;
        const double where = step - (next - lastPick) / period;
        const int pos = (int(std::round(where)) + 16) % 16;
        // In the pocket styles the kick locks to the part. A pick landing
        // near an intended hit supplies its timing, not an extra footfall
        // on every strum. Metal keeps the immediate palm-mute response.
        const int style = kickStyle();
        if (style >= Rock && !returningChugs(style)) {
            const double scale = style == Shuffle ? .75 : 1.;
            const double pulse = where * scale;
            const int length = style == Shuffle ? 12 : 16;
            const int nearest = std::max(0, int(std::round(pulse)));
            const int bar = style == p.style ? std::max(0, nearest / length - firstBar) : 0;
            // Cap the window in real time too. In a slow shuffle 28% of
            // a pulse can exceed the guard against duplicate strokes.
            const double window = std::min(.28, .049 * sr * scale / period);
            if (std::abs(pulse - nearest) > window ||
                !patterns::foot(style, nearest % length, bar, false))
                return;
        }
        if (!phrase.lead && std::abs(where - std::round(where)) < .28)
            accents[pos] = std::min(7, accents[pos] + 3);
        const bool anchor = pos == 0 || (pos == 8 && style != Breakdown);
        const bool rapid = lastInterval < .18 || lastInterval * sr < 1.42 * period;
        if (anchor)
            power += .075f;
        else if (rapid)
            power *= pos % 2 == 0 ? .98f : .87f;
        else if (pos % 4 != 0)
            power *= .94f;
        // Keep the pick's timing, but give the downstrokes more weight
        // than the intervening strums in a wall of open chords.
        if (style < Rock && view.feel == ADFeelOpen && !anchor && !rapid)
            power *= pos % 4 == 0 ? .92f : .78f;
        // An isolated, light contact between subdivisions can be the
        // pick scraping a string before the main stroke. Keep the hit
        // immediate but make it a grace note. Protect fast chug runs.
        if (style < Rock && velocity < .93f && lastInterval * sr > 1.25 * period &&
            std::abs(where - std::round(where)) > .18)
            power *= clamp(.65f + 1.75f * (velocity - .73f), .65f, 1.f);
    }
    hit(Kick, power);
    backingKick = false;
}

void Jam::listen() {
    if (phrase.inspect(detector, gate, lastPick, sr))
        pickKick(phrase.velocity);
    if (view.lead == phrase.lead)
        return;
    view.lead = phrase.lead;
    // Forget any tempo-following marks from the other side of a solo.
    // The running clock, beat number and snare phase stay untouched.
    tracker = {};
    priorInterval = lastInterval = 0;
    if (!phrase.lead) {
        lift = step - leadStep >= 4 && p.energy >= .45f;
        return;
    }
    lift = false;
    leadStep = std::max(0, step - 1);
    // Retain one repeated offbeat from a syncopated riff. A wall of
    // sixteenths has no distinctive accent, so use the style's pattern.
    riffAccent = -1;
    int occupied = 0;
    for (int i = 0; i < 16; ++i) {
        occupied += accents[i] > 0;
        const bool offbeat = p.style == Thrash ? i % 2 : p.style == Blast ? i % 4 == 2 : i % 4;
        if (offbeat && accents[i] >= 4 && (riffAccent < 0 || accents[i] > accents[riffAccent]))
            riffAccent = i;
    }
    if (occupied > 10)
        riffAccent = -1;
    accents = {};
}

void Jam::leadKick(int i, int bar, float power, bool fill, bool backbeat) {
    if (fill || backbeat || now - lastKick < clamp(.65 * period, .056 * sr, .095 * sr))
        return;
    // Beat one stays put. Vary the answer to it over two four-bar
    // phrases. At high intensity a second foot pushes into the next beat.
    static constexpr int answer[][8] = {
        {6, 10, 6, 14, 2, 10, 6, 14}, // Metalcore
        {6,  3, 6, 14, 4,  6, 3, 12}, // Breakdown
        {9,  5, 9, 15, 1,  5, 9, 13}, // Thrash
        {2, 10, 6, 14, 2,  6, 2, 10}, // Blast
        {7, 10, 3, 14, 6, 11, 7,  2}, // Groove
    };
    const int turn = (bar + firstBar - leadStep / 16) % 8;
    const bool fast = p.style == Thrash || p.style == Blast;
    const bool anchor = fast ? i % 4 == 0 : i == 0 || i == (p.style == Breakdown ? 10 : 8);
    const int accent = riffAccent >= 0 && !(turn & 1) ? riffAccent : answer[p.style][turn];
    const bool syncopation = p.energy >= .28f && i == accent;
    const bool push = p.energy >= .58f && (turn & 1) && !fillBar &&
                      i == (turn == 1 ? 2 : turn == 5 ? 7 : 6);
    const bool doubleKick = p.energy >= .82f && (turn == 2 || turn == 6) &&
                            i == (p.style == Breakdown ? 11 : 9);
    if (anchor || syncopation || push || doubleKick) {
        hit(Kick, power * (anchor ? .98f : syncopation ? .88f : .79f));
        backingKick = true;
    }
}

void Jam::smartKick(int i, int bar, float power, bool fill, bool backbeat) {
    if (phrase.lead && view.feel != ADFeelSpace) {
        leadKick(i, bar, power, fill, backbeat);
        return;
    }
    // The right foot follows the guitar. The left foot answers in space
    // between phrases. Use the bar and the last two pick intervals so
    // a steady stream of sixteenths always gets the full lane.
    const double since = (now - lastPick) / period;
    const double gap = lastInterval * sr / period;
    const double prior = priorInterval * sr / period;
    if (fill || backbeat || since < .72 ||
        now - lastKick < clamp(.67 * period, .056 * sr, .095 * sr))
        return;
    if ((gap < 1.45 || lastInterval < .165) && since < 1.55)
        return;
    // Leave the next eighth to the guitar. A grid kick just
    // ahead of a laid-back eighth would swallow its reactive kick.
    // The sixteenth in between can still carry a double.
    if (std::abs(gap - 2) < .5 && since > 1.25 && since < 2.35)
        return;

    // Under a held chord, stay on the main beats and leave the snare clear.
    bool anchor = i == 0 || i == (p.style == Breakdown ? 10 : 8);
    if (p.style == Thrash || p.style == Blast)
        anchor = i % 4 == 0;
    bool support = since >= 1.55 && anchor;
    bool pickup = false;
    if (since >= 2.5 && p.energy >= .42f && p.style != Breakdown && view.feel != ADFeelSpace) {
        // Answer the first four bars with a different turnaround.
        static constexpr int pushes[] = {-1, 10, 6, 14, -1, 7, 2, 15};
        pickup = i == pushes[bar % 8] && !fillBar;
    }
    // The second pedal can answer a spaced pair of strokes. Only add a
    // double where both recent gaps fit, with more options at high intensity.
    bool answer = false;
    if (view.feel != ADFeelOpen && !phrase.ringingLow && since < 1.36 && gap >= 1.68 && prior >= 1.68 && step >= 4 &&
        p.energy >= .38f && p.style != Breakdown) {
        static constexpr int doubles[] = {9, 1, 9, 1, 3, 9, 1, 11};
        answer = i == doubles[bar % 8] || (p.energy > .74f && i == 15 && !fillBar) ||
                 ((p.style == Thrash || p.style == Blast) && (i == 5 || i == 13));
    }
    if (support || pickup || answer) {
        hit(Kick, power * (support ? .94f : answer ? .85f : .78f));
        backingKick = true;
    }
}

// Let a change of articulation move the drummer's hands before making
// any decision about the form. Leave the snare and foot clocks alone.
int Jam::color(int drum, int beat, int sub, int bar) {
    if (!responding())
        return drum;
    bool quarter = sub == 0;
    const bool heavy = p.style <= ReverseGallop || p.style == HardRock;
    if (view.feel == ADFeelSpace) {
        if (lift) return drum;
        if (heavy) return quarter ? Hat : -1;
        return drum == Crash || drum == Open ? Hat : drum;
    }
    if (drum == Crash || (drum == China && lift)) {
        if (drum == Crash && step - lastLift < 8)
            return view.feel == ADFeelMuted ? Hat : Ride;
        lastLift = step;
        openingAccent = false;
        return drum;
    }
    if (view.feel == ADFeelOpen) {
        if (openingAccent && (quarter || sub == 2)) {
            openingAccent = false;
            if (step - lastLift >= 8 && (heavy || p.style == Rock || p.style == Punk)) {
                lastLift = step;
                return Crash;
            }
        }
        if (heavy) {
            if (p.style == Breakdown)
                return quarter ? (beat == 2 ? China : Ride) : -1;
            if (drum >= 0)
                return quarter && beat == 2 && p.energy > .55f ? Bell : Ride;
        }
        if (drum == Hat && quarter)
            return p.style == Reggae || p.style == Funk ? Ride : Open;
    }
    if (!sections.chorus && (view.feel == ADFeelRiff || view.feel == ADFeelMuted) &&
        (p.style == Breakdown || p.style == Metalcore || p.style == Groove)) {
        // Answer an offbeat that keeps recurring next to a hole in the
        // riff. A run of even eighths doesn't need an extra cymbal.
        const int i = step % 16;
        if (sub == 2 && p.energy > .5f && step - lastLift >= 8 && now - lastPick < 2.4 * period &&
            accents[i] >= 4 && accents[i] >= 3 + std::min(accents[(i + 14) % 16], accents[(i + 2) % 16])) {
            lastLift = step;
            return p.style == Groove ? Open : China;
        }
        // Keep the ride for a genuine lift, even deep into a long verse.
        if (drum == Ride || drum == Bell)
            drum = quarter && p.style == Metalcore ? Open : Hat;
        if (p.style == Breakdown && quarter && beat % 2)
            drum = p.energy > .55f ? Open : Hat;
    }
    if (view.feel == ADFeelMuted && (p.style == Breakdown || p.style == Metalcore ||
                                     p.style == Groove || p.style == Rock || p.style == HardRock)) {
        if (p.style == Breakdown && quarter && beat == 2) return China;
        if (drum >= 0)
            return !quarter && beat == 3 && (bar & 1) && p.energy > .6f ? Open : Hat;
    }
    return drum;
}

int Jam::cymbal(int i, int bar) const {
    const bool quarter = i % 4 == 0;
    if (lift || (i == 0 && bar % (phrase.lead ? 4 : 2) == 0)) {
        const bool china = p.style == Breakdown || (p.style == Metalcore && (lift || bar % 8 == 6));
        return china ? China : Crash;
    }
    // A less washy ride pattern makes room for the solo. Keep the pulse
    // intact and open the hats again when the riff returns.
    if (phrase.lead) {
        const bool bell = i == 8 && bar % 2 && p.energy > .5f;
        if (p.style == Breakdown)
            return quarter ? (i == 8 ? China : Ride) : -1;
        if (p.style == Groove && bar % 4 < 2)
            return i == 14 && bar % 2 ? Open : Hat;
        return bell || (p.style == Blast && quarter) ? Bell : Ride;
    }
    switch (p.style) {
    case Metalcore:
        if (i == 14 && bar % 2)
            return China;
        if (bar % 8 >= 4)
            return quarter && bar % 4 == 2 ? Bell : Ride;
        if (i == 6 && bar % 4 == 3 && p.energy >= .58f)
            return Open;
        return quarter && p.energy > .58f ? Open : Hat;
    case Breakdown:
        if (bar % 4 == 3 && i == 6 && p.energy >= .7f)
            return Bell;
        return quarter ? China : -1;
    case Thrash:
        return bar % 4 == 3 ? (quarter ? Bell : Ride) : Open;
    case Blast:
        return quarter ? Bell : Ride;
    case Groove:
        if (bar % 8 == 5 || bar % 8 == 6)
            return quarter && i == 8 ? Bell : Ride;
        return i == 14 || (bar % 4 == 3 && i == 6) ? Open : Hat;
    default:
        return -1;
    }
}

bool Jam::filling(int beat, int sub, int division) const {
    if (beat != 3) return false;
    if (manualFill) return true;
    if (!fillBar || p.fills <= 0) return false;
    // Leave a busy riff room to finish. Short fills answer the last
    // backbeat and keep the full run available for a section cue or F.
    bool busy = responding() && !sections.queued && (view.feel == ADFeelMuted || density > .75f);
    return sub >= division - 2 || p.fills > (phrase.lead || busy ? .85f : .62f);
}

void Jam::playFill(int i, float power) {
    // Rotate actual fills, even if several phrase endings were skipped.
    // In short fills only the final two strokes play.
    static constexpr int toms[][4] = {
        {High, High, Mid, Floor},
        {Mid, Floor, High, Floor},
        {High, Mid, Floor, Floor},
        {Floor, High, High, Mid},
    };
    const int drum = toms[fillIndex][i - 12];
    hit(drum, power * (i == 15 ? 1.f : i == 13 ? .76f : .91f));
}

void Jam::grid() {
    const int i = step % 16;
    view.bar = step / 16 + 1;
    view.beat = i / 4;
    if (view.phase == CountingIn) {
        if (i % 4 == 0)
            click.start(sr, i == 0);
        ++step;
        next += period;
        return;
    }
    // A clear pulse can lock in the middle of the first bar. The rest
    // of that bar is still useful for learning the verse.
    if (i == 0 && sections.mode == 1 && sections.collecting < 0)
        sections.seed(period);
    const bool half = i == 8 && p.sectionMode == 1 && sections.mode == 1 &&
                sections.collecting == 1 && sections.halfway(step / 16, gate, phrase.lead);
    if (i == 0 || half) {
        const bool changedSection = half || sections.downbeat(p.sectionMode, preview, gate, phrase.lead);
        int wanted = sectionStyle(sections.chorus);
        if (p.autoStyle && !preview) {
            wanted = p.holdStyle ? p.style :
                styles.downbeat(step / 4, bpm, p.autoStyle, gate, styleSolo(), p.style);
            view.nextStyle = -1;
            view.styleReason = styles.reason();
        }
        // The outgoing half-time bar has not had its snare yet. Carry it
        // over the transition unless the new part already plays it here.
        if (half && p.style == Breakdown && wanted != Breakdown && wanted != Reggae)
            hit(Snare, .60f + .38f * p.energy);
        const bool autoChange = p.autoStyle && p.style != wanted;
        if (p.style != wanted || changedSection)
            changeStyle(wanted);
        if (changedSection || autoChange)
            lift = true;
        view.section = !sections.mode ? 0 : sections.chorus ? 2 : 1;
        view.sectionBars = sections.bars;
        view.sectionQueued = false;
        view.learned = sections.learned != 0;
    }
    if (i == 12 && sections.mode) {
        sections.decide(gate, phrase.lead);
        view.sectionQueued = sections.queued;
        view.learned = sections.learned != 0;
    }
    if (i == 12 && !preview && p.autoStyle && !p.holdStyle)
        view.nextStyle = styles.forecast(step / 4 + 1, bpm, p.autoStyle, gate, styleSolo(), p.style);
    if (i % 4 == 0 && sections.mode == 1 && sections.collecting >= 0) {
        sections.collecting = i / 4;
        view.learned = sections.learned != 0;
    }
    const int bar = step / 16 - firstBar;
    if (p.style == Chugs) {
        // Only Preview runs a clock for Kicks only.
        if (patterns::foot(Chugs, i, bar, false)) {
            ++view.picks;
            hit(Kick, .62f + p.energy * .34f);
        }
    } else {
        if (i == 0) {
            for (auto &accent : accents)
                if (accent)
                    --accent;
            if (manualFill) {
                lift = true;
                lastLift = -16;
            }
            manualFill = false;
            fillBar = (bar % 2 == 1 && random() < p.fills * (bar % 4 == 3 ? 1.5f : .55f));
            if (fillBar)
                fillIndex = (fillIndex + 1) % 4;
        }
        if (i == 12 && sections.queued && p.fills > 0 && !fillBar) {
            fillBar = true;
            fillIndex = (fillIndex + 1) % 4;
        }
        if (i == 12 && responding() && view.feel == ADFeelSpace && !sections.queued)
            fillBar = false;
        if (i == 12 && view.fillQueued) {
            view.fillQueued = false;
            manualFill = true;
            if (!fillBar)
                fillIndex = (fillIndex + 1) % 4;
        }
        if (p.style == Shuffle) {
            // Schedule the two inner triplet pulses at 4/3 and 8/3
            // sixteenths. The detector, click and 16ths override keep
            // their straight clock and therefore the same bar length.
            const int sub = i % 4;
            if (sub == 0)
                arrangedStep(3 * (i / 4), bar);
            else if (sub < 3)
                triplet = 3 * (i / 4) + sub;
        } else if (p.style >= British) {
            arrangedStep(i, bar);
        } else {
            drumStep(i, bar);
        }
        if (p.pedal == Sixteenths) {
            const float power = clamp(.46f + .39f * p.energy + .13f * strength + .09f * density, 0.f, 1.f);
            hit(Kick, power * (i % 2 == 0 ? 1.f : .89f));
        }
    }
    ++step;
    next += period;
}

// Authored foot parts also drive Preview so its phrasing matches a live
// jam. Follow always leaves kick timing to the guitar outside Preview.
void Jam::patternKick(int i, int bar, float power, bool fill) {
    if (p.pedal == Sixteenths || (!preview && p.pedal == Follow))
        return;
    const bool smart = !preview && p.pedal == Smart;
    const bool solo = smart && phrase.lead;
    const int divisions = p.style == Shuffle ? 3 : 4;
    const int sub = i % divisions;
    if (!patterns::foot(p.style, i, bar, solo) || (fill && sub != 0))
        return;
    if (smart) {
        // Preserve a real stroke arriving just before an arranged one.
        if (now - lastKick < clamp(.55 * period, .05 * sr, .085 * sr))
            return;
        if (!solo && (p.style < Rock || returningChugs(p.style))) {
            // Respond to spaced attacks, but never put a grid kick just
            // ahead of the next pick in a stream of fast palm mutes.
            double since = (now - lastPick) / period;
            if (since < .70 || (lastInterval * sr < 1.4 * period && since < 1.5))
                return;
        }
    }
    if (preview) ++view.picks;
    const float weight = sub == 0 ? 1.f : sub == 2 ? .91f : .83f;
    hit(Kick, power * weight * (solo ? .91f : 1.f));
    backingKick = smart;
}

void Jam::arrangedStep(int i, int bar) {
    const int division = p.style == Shuffle ? 3 : 4;
    const int beat = i / division, sub = i % division;
    const bool fill = filling(beat, sub, division);
    const float power = clamp(.53f + .39f * p.energy + .10f * strength + .045f * density, 0.f, 1.f);
    auto hand = patterns::hands(p.style, i, bar, phrase.lead, p.energy);
    if (sections.chorus && !phrase.lead) {
        if (hand.cymbal == Hat && sub == 0)
            hand.cymbal = p.style == Funk || p.style == Reggae ? Ride : Open;
        if (hand.cymbal == Ride && sub == 0 && beat % 2 == 0)
            hand.cymbal = Bell;
        if (sub == 0 && beat == 0 && bar % 2 == 0 && p.style != Reggae)
            hand.cymbal = Crash;
    }
    if (hand.snare) {
        hit(Snare, power * (p.style == Reggae ? .86f : 1.f));
    } else if (fill) {
        // The fill answers the last backbeat. Vary the sticking to match
        // the genre rather than dropping the same tom run into every bar.
        if (p.style == Shuffle)
            hit(sub == 1 ? (fillIndex % 2 ? High : Mid) : Floor, power * (sub == 1 ? .83f : .99f));
        else if (p.style == NewWave || p.style == Reggae) {
            constexpr int line[] = {High, Mid, Floor, Mid};
            if (sub != 1 || manualFill || p.fills > .7f)
                hit(line[(sub + fillIndex) % 4], power * (sub == 1 ? .72f : .91f));
        } else if (p.style == HardRock)
            hit(sub == 2 ? Mid : Floor, power * (sub == 1 ? .78f : 1.f));
        else if (p.style == Funk || p.style == Punk)
            hit(sub == 3 ? Floor : Snare, power * (sub == 1 ? .5f : .86f));
        else
            playFill(i, power);
    } else if (hand.ghost) {
        hit(Snare, .30f + .10f * p.energy);
    } else if (hand.tom >= 0) {
        hit(hand.tom, power * .79f);
    }

    if (!fill) {
        const bool crash = (lift && sub == 0) || (i == 0 && bar % 4 == 0 && !phrase.lead &&
            p.style != NewWave && p.style != Funk && p.style != Shuffle && p.style != Reggae);
        int drum = color(crash ? Crash : hand.cymbal, beat, sub, bar);
        if (drum >= 0)
            hit(drum, power * (drum == Crash ? .97f : hand.accent * (phrase.lead ? .88f : 1.f)));
        if (crash) lift = false;
    }
    patternKick(i, bar, power, fill);
}

void Jam::drumStep(int i, int bar) {
    const bool fill = filling(i / 4, i % 4, 4);
    float power = clamp(.46f + .39f * p.energy + .13f * strength + .09f * density, 0.f, 1.f);
    bool quarter = i % 4 == 0, eighth = i % 2 == 0;
    bool backbeat = i == 4 || i == 12;
    if (p.style == Breakdown)
        backbeat = i == 8;
    if (p.style == Thrash)
        backbeat = i % 4 == 2;
    if (p.style == Blast)
        backbeat = !eighth;
    // A fill must never replace the style's main snare with a tom.
    if (backbeat)
        hit(Snare, power * (p.style == Blast ? .91f : 1.f));
    else if (fill)
        playFill(i, power);
    else if (p.style == Groove && !slowPulse() &&
             (i == 7 || i == 15) && random() < .72 * p.energy)
        hit(Snare, .41f);
    if (eighth && !fill) {
        int cym = cymbal(i, bar);
        if (sections.chorus && !phrase.lead) {
            if (cym == Hat) cym = quarter ? Open : Ride;
            if (quarter && cym == Ride) cym = Bell;
            if (i == 0) cym = Crash;
        }
        cym = color(cym, i / 4, i % 4, bar);
        if (cym >= 0) {
            const float weight = cym == Crash || cym == China ? .98f : quarter ? .92f : .72f;
            hit(cym, power * weight * (phrase.lead ? .88f : 1.f));
        }
        lift = false;
    }
    if (preview || p.pedal == Band)
        patternKick(i, bar, power, fill);
    else if (p.pedal == Smart)
        smartKick(i, bar, power, fill, backbeat);
}
void Jam::mix(float &l, float &r) {
    l = r = 0;
    for (auto &v : voices)
        if (v.s) {
            int j = int(v.pos);
            float f = v.pos - j;
            const float *x = v.s->data.data() + 2 * j;
            l += v.gain * (x[0] + f * (x[2] - x[0]));
            r += v.gain * (x[1] + f * (x[3] - x[1]));
            if (!v.s->punchDelta.empty()) {
                const float *dx = v.s->punchDelta.data() + 2 * j;
                l += punch * v.gain * (dx[0] + f * (dx[2] - dx[0]));
                r += punch * v.gain * (dx[1] + f * (dx[3] - dx[1]));
            }
            v.gain *= v.tail;
            v.pos += v.step;
            if (v.pos >= v.s->length || v.gain < .0001f)
                v.s = nullptr;
        }
}
// Stereo-linked drum compression. A smooth peak knee handles the very
// first samples without lookahead, so no delay is added to reactive kicks.
// Apply before recording or adding the independently monitored guitar.
void Jam::drumBus(float &l, float &r) {
    mixD += smooth * (p.drums - mixD);
    float peak = std::max(std::abs(l), std::abs(r)) * mixD;
    drumPeak = std::max(peak, drumPeak * drumRelease);
    float target = drumPeak > .90f ? std::sqrt(.90f / drumPeak) : 1.f;
    drumGain += drumAttack * (target - drumGain);
    float gain = mixD * drumGain;
    float top = peak * drumGain;
    constexpr float knee = .54f, ceiling = .79f;
    if (top > knee) {
        float excess = (top - knee) / (ceiling - knee);
        float rounded = knee + (ceiling - knee) * drive(excess);
        gain *= rounded / top;
    }
    l *= gain;
    r *= gain;
    // A light two-sample low-pass at boosted levels tames high harmonics
    // and leaves headroom for reconstruction peaks on the interface.

    const float blend = clamp((mixD - 1) * .22f, 0.f, .37f);
    float currentL = l, currentR = r;
    l += blend * (prevL - l);
    r += blend * (prevR - r);
    prevL = currentL;
    prevR = currentR;
}

void Jam::render(float x, float &left, float &right, float &drumL, float &drumR,
                 float wetL, float wetR, float modeled) {
    const uint32_t before = view.picks;
    if (preview) {
        if (!running)
            startClock(p.bpm * tempoScale(), now);
    } else {
        if (!running && useClick()) {
            startClock(p.bpm, now);
            view.phase = CountingIn;
        }
        float velocity = detector.tick(x, gate);
        if (velocity > 0)
            pick(velocity);
        if (view.phase == Learning)
            opening.sample(x, sr);
        if (p.pedal == Smart && p.style != Chugs && view.phase != Waiting && view.phase != CountingIn) {
            const auto tone = detector.newTone() ? detector.tone() : Tone{};
            feel.update(x, tone.low, tone.power, before != view.picks, sr, gate);
            if (view.feel != feel.state) {
                view.feel = feel.state;
                openingAccent = running && !phrase.lead && view.feel == ADFeelOpen;
            }
        }
        if (p.pedal == Smart && p.style != Chugs && detector.newTone())
            phrase.measure(detector.tone(), (now - lastPick) / sr);
        if (phrase.lead && detector.newTone() && kickStyle() < Rock && phrase.bassAttack(detector.tone(), gate) &&
            now - lastKick >= .064 * sr) {
            hit(Kick, .72f + .27f * p.energy);
            backingKick = false;
        }
        if (now == phrase.due)
            listen();
        // Other pedals still need solo protection for Auto style. Run
        // the same note test without letting it fire or suppress kicks,
        // change the tempo follower, or alter Band's written parts.
        if (p.autoStyle && p.pedal != Smart) {
            if (detector.newTone())
                styleGuard.measure(detector.tone(), (now - lastPick) / sr);
            if (now == styleGuard.due)
                styleGuard.inspect(detector, gate, lastPick, sr);
        }
        if (detector.level() > gate * 1.4f)
            lastSignal = now;
        const bool held = running && view.phase != Tracking;
        // A slow opening may leave a whole beat of silence between
        // attacks. Don't discard it before the first tempo decision.
        if (!held && view.phase != Waiting &&
            (now - lastSignal > sr * (running ? clamp(99. / bpm, .56, .84) : 1.8) ||
             (!phrase.lead && now - lastPick > sr * (running && slowPulse() && density > .30f ? .92 : 3.5))))
            rearm();
    }
    if (running) {
        // Express the pulse relative to the next sixteenth so a tempo
        // edit or clock correction also moves the pending swung stroke.
        if (triplet >= 0 && now >= next - period * (3 - triplet % 3) / 3) {
            arrangedStep(triplet, (step - 1) / 16 - firstBar);
            triplet = -1;
        }
        if (now >= next)
            grid();
        view.progress = float(std::fmod(step - (next - now) / period + 16, 16) / 16.);
    }
    if (sections.mode == 1) {
        if (before != view.picks) {
            int slot = running ? int(std::round(step - (next - now) / period)) & 15 : 0;
            sections.attack(slot);
            view.learned = sections.learned != 0;
        }
        const auto tone = detector.newTone() ? detector.tone() : Tone{};
        bool heldLow = phrase.ringingLow && tone.power > gate * gate * .2 && now - lastPick >= .36 * sr;
        sections.observe(x, tone.low, tone.power, heldLow);
    }
    if (p.autoStyle && !preview && view.phase != Waiting && view.phase != CountingIn) {
        const auto tone = detector.newTone() ? detector.tone() : Tone{};
        if (running) {
            if (before != view.picks)
                styles.attack(step - (next - now) / period);
            if (step > 0) {
                styles.sample((step - 1) / 4, x, tone.low, tone.power, styleSolo());
                if (now - lastPick == int(.090 * sr) && detector.level() > gate)
                    styles.tail((step - 1) / 4, detector.singlePitch());
            }
        } else
            styles.warming(x, tone.low, tone.power);
    }
    for (auto &q : pending)
        if (q.due >= 0 && q.due <= now) {
            play(q.drum, q.velocity);
            q.due = -1;
        }
    punch += smooth * (p.punch - punch);
    mix(drumL, drumR);
    drumBus(drumL, drumR);
    mixG += smooth * (p.guitar - mixG);
    monitorClean += smooth * (float(p.monitor == 1) - monitorClean);
    monitorDrive += smooth * (float(p.monitor == 2) - monitorDrive);
    float guitar = mixG * (monitorClean * x + monitorDrive * modeled);
    // The selected guitar input alone feeds the detector and guitar recording. The optional
    // stereo return joins after the drum stem, without another amp stage.
    mixWet += smooth * ((p.monitor == 3 ? clamp(p.guitar, 0.f, 1.f) : 0.f) - mixWet);
    const float countIn = click.tick() * p.clickLevel * std::min(.72f, .26f * mixD);
    left = drumL + guitar + mixWet * wetL + countIn;
    right = drumR + guitar + mixWet * wetR + countIn;
    float peak = std::max(std::abs(left), std::abs(right));
    limiter = std::min(limiter + release * (1 - limiter), .94f / std::max(.94f, peak));
    left *= limiter;
    right *= limiter;
    ++now;
}
} // namespace ad
