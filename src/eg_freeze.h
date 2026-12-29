// The freezer. A freeze is one analysed picture of the last 93 ms, held as spectral peaks that each turn at their own
// true frequency, so it sustains for ever without a loop point.
//
//   input ring -> two windowed frames 256 samples apart -> FFT -> peaks (region of bins, true frequency)
//   voices (up to 6: the newest, the layered older ones, the ones fading out) -> one shared inverse FFT -> overlap-add
//
// Gliss: every new peak starts at the old sound's peak that sits at the same share of the total weight (a monotone
// transport map after Henderson and Solomon's "Audio Transport"), then slides home. A chord glides as a chord.
// The first frame of a voice gets a "primer" frame, so a freeze speaks at once and does not wait for the overlap to build.
//
// All work is cut into small jobs, spread over the hop. Nothing is allocated after prepare().
// SPDX-License-Identifier: MIT
#pragma once
#include "eg_params.h"
#include <cstdint>
#include <vector>

namespace eg {
struct Bends { bool on = false; float drift = 0, stretch = 0, rot = 0, stick = 0; int read = 0; };

struct FreezeCtl {
    float attack = .004f, decay = 1, layer = 0, gliss = 0;
    bool endless = false, holding = true, fadeInAuto = false;   // fadeInAuto: the sound decays on its own (Auto mode)
    float release = .5f;                                        // seconds to -60 dB once let go
    float pitch = 1, pitchMix = 0;                              // the PITCH effect, done on the peaks
    Bends bend;
};

class Freezer {
    static constexpr int kVoices = 6, kPeaks = 512, kSlots = 32;
    static constexpr float kPi = 3.14159265f;
    struct Voice {
        bool live = false, fresh = false;
        int n = 0;
        std::vector<float> re[2], im[2];                        // the captured bins
        int lo[kPeaks], hi[kPeaks];
        float bin[kPeaks], mass[kPeaks], lr[kPeaks];            // true frequency in bins; weight; log ratio to the glide's start
        float ph[kPeaks][2];                                    // turns
        float gain = 1, target = 1, rel = 1, sum = 0, age = 0, glide = 0, attack = .004f, fall = .04f;
        uint32_t order = 0;
    };
    int N = 4096, bits = 12, H = 1024, B = 2049, step = 32, D = 256;
    float sr = 44100;
    std::vector<float> win, prime, twRe, twIm, ring[2], ola[2], aR, aI, bR, bI, wR, wI, sR[2], sI[2], mag;
    std::vector<int> rev;
    Voice v[kVoices];
    FreezeCtl c;
    int wpos = 0, opos = 0, tick = 0, slot = 0;
    int ajob = -1, sjob = -1, sjobs = 0, primer = -1;
    uint32_t orders = 0, hopCount = 0;
    float norm = 1, lean = 0;
    bool again = false, quiet = false;

    static uint32_t hash(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16); }
    static float unit(uint32_t x) { return float(hash(x) >> 8) * (1.f / 16777216.f); }

