// The effect section: eleven effects behind one dial, two knobs each (RATE and DEPTH change their job with the dial).
// Used on the frozen sound, or on the live input in Live FX mode. Control maths every 16 samples.
// SPDX-License-Identifier: MIT
#pragma once
#include "eg_params.h"
#include <vector>

namespace eg {
class Fx {
    static constexpr int kCtl = 16;
    float sr = 44100;
    std::vector<float> mem[2];
    int size = 0, w = 0, since = 0, ctl = 0;
    int type = DETUNE;
    float sw = 0;                                               // 1 = effect fully in; dips to 0 while the dial moves
    float rate = .5f, depth = .5f, tapTime = 0, lfo = 0, lfo2 = 0, horn = 0, drum = 0, hornHz = .5f, drumHz = .5f, sq = 1;
    float lp[2] = {}, lp2[2] = {}, ap[2][4] = {}, apFb[2] = {}, s1[2] = {}, s2[2] = {};
    float g = .1f, k = 1, apA[2] = {};
    float ratio[2] = {1, 1};
    float smooth(float ms) const { return 1 - std::exp(-1.f / (ms * .001f * sr)); }
    float kSlow = 0, kFast = 0;

    void clear() {
        since = 0; tapTime = 0; sq = 1;
        for (int c = 0; c < 2; c++) { lp[c] = lp2[c] = apFb[c] = s1[c] = s2[c] = 0; for (float& a : ap[c]) a = 0; }
    }
    float read(int c, float d) const {                          // d samples back, linear; nothing older than the last dial move
        d = std::max(1.f, std::min(d, float(size - 4)));
        if (d + 2 > since) return 0;
        int i = int(d); float f = d - i;
        const int m = size - 1;
        return mem[c][(w - i) & m] * (1 - f) + mem[c][(w - i - 1) & m] * f;
    }
    float shifted(int c) const {                                // two crossfading taps; the phase says how far each has slid
        const float len = .055f * sr, p = c ? phaseR : phaseL;
        float q = p + .5f; q -= std::floor(q);
        const float ga = .5f - .5f * sine(p + .25f);
        return read(c, 2 + p * len) * ga + read(c, 2 + q * len) * (1 - ga);
    }
    float phaseL = 0, phaseR = 0;
    void control(float tr, float td, bool live) {
        const float a = 1 - std::exp(-float(kCtl) / (.02f * sr));
        rate += (tr - rate) * a; depth += (td - depth) * a;
        if (type == PHASE) {
            for (int c = 0; c < 2; c++) {
                float f = 210 * std::exp2(3.1f * (.5f + .5f * sine(lfo + c * .08f)) * (.35f + .65f * depth));
                float t = std::tan(3.14159265f * std::min(f / sr, .45f));
                apA[c] = (t - 1) / (t + 1);
            }
        }
        if (type == FILTER) { g = std::tan(3.14159265f * std::min(filterHz(rate) / sr, .45f)); k = 1 / (.6f + 11 * depth * depth); }
        if (type == DETUNE) { float r = std::exp2(cents(rate) / 1200); ratio[0] = r; ratio[1] = 1 / r; }
        if (type == PITCH) ratio[0] = ratio[1] = live ? pitchRatio : 1;
    }
public:
    float pitchRatio = 1;
    void prepare(float s) {
        sr = s; size = 1; while (size < int(1.1f * sr)) size *= 2;
        mem[0].assign(size, 0); mem[1].assign(size, 0);
        kSlow = smooth(120); kFast = smooth(6);
        reset();
    }
    void reset() { w = ctl = 0; sw = 0; lfo = lfo2 = horn = drum = 0; phaseL = phaseR = 0; clear(); }
    // knobs 0..1; on = the EFFECT footswitch; live = PITCH must work on the signal (frozen peaks do it themselves)
    void run(float& l, float& r, int want, float tRate, float tDepth, bool on, bool live) {
        const bool idle = sw < 1e-4f;
        if (want != type && idle) { type = want; rate = tRate; depth = tDepth; clear(); ctl = 0; }
        const bool active = on && want == type && !(type == PITCH && !live);
        sw += ((active ? 1.f : 0.f) - sw) * kFast;
        if (!active && sw < 1e-4f) { sw = 0; if (since) clear(); return; }
        if (--ctl <= 0) { ctl = kCtl; control(tRate, tDepth, live); }
        const float in[2] = {l, r};
        float out[2] = {l, r};
        w = (w + 1) & (size - 1);
        if (since < size) since++;
        switch (type) {
        case DETUNE: case PITCH: {
            for (int c = 0; c < 2; c++) mem[c][w] = in[c];
            const float len = .055f * sr;
            phaseL += (1 - ratio[0]) / len; phaseL -= std::floor(phaseL);
            phaseR += (1 - ratio[1]) / len; phaseR -= std::floor(phaseR);
            float dry = type == PITCH ? 1 - depth : 1 - .5f * depth, wet = type == PITCH ? depth : .72f * depth;
            for (int c = 0; c < 2; c++) out[c] = in[c] * dry + shifted(c) * wet;
            break;
        }
        case ECHO: case DELAY: {
            const float t = echoSec(rate) * sr;
            tapTime = tapTime == 0 ? t : tapTime + (t - tapTime) * kSlow;
            lfo += .55f / sr; lfo -= std::floor(lfo);
            const float level = depth;
            for (int c = 0; c < 2; c++) {
                float d = read(c, tapTime + (type == DELAY ? .0011f * sr * (1 + sine(lfo + c * .25f)) : 0));
                if (type == DELAY) {
                    lp[c] += (d - lp[c]) * std::min(1.f, 6.2832f * 2600 / sr); lp2[c] += (lp[c] - lp2[c]) * std::min(1.f, 6.2832f * 4200 / sr);
                    d = lp2[c]; d = d / std::sqrt(1 + .35f * d * d);
                }
                mem[c][w] = in[c] + d * (type == DELAY ? .52f : .45f);
                out[c] = (in[c] + d * level) * (1 - (type == DELAY ? .42f : .3f) * level);
            }
            break;
        }
        case FLANGE: {
            lfo += flangeHz(rate) / sr; lfo -= std::floor(lfo);
            const float reach = std::min(1.f, rate / .4f);      // the filter matrix opens first, then it starts to move
            for (int c = 0; c < 2; c++) {
                float pos = rate <= .4f ? reach : .5f + .5f * sine(lfo + .25f + c * .06f);
                lp[c] += (pos - lp[c]) * kSlow * 4;
                float d = read(c, sr * .0005f * std::exp2(4.2f * lp[c]));
                mem[c][w] = in[c] + d * depth * .88f;
                out[c] = (in[c] + d) * (.68f - .22f * depth);
            }
            break;
        }
        case PHASE: {
            lfo += expo(.05f, 8, rate) / sr; lfo -= std::floor(lfo);
            for (int c = 0; c < 2; c++) {
                float x = in[c] + apFb[c] * depth * .72f;
                for (int i = 0; i < 4; i++) { float y = apA[c] * x + ap[c][i]; ap[c][i] = x - apA[c] * y; x = y; }
                apFb[c] = x;
                out[c] = (in[c] + x) * (.68f - .16f * depth);
            }
            break;
        }
        case MOD: {                                             // left of noon vibrato, right of noon chorus
            const float hz = expo(.1f, 10, rate), amt = (depth - .5f) * 2, a = std::abs(amt);
            lfo += hz / sr; lfo -= std::floor(lfo);
            const float swing = std::min(.007f, .0045f * a / std::max(.4f, hz)) * sr, mix = amt > 0 ? .5f * std::min(1.f, amt * 4) : 1;
            for (int c = 0; c < 2; c++) {
                mem[c][w] = in[c];
                float d = read(c, .0085f * sr + swing * sine(lfo + (amt > 0 ? c * .25f : 0)));
                out[c] = amt > 0 ? in[c] * (1 - mix * .4f) + d * mix * 1.2f : d;
            }
            break;
        }
        case ROTARY: {
            const float hz = rotorHz(rate);
            hornHz += (hz - hornHz) * (1 / (.9f * sr)); drumHz += (hz * .83f - drumHz) * (1 / (2.4f * sr));
            horn += hornHz / sr; horn -= std::floor(horn); drum += drumHz / sr; drum -= std::floor(drum);
            const float m = .5f * (in[0] + in[1]);
            lp[0] += (m - lp[0]) * std::min(1.f, 6.2832f * 800 / sr); lp[1] += (lp[0] - lp[1]) * std::min(1.f, 6.2832f * 800 / sr);
            mem[0][w] = m - lp[1]; mem[1][w] = lp[1];
            const float hi = std::min(1.f, depth * 2), lo = std::min(1.f, 2 - depth * 2);
            for (int c = 0; c < 2; c++) {
                float a = sine(horn + c * .28f), b = sine(drum + c * .22f);
                float top = read(0, sr * (.0011f + .00042f * a)) * (.72f + .40f * sine(horn + .25f + c * .28f));
                float low = read(1, sr * (.0016f + .00016f * b)) * (.84f + .22f * sine(drum + .25f + c * .22f));
                out[c] = 1.15f * (top * hi * 1.15f + low * lo) + .12f * in[c];
            }
            break;
        }
        case TREM1: case TREM2: {
            lfo += expo(.5f, 16, rate) / sr; lfo -= std::floor(lfo);
            sq += ((lfo < .5f ? 1.f : 0.f) - sq) * kFast * 2;
            const float a = 1 - depth * (type == TREM1 ? .5f - .5f * sine(lfo + .25f) : 1 - sq);
            out[0] = in[0] * a; out[1] = in[1] * a;
            break;
        }
        default: {                                              // FILTER: two-pole low pass
            const float a1 = 1 / (1 + g * (g + k)), trim = 1 / (1 + .55f * depth);
            for (int c = 0; c < 2; c++) {
                float v3 = in[c] - s2[c], v1 = a1 * (s1[c] + g * v3), v2 = s2[c] + g * v1;
                s1[c] = 2 * v1 - s1[c]; s2[c] = 2 * v2 - s2[c];
                out[c] = v2 * trim;
            }
        }
        }
        l += (out[0] - l) * sw; r += (out[1] - r) * sw;
    }
};
}  // namespace eg
