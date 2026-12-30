#include "Jam.hpp"
#include <cstdio>
#include <thread>
#include <CoreAudio/CoreAudio.h>
#include <cstring>
int main() {
    ADDevice list[64];
    uint32_t out = 0;
    int n = adDevices(list, 64, &out);
    for (int i = 0; i < n; ++i) {
        auto d = list[i];
        printf("%c %s: %d in / %d out @ %.0f, %d frames\n", d.id == out ? '*' : ' ', d.name, d.inputs,
               d.outputs, d.rate, d.frames);
        if (strstr(d.name, "Nano")) {
            for (UInt32 ch = 1; ch <= d.inputs; ch++) {
                AudioObjectPropertyAddress a{kAudioObjectPropertyElementName,
                                             kAudioObjectPropertyScopeInput, ch};
                UInt32 bytes = sizeof(CFStringRef);
                CFStringRef s = nullptr;
                if (!AudioObjectGetPropertyData(d.id, &a, 0, nullptr, &bytes, &s) && s) {
                    char name[256]{};
                    CFStringGetCString(s, name, 256, kCFStringEncodingUTF8);
                    CFRelease(s);
                    printf("ch %d %s\n", ch, name);
                }
            }
        }
    }
    if (!out)
        return 2;
    for (int i = 0; i < n; ++i)
        if (strstr(list[i].name, "Nano Cortex"))
            out = list[i].id;
    auto engine = adCreate("Resources/Forge.adk");
    if (!engine)
        return 3;
    auto p = ad::defaults;
    p.drums = 0;
    p.monitor = 0;
    adSet(engine, p);
    if (!adStart(engine, 1, 0, 0, out, 0, 0)) {
        printf("%s\n", adError(engine));
        return 4;
    }
    std::this_thread::sleep_for(std::chrono::seconds(1));
    auto s = adStats(engine);
    printf("%d callbacks, %d errors, %d picks, peak %g\n", s.callbacks, s.errors, s.picks, s.output);
    adStop(engine);
    adDestroy(engine);
    return !(s.callbacks && !s.errors && s.picks && !s.output);
}
