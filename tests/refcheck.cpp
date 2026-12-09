// Replays every reference case through the C++ core and checks it bit for bit.
//
//   refcheck <refs-dir> [case-name-substring]
//
// Each case is processed in random block sizes (parameters are applied only at
// the event sample indices, exactly like the plugin's processBlock), the output
// is rounded to float and compared to out.wav with memcmp-level equality, and the
// LED words are compared every led_period samples.
#include "ClarionCore.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace {

bool readFile(const std::string& path, std::vector<char>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), {});
    return true;
}

// Reads the float WAVs written by gen_refs.py (RIFF, 16-byte fmt chunk, data).
bool readWav(const std::string& path, std::vector<float>& L, std::vector<float>& R) {
    std::vector<char> b;
    if (!readFile(path, b) || b.size() < 44) return false;
    size_t pos = 12;
    while (pos + 8 <= b.size()) {
        uint32_t sz;
        std::memcpy(&sz, &b[pos + 4], 4);
        if (std::memcmp(&b[pos], "data", 4) == 0) {
            size_t n = sz / 8;
            L.resize(n); R.resize(n);
            for (size_t i = 0; i < n; ++i) {
                std::memcpy(&L[i], &b[pos + 8 + i * 8], 4);
                std::memcpy(&R[i], &b[pos + 8 + i * 8 + 4], 4);
            }
            return true;
        }
        pos += 8 + sz;
    }
    return false;
}

struct Event { long idx; double p[clarion::kNumParams]; };

bool runCase(const std::string& dir, const std::string& name, std::mt19937& rng, std::string& why) {
    std::string base = dir + "/" + name + "/";
    std::ifstream ct(base + "case.txt");
    if (!ct) { why = "missing case.txt"; return false; }
    double fs = 0; long n = 0, ledPeriod = 256;
    std::vector<Event> ev;
    std::string line;
    while (std::getline(ct, line)) {
        std::istringstream is(line);
        std::string key; is >> key;
        if (key == "fs") is >> fs;
        else if (key == "n") is >> n;
        else if (key == "led_period") is >> ledPeriod;
        else if (key == "event") {
            Event e; is >> e.idx;
            for (double& v : e.p) is >> v;
            ev.push_back(e);
        }
    }
    std::vector<float> inL, inR, refL, refR;
    if (!readWav(base + "in.wav", inL, inR) || !readWav(base + "out.wav", refL, refR)) { why = "bad wav"; return false; }
    std::vector<char> ledRaw;
    readFile(base + "led.bin", ledRaw);
    std::vector<int32_t> refLed(ledRaw.size() / 4);
    std::memcpy(refLed.data(), ledRaw.data(), ledRaw.size());

    clarion::Processor pr;
    pr.init(fs, 2);
    std::vector<int32_t> led;
    size_t ei = 0;
    long i = 0;
    std::uniform_int_distribution<int> blockDist(1, 2048);
    while (i < n) {
        while (ei < ev.size() && ev[ei].idx == i) {
            if (i == 0 && ei == 0) pr.start(ev[ei].p); else pr.setParams(ev[ei].p);
            ++ei;
        }
        long end = i + blockDist(rng);
        if (end > n) end = n;
        // a block never straddles an event: the host delivers parameter changes per block
        if (ei < ev.size() && ev[ei].idx < end) end = ev[ei].idx;
        for (; i < end; ++i) {
            double x[2] = {(double) inL[i], (double) inR[i]}, y[2];
            pr.tick(x, y);
            float yl = (float) y[0], yr = (float) y[1];
            if (std::memcmp(&yl, &refL[i], 4) != 0 || std::memcmp(&yr, &refR[i], 4) != 0) {
                char buf[256];
                std::snprintf(buf, sizeof buf, "sample %ld differs: got (%.9g, %.9g) want (%.9g, %.9g)",
                              i, yl, yr, refL[i], refR[i]);
                why = buf;
                return false;
            }
            if ((i + 1) % ledPeriod == 0) {
                led.push_back(pr.leds(0)); led.push_back(pr.leds(1)); led.push_back(pr.audibleModel());
            }
        }
    }
    if (led != refLed) {
        for (size_t k = 0; k < led.size() && k < refLed.size(); ++k)
            if (led[k] != refLed[k]) {
                why = "LED word " + std::to_string(k) + " differs: got " + std::to_string(led[k]) +
                      " want " + std::to_string(refLed[k]);
                return false;
            }
        why = "LED count differs";
        return false;
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    std::string dir = argc > 1 ? argv[1] : "refs";
    std::string filter = argc > 2 ? argv[2] : "";
    std::ifstream list(dir + "/cases.txt");
    if (!list) { std::fprintf(stderr, "no %s/cases.txt (run reference/gen_refs.py)\n", dir.c_str()); return 2; }
    std::mt19937 rng(12345);
    int pass = 0, fail = 0;
    std::string name;
    while (std::getline(list, name)) {
        if (name.empty() || name.find(filter) == std::string::npos) continue;
        std::string why;
        if (runCase(dir, name, rng, why)) ++pass;
        else { ++fail; std::printf("FAIL %s: %s\n", name.c_str(), why.c_str()); }
    }
    std::printf("%d/%d reference cases bit-exact\n", pass, pass + fail);
    return fail ? 1 : 0;
}
