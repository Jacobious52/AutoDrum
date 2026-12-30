// End-to-end timing tests. Render short synthetic guitar attacks through
// the live detector and score the emitted snare events against a beat map.
#include "Jam.hpp"
#include <cassert>
#include <cstdio>
#include <random>
#include <string>
using namespace ad;
namespace {
constexpr int rate = 48000;
struct Events : Observer {
    std::vector<double> snares;
    int sampleRate = rate;
    void note(Hit h) override {
        if (h.drum == Snare && h.velocity > 70)
            snares.push_back(h.frame / double(sampleRate));
    }
};
struct Report {
    std::vector<double> errors;
    int matched = 0, wanted = 0, extras = 0, songs = 0, locked = 0;
    double worstShift = 0;
    void add(double e) {
        ++wanted;
        if (std::abs(e) <= .030) ++matched;
        errors.push_back(std::abs(e)*1e3);
    }
    void show(const char *label) {
        std::sort(errors.begin(), errors.end());
        printf("%-16s %3d/%3d snares within 30 ms, %3d extra, median %5.1f ms, p95 %5.1f ms, %d/%d final tempos, max shift %4.1f BPM\n",
            label, matched, wanted, extras,errors[errors.size()/2],errors[errors.size()*95/100], locked,songs,worstShift);
    }
};
enum Run { Straight, Mixed, Stray, Loose, Ramp, Change, Shuffle, Rests, Manual };
static void play(Report &r, int tempo, Run mode, unsigned seed, bool debug=false) {
    constexpr int bars=8;
    std::mt19937 rng(seed);
    std::normal_distribution<double> jitter(0, mode==Loose ? .010 : .0055);
    Events events;
    Jam jam;
    jam.reset(rate,nullptr,&events);
    auto p=defaults;
    // The continuous follower and first-pick fixed mode are both optional.
    p.lockTempo=0;
    p.metronome=0;
    p.pedal=0;
    p.monitor=0;
    p.fills=p.humanize=0;
    p.style=Metalcore;
    p.tempoMode=mode==Manual;
    p.bpm=mode==Manual ? tempo : 140;
    jam.set(p);
    std::vector<double> onsets, snares;
    const int pattern[]={0x5555,0x5d97,0x1111,0xffff,0x9b35,0x5355,0x5595,0xd35d};
    double t=.1, scoreFrom=0, bpm=tempo;
    for(int i=0;i<bars*16;++i) {
        int bar=i/16, beat=i%16;
        if (i==16) scoreFrom=t;
        if (mode==Ramp) bpm=tempo*(1+.15*i/(bars*16));
        if (mode==Change && bar>=4) bpm=tempo*1.13;
        auto tick=15./bpm;
        if(beat==4 || beat==12) snares.push_back(t);
        int mask=mode==Straight ? 0x5555 : mode==Rests ? 0x5105 : pattern[bar];
        if (mode==Shuffle && (bar==2 || bar==4 || bar==5)) {
            if (beat%4==0) for(int j=0;j<3;++j)
                onsets.push_back(t+tick*j*4/3.+jitter(rng));
        } else if (mask & (1<<beat)) {
            if (!(mode==Stray && (i==22 || i==44 || i==79 || i==113)))
                onsets.push_back(t+(i ? jitter(rng) : 0));
            if(mode==Stray && (i==16 || i==35 || i==66 || i==88 || i==100))
                onsets.push_back(t+tick*.60);
        }
        t+=tick;
    }
    std::sort(onsets.begin(),onsets.end());
    size_t a=0;
    double last=-100, previous=0, maxJump=0;
    for (int i=0;i<int(t*rate);++i) {
        double sec=i/double(rate);
        if(a<onsets.size() && sec>=onsets[a]) last=onsets[a++];
        double dt=sec-last;
        float x=dt<.18 ? .152*std::exp(-dt*25)*(std::sin(2*M_PI*71*dt)+.42*std::sin(2*M_PI*213*dt)+.14*std::cos(2*M_PI*1333*dt)) : 0;
        float l,rr,dl,dr;
        jam.render(x,l,rr,dl,dr);
        if(jam.view.bpm != previous) {
            if (previous && jam.view.bpm && sec>scoreFrom)
                maxJump=std::max(maxJump,std::abs(jam.view.bpm-previous));
            if(debug) printf("  %.3f [%lu] -> %.2f bpm, bar %d beat %d\n",sec,a,jam.view.bpm,jam.view.bar,jam.view.beat);
            previous=jam.view.bpm;
        }
    }
    int good=0, extra=0;
    for (double expected:snares) if(expected>scoreFrom) {
        double e=1;
        for (double at:events.snares) if (std::abs(at-expected)<std::abs(e)) e=at-expected;
        r.add(e);
        good += std::abs(e)<=.030;
        if(debug) printf("  %.3f snare %+.1f ms\n",expected,e*1e3);
    }
    for(double hit:events.snares) if(hit>scoreFrom) {
        double err=1;
        for(double at:snares) err=std::min(err,std::abs(at-hit));
        extra+=err>.030;
    }
    r.extras+=extra;
    r.worstShift=std::max(r.worstShift,maxJump);
    ++r.songs;
    r.locked+=std::abs(jam.view.bpm-bpm)<=3;
    if(debug) printf("tempo %d %d/%d, %d extra, %.2f final vs %.2f, %u/%zu picks\n",tempo,good,2*bars-2,extra,jam.view.bpm,bpm,jam.view.picks,onsets.size());
}
// A low string can make a quiet contact sound shortly before its full
// attack. Score the exact beat number as well as the reported tempo.
static void heavy(int sampleRate, double tempo) {
    Events events;
    events.sampleRate = sampleRate;
    Jam jam;
    jam.reset(sampleRate, nullptr, &events);
    auto p = defaults;
    p.tempoMode = HalfTime;
    p.style = Groove;
    p.monitor = 0;
    p.humanize = 0;
    p.fills = 0;
    jam.set(p);
    const double interval = 15. / tempo;
    double first = 0;
    for (int i = 0; i < sampleRate * (.12 + interval * 48); ++i) {
        double t = i / double(sampleRate) - .12;
        double dt = t - std::floor(t / interval) * interval;
        double contact = dt - interval + .051;
        float x = contact > 0 ? .016 * std::sin(2 * M_PI * 90 * contact) * std::exp(-115 * contact) : 0;
        if (t >= 0) {
            x += .11 * std::exp(-19 * dt) * (std::sin(2 * M_PI * 53 * dt) +
                 .26 * std::sin(2 * M_PI * 211 * dt) + .13 * std::cos(2 * M_PI * 1060 * dt));
        }
        float l, r, dl, dr;
        jam.render(x, l, r, dl, dr);
        if (!first && jam.view.bpm > 0) first = jam.view.bpm;
    }
    printf("Half-time %d Hz at %.0f BPM: %.1f first tempo, %u picks, %u kicks, %zu backbeats\n",
           sampleRate, tempo, first, jam.view.picks, jam.view.hits[Kick], events.snares.size());
    assert(std::abs(first-tempo)<1);
    assert(jam.view.picks==48 && jam.view.hits[Kick]==48);
    assert(events.snares.size()==6);
    for(size_t i=0; i<events.snares.size(); ++i)
        assert(std::abs(events.snares[i] - (.12 + interval*(4+8*i))) < .012);
    // Freezing the learned tempo must preserve phase. Returning to
    // Half-time should wait for the next downbeat, not play a stale bar.
    p.tempoMode = FixedTempo;
    p.bpm = jam.view.bpm;
    auto before = jam.view.progress;
    jam.set(p);
    assert(jam.view.phase == Fixed && before == jam.view.progress);
    p.tempoMode = HalfTime;
    p.bpm = 140;
    jam.set(p);
    assert(jam.view.phase == Waiting);
}
}
int main(int argc,char** argv){
    if (argc>2) {
        Report r;
        play(r,atoi(argv[1]),Run(atoi(argv[2])),argc>3?atoi(argv[3]):1623,true);
        return 0;
    }
    const char* names[]={"Eighths","Mixed picking","Stray attacks","10 ms jitter","15% gradual","13% jump","Triplet bars","Gaps","Fixed"};
    for (int mode=0;mode<=Manual;++mode) {
        Report r;
        for (int tempo:{110,122,134,145,154,165,178,190})
            play(r,tempo,Run(mode),argc==2?atoi(argv[1]):1623);
        r.show(names[mode]);
        if(argc==1) {
            assert(r.matched >= r.wanted * .95);
            assert(r.extras <= r.wanted * .05);
            assert(r.locked >= r.songs - 1);
        }
    }
    if (argc==1) {
        heavy(44100, 60);
        heavy(48000, 68);
        heavy(96000, 80);
    }
}
