// Replay an unmodified AutoDrum mono 24-bit Guitar.wav through the live
// processor. Report events only. No device access and no writes to a take.
#include "Jam.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <cstdlib>

using namespace ad;
struct Trace final : Observer {
    std::vector<Hit> events;
    void note(Hit h) override { events.push_back(h); }
};

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: replay Guitar.wav [threshold-dB] [bpm] [pedal] [style] [tempo-mode]\n");
        return 1;
    }
    std::ifstream file(argv[1], std::ios::binary);
    char head[44];
    if (!file.read(head, 44) || std::memcmp(head,"RIFF",4) || std::memcmp(head+8,"WAVEfmt ",8) ||
        head[20]!=1 || head[22]!=1 || head[34]!=24 || std::memcmp(head+36,"data",4)) {
        fprintf(stderr,"Use a mono 24-bit Guitar.wav from AutoDrum.\n");
        return 2;
    }
    unsigned rate;
    std::memcpy(&rate,head+24,4);
    if (rate<16000 || rate>192000) return 3;
    auto p=defaults;
    p.monitor=0;
    p.threshold=argc>2?atof(argv[2]):-40;
    p.bpm=argc>3?atof(argv[3]):140;
    p.pedal=argc>4?atoi(argv[4]):1;
    p.style=argc>5?atoi(argv[5]):Groove;
    p.tempoMode=argc>6?atoi(argv[6]):0;
    Trace obs;
    Jam j;
    j.reset(rate,nullptr,&obs);
    j.set(p);
    unsigned char bytes[3];
    int64_t frame=0, last=-int(rate);
    double first=0, min=1000, max=0;
    while (file.read((char*)bytes,3)) {
        int32_t sample=bytes[0]+256*bytes[1]+65536*int(int8_t(bytes[2]));
        float x=sample*(1.f/8388608),l,r,dl,dr;
        auto picks=j.view.picks;
        j.render(x,l,r,dl,dr);
        if (j.view.picks>picks) {
            printf("%8.4f  pick %3d  gap %4.0f ms  %6.1f BPM   bar %2d +%4.1f\n",
                double(frame)/rate,j.view.picks,(frame-last)*1000./rate,j.view.bpm,j.view.bar,
                j.view.progress*16);
            last=frame;
            if(j.view.bpm>0) {
                if (!first) first=j.view.bpm;
                min=std::min(min,double(j.view.bpm));
                max=std::max(max,double(j.view.bpm));
            }
        }
        ++frame;
    }
    for(int d:{Kick,Snare}) {
        printf("%s",d==Kick?"Kicks":"Snares");
        for(auto hit:obs.events) if(hit.drum==d && hit.velocity>=70)
            printf(" %.3f",double(hit.frame)/rate);
        printf("\n");
    }
    printf("Total %u picks, %u kicks, %u snares. First %.1f BPM, range %.1f–%.1f\n",
           j.view.picks,j.view.hits[Kick],j.view.hits[Snare],first,first ? min : 0,max);
}