    void swapBits(std::vector<float>& r, std::vector<float>& i) {
        for (int k = 0; k < N; k++) if (int j = rev[k]; j > k) { std::swap(r[k], r[j]); std::swap(i[k], i[j]); }
    }
    void pass(std::vector<float>& r, std::vector<float>& i, int s, float sign) {   // one radix-2 stage, s = 0 .. bits-1
        const int h = 1 << s;
        const float *wr = &twRe[h], *wi = &twIm[h];
        for (int a = 0; a < N; a += 2 * h) {
            float *r0 = &r[a], *i0 = &i[a], *r1 = r0 + h, *i1 = i0 + h;
            for (int k = 0; k < h; k++) {
                float ti = wi[k] * sign, x = r1[k] * wr[k] - i1[k] * ti, y = r1[k] * ti + i1[k] * wr[k];
                r1[k] = r0[k] - x; i1[k] = i0[k] - y; r0[k] += x; i0[k] += y;
            }
        }
    }
    // the frame that ended `back` samples ago; its middle goes to index 0, so phases are read at the middle
    // returns where the sound's weight lies in the frame, in samples from its middle: not 0 when a note began or fades in it
    float load(std::vector<float>& r, std::vector<float>& i, int end) {
        const int m = int(ring[0].size()) - 1;
        float sum = 1e-9f, at = 0;
        for (int k = 0; k < N; k++) {
            int p = (end - N + k) & m, q = (k + N / 2) & (N - 1);
            r[q] = ring[0][p] * win[k]; i[q] = ring[1][p] * win[k];
            const float a = std::abs(r[q]) + std::abs(i[q]);
            sum += a; at += a * float(k - N / 2);
        }
        return at / sum;
    }
    float freqNow(const Voice& o, int p) const { return o.bin[p] * std::exp(o.lr[p] * (1 - glideAt(o, o.age))); }
    float glideAt(const Voice& o, float age) const {
        if (o.glide <= 0) return 1;
        float u = clampf(age / (o.glide * sr));
        return u * u * (3 - 2 * u);
    }
    void analyse() {                                            // the captured spectra -> a new voice
        float top = 0;
        for (int k = 1; k < B - 1; k++) {
            int j = N - k;
            float lr = .5f * (aR[k] + aR[j]), li = .5f * (aI[k] - aI[j]), rr = .5f * (aI[k] + aI[j]), ri = .5f * (aR[j] - aR[k]);
            mag[k] = lr * lr + li * li + rr * rr + ri * ri;
            top = std::max(top, mag[k]);
        }
        quiet = top < N * N * 1e-9f;                            // about -80 dB: nothing there to freeze
        if (quiet) return;
        const Voice* old = nullptr;
        for (auto& o : v) if (o.live && (!old || o.order > old->order)) old = &o;
        Voice* n = nullptr;
        for (auto& o : v) if (!o.live) { n = &o; break; }
        if (!n) {
            for (auto& o : v) if (&o != old && (!n || o.gain * o.rel < n->gain * n->rel || (o.gain * o.rel == n->gain * n->rel && o.order < n->order))) n = &o;
        }
        for (int k = 1; k < B - 1; k++) {
            int j = N - k;
            n->re[0][k] = .5f * (aR[k] + aR[j]); n->im[0][k] = .5f * (aI[k] - aI[j]);
            n->re[1][k] = .5f * (aI[k] + aI[j]); n->im[1][k] = .5f * (aR[j] - aR[k]);
        }
        int count = 0, from = 1;
        mag[0] = mag[B - 1] = 0;
        const float floor_ = top * 1e-8f;
        for (int k = 2; k < B - 2 && count < kPeaks; k++) {
            if (mag[k] < floor_ || mag[k] < mag[k - 1] || mag[k] <= mag[k + 1] || mag[k] < mag[k - 2] || mag[k] <= mag[k + 2]) continue;
            if (count) {                                        // the border lies at the lowest bin between two peaks
                int prev = int(n->bin[count - 1]), b = prev;
                for (int q = prev; q <= k; q++) if (mag[q] < mag[b]) b = q;
                n->hi[count - 1] = b; from = b;
            }
            n->lo[count] = from; n->bin[count] = float(k); count++;
        }
        if (!count) { quiet = true; n->live = false; return; }
        n->hi[count - 1] = B - 1;
        n->n = count; n->sum = 0;
        for (int p = 0; p < count; p++) {
            int k = int(n->bin[p]), j = N - k;
            // true frequency: how far the peak turned between the two frames (the louder channel is asked)
            float l = n->re[0][k] * n->re[0][k] + n->im[0][k] * n->im[0][k], r = n->re[1][k] * n->re[1][k] + n->im[1][k] * n->im[1][k];
            float br, bi, ar, ai;
            if (l >= r) { br = .5f * (bR[k] + bR[j]); bi = .5f * (bI[k] - bI[j]); ar = n->re[0][k]; ai = n->im[0][k]; }
            else { br = .5f * (bI[k] + bI[j]); bi = .5f * (bR[j] - bR[k]); ar = n->re[1][k]; ai = n->im[1][k]; }
            float turn = std::atan2(ai * br - ar * bi, ar * br + ai * bi) / (2 * kPi), want = float(k) * D / N;
            float off = turn - want;
            off -= std::floor(off + .5f);
            // a note that starts inside the frames moves less than D between them (lean): without this Auto is 10 cents off
            const float moved = std::max(D * .25f, D + lean);
            n->bin[p] = clampf(k + clampf(off * N / moved, -1.2f, 1.2f), .5f, float(B - 2));
            float e = 0;
            for (int q = n->lo[p]; q < n->hi[p]; q++) e += mag[q];
            n->mass[p] = std::sqrt(e); n->sum += n->mass[p];
            n->lr[p] = 0;
            n->ph[p][0] = n->ph[p][1] = 0;
        }
        n->glide = 0;
        if (c.gliss > 0 && old && old != n && old->sum > 0) {
            int q = 0;
            float have = old->mass[0] / old->sum, at = 0;
            for (int p = 0; p < count; p++) {
                float mid = (at + .5f * n->mass[p]) / n->sum;
                at += n->mass[p];
                while (have < mid && q < old->n - 1) have += old->mass[++q] / old->sum;
                n->lr[p] = clampf(std::log(freqNow(*old, q) / n->bin[p]), -1.4f, 1.4f);
            }
            n->glide = c.gliss;
        }
        const float blend = std::max(c.gliss > 0 ? .06f : .05f, std::min(c.attack, 2.f));
        for (auto& o : v) if (o.live && &o != n) { o.target *= c.layer; o.fall = blend; }
        n->attack = c.attack;
        n->gain = n->target = 1; n->rel = 1; n->fall = .05f; n->age = 0; n->order = ++orders;
        n->fresh = true; n->live = true;
    }
    void render(Voice& o, float gain, bool advance, float dAge) {
        const float g0 = gain * (1 - c.pitchMix), g1 = gain * c.pitchMix;
        const Bends& b = c.bend;
        const float home = 1 - glideAt(o, o.age);
        for (int p = 0; p < o.n; p++) {
            float f = o.bin[p];
            if (home > 0) f *= std::exp(o.lr[p] * home);
            bool mute = false, stuck = false;
            if (b.on) {
                uint32_t id = o.order * 977u + uint32_t(p);
                if (b.drift > 0) f *= 1 + .035f * b.drift * sine(unit(id) + float(hopCount) * H / sr * (.15f + .9f * unit(id + 77777)));
                if (b.stretch > 0) f *= std::exp(.45f * b.stretch * std::log(std::max(1.f, f * sr / N / 160)) * .5f);
                if (b.rot > 0) mute = unit(id * 31 + hopCount / 5) < b.rot * .85f;
                if (b.read == 1) mute = mute || !(p & 1);
                if (b.read == 2) mute = mute || f * sr / N < 700;
                stuck = b.stick > 0 && unit(id + 4242) < b.stick;
            }
            for (int w = 0; w < 2; w++) {
                const float g = w ? g1 : g0, fw = w ? f * c.pitch : f;
                if (!mute && g > 1e-5f && fw < B - 3) {
                    float a = stuck ? 0 : o.ph[p][w];
                    const float cr = g * sine(a + .25f), ci = g * sine(a);
                    const int s = int(std::floor(fw - o.bin[p] + .5f));
                    const int k0 = std::max(o.lo[p], 1 - s), k1 = std::min(o.hi[p], B - 1 - s);
                    for (int ch = 0; ch < 2; ch++) {
                        const float *re = o.re[ch].data(), *im = o.im[ch].data();
                        float *xr = sR[ch].data() + s, *xi = sI[ch].data() + s;
                        for (int k = k0; k < k1; k++) { xr[k] += re[k] * cr - im[k] * ci; xi[k] += re[k] * ci + im[k] * cr; }
                    }
                }
                if (advance) { float a = o.ph[p][w] + fw * dAge / N; o.ph[p][w] = a - std::floor(a); }
            }
        }
        if (advance) o.age += dAge;
    }
    void clearSpec() { for (int ch = 0; ch < 2; ch++) { std::fill(sR[ch].begin(), sR[ch].end(), 0.f); std::fill(sI[ch].begin(), sI[ch].end(), 0.f); } }
    void packSpec() {
        wR[0] = wI[0] = wR[N / 2] = wI[N / 2] = 0;
        for (int k = 1; k < B - 1; k++) {
            wR[k] = sR[0][k] - sI[1][k]; wI[k] = sI[0][k] + sR[1][k];
            wR[N - k] = sR[0][k] + sI[1][k]; wI[N - k] = sR[1][k] - sI[0][k];
        }
        swapBits(wR, wI);
    }
    void envelopes() {                                          // once per hop, for the frame about to be made
        const float dt = H / sr;
        norm = 0;
        for (auto& o : v) if (o.live) {
            if (!o.fresh) {
                o.gain += (o.target - o.gain) * std::min(1.f, dt * 3 / std::max(o.fall, dt * 3));
                float t = c.holding ? (c.fadeInAuto && !c.endless && o.age > o.attack * sr ? c.decay : 0) : c.release;
                if (t > 0) o.rel *= std::exp(-6.9f * dt / t);
            }
            if (o.gain * o.rel < 1e-4f) { o.live = false; continue; }
            float g = o.gain * o.rel;
            norm += g * g;
        }
        norm = 1 / std::sqrt(std::max(1.f, norm));
        primer = -1;
        for (int i = 0; i < kVoices; i++) if (v[i].live && v[i].fresh) primer = i;
    }
    float envOf(const Voice& o, float age) const { return o.gain * o.rel * norm * std::min(1.f, age / (o.attack * sr)); }
    void overlap(bool first) {
        const int m = 2 * N - 1, start = (opos + (kSlots - slot) * step - tick) & m;       // the next hop's first sample
        const float k = 1.f / N;
        if (first) {                                            // the primer's second half: from the voice's start onwards
            const float ramp = 1 / std::max(1.f, v[primer].attack * sr);
            for (int i = 0; i < N / 2; i++) {
                float g = prime[i] * k * std::min(1.f, i * ramp);
                ola[0][(start + i) & m] += wR[i] * g; ola[1][(start + i) & m] += wI[i] * g;
            }
        } else for (int i = 0; i < N; i++) {
            int q = (i + N / 2) & (N - 1);
            float g = win[i] * k * (1 / 1.5f);
            ola[0][(start + i) & m] += wR[q] * g; ola[1][(start + i) & m] += wI[q] * g;
        }
    }
    void synthJob() {
        int j = sjob++;
        if (j == 0) {
            envelopes();
            bool any = false;
            for (auto& o : v) any = any || o.live;
            if (!any) { sjob = -1; return; }
            sjobs = 1 + (primer >= 0 ? bits + 3 : 0) + 1 + kVoices + 1 + bits + 1;
            if (primer >= 0) sjob = 1; else sjob = 1 + bits + 3;
            return;
        }
        if (j <= bits + 3) {                                    // the primer: only the new voice, read at its very start
            if (j == 1) { clearSpec(); render(v[primer], v[primer].gain * norm, false, 0); }
            else if (j == 2) packSpec();
            else if (j < bits + 3) pass(wR, wI, j - 3, 1);
            else overlap(true);
            return;
        }
        j -= bits + 4;
        if (j == 0) { clearSpec(); return; }
        if (j <= kVoices) {
            Voice& o = v[j - 1];
            if (!o.live || (o.fresh && j - 1 != primer)) return;       // a voice born during this frame waits for the next one
            if (o.fresh) {                                      // from the start to the middle of the first frame
                for (int p = 0; p < o.n; p++) for (int w = 0; w < 2; w++) {
                    float a = o.ph[p][w] + freqNow(o, p) * (w ? c.pitch : 1) * .5f;
                    o.ph[p][w] = a - std::floor(a);
                }
                o.fresh = false; o.age = N / 2.f;
            }
            render(o, envOf(o, o.age), true, float(H));
            return;
        }
        j -= kVoices + 1;
        if (j == 0) packSpec();
        else if (j <= bits) pass(wR, wI, j - 1, 1);
        else { overlap(false); sjob = -1; hopCount++; }
    }
    void analysisJob() {
        int j = ajob++;
        if (j < bits) pass(aR, aI, j, -1);
        else if (j < 2 * bits) pass(bR, bI, j - bits, -1);
        else { analyse(); ajob = -1; }
    }
    void begin() {
        lean = load(aR, aI, wpos); lean -= load(bR, bI, wpos - D);
        swapBits(aR, aI); swapBits(bR, bI);
        ajob = 0; again = false;
    }
public:
    bool waitForSound = false;                                  // set when a freeze found silence: the owner then waits for a note
    void prepare(float rate) {
        sr = rate;
        bits = rate > 65000 ? 13 : 12; if (rate > 130000) bits = 14;
        N = 1 << bits; H = N / 4; B = N / 2 + 1; step = H / kSlots; D = N / 16;
        win.assign(N, 0); prime.assign(N / 2, 0); twRe.assign(N, 0); twIm.assign(N, 0); rev.assign(N, 0); mag.assign(B, 0);
        for (int i = 0; i < N; i++) {
            win[i] = .5f - .5f * std::cos(2 * kPi * i / N);
            int r = 0; for (int b = 0; b < bits; b++) if (i >> b & 1) r |= 1 << (bits - 1 - b);
            rev[i] = r;
        }
        for (int h = 1; h < N; h *= 2) for (int k = 0; k < h; k++) { twRe[h + k] = float(std::cos(3.14159265358979 * k / h)); twIm[h + k] = float(std::sin(3.14159265358979 * k / h)); }
        for (int i = 0; i < N / 2; i++) {                       // what the coming frames do not yet cover, over the window already on it
            float cover = 0;
            for (int s = 0; s <= i; s += H) cover += win[i - s] * win[i - s];
            prime[i] = std::min(2.f, std::max(0.f, 1 - cover / 1.5f) / std::max(1e-4f, win[i + N / 2]));
        }
        for (int ch = 0; ch < 2; ch++) { ring[ch].assign(N * 2, 0); ola[ch].assign(N * 2, 0); sR[ch].assign(B, 0); sI[ch].assign(B, 0); for (auto& o : v) { o.re[ch].assign(B, 0); o.im[ch].assign(B, 0); } }
        for (auto* a : {&aR, &aI, &bR, &bI, &wR, &wI}) a->assign(N, 0);
        reset();
    }
    void reset() {
        for (auto& o : v) o.live = o.fresh = false;
        for (int ch = 0; ch < 2; ch++) { std::fill(ring[ch].begin(), ring[ch].end(), 0.f); std::fill(ola[ch].begin(), ola[ch].end(), 0.f); }
        wpos = opos = tick = slot = 0; ajob = sjob = -1; orders = hopCount = 0; again = quiet = waitForSound = false;
    }
    void set(const FreezeCtl& k) { c = k; }
    void freeze() { if (ajob < 0) begin(); else again = true; }
    bool sounding() const { for (auto& o : v) if (o.live) return true; return false; }
    // one sample: the input goes into the memory, the frozen sound comes out
    void tickIn(float l, float r, float& outL, float& outR) {
        const int m = int(ring[0].size()) - 1;
        ring[0][wpos] = l; ring[1][wpos] = r; wpos = (wpos + 1) & m;
        outL = ola[0][opos]; outR = ola[1][opos]; ola[0][opos] = ola[1][opos] = 0; opos = (opos + 1) & (2 * N - 1);
        if (++tick < step) return;
        tick = 0;
        if (++slot >= kSlots) slot = 0;
        if (ajob >= 0) {
            for (int i = 0; i < 2 && ajob >= 0; i++) analysisJob();
            if (ajob < 0) { if (quiet) { waitForSound = true; quiet = false; } if (again) begin(); }
        }
        if (slot == 8) sjob = 0;                                // a frame is made in the last three quarters of the hop
        for (int i = 0; i < 2 && sjob >= 0; i++) synthJob();
    }
};
}  // namespace eg
