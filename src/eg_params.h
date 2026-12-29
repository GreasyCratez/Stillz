// Stillz: parameter order (permanent once released) and the small curves that turn knobs into units.
// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cmath>

namespace eg {
enum P {
    LEVEL, DRY, EFFECT, ATTACK, DECAY, THRESH, LAYER, GLISS, RATE, DEPTH, TYPE, FXON, MODE, FREEZE, GRAB, LOCK, CLOCK, LOWCUT, WIDTH, EXP, EXPMODE,
    T_ATTACK, T_DECAY, T_THRESH, T_LAYER, T_GLISS, T_RATE, T_DEPTH,
    B_DRIFT, B_STRETCH, B_ROT, B_STICK, B_CRUSH, B_BLEED, B_READ, B_BEND, COUNT
};
enum Mode { MOMENT, SUSTAIN, AUTO, LATCH, LIVE };
enum Type { DETUNE, ECHO, DELAY, FLANGE, PHASE, MOD, ROTARY, TREM1, TREM2, PITCH, FILTER };

inline float clampf(float x, float lo = 0, float hi = 1) { return std::max(lo, std::min(hi, x)); }
inline float expo(float lo, float hi, float t) { return lo * std::pow(hi / lo, clampf(t)); }
inline float sine(float ph) {                                   // ph in turns; about 0.1 % off
    float x = (ph - std::floor(ph)) * 2 - 1, y = -4 * x * (1 - std::abs(x));
    return y + .225f * (y * std::abs(y) - y);
}
// knobs 0..1
inline float gainOf(float k) { return 1.41254f * k; }           // fully up = +3 dB
inline float attackSec(float k) { return expo(.004f, 5, k); }
inline bool  endless(float k) { return k >= .995f; }
inline float decaySec(float k) { return expo(.05f, 20, k); }    // time to -60 dB
inline float glissSec(float k) { return k < .005f ? 0 : expo(.04f, 5, k); }
inline float threshDb(float k) { return -8 - 54 * k; }
inline float lfoHz(float k) { return expo(.05f, 12, k); }
inline float echoSec(float k) { return expo(.04f, 1, k); }
inline float flangeHz(float k) { return k <= .4f ? 0 : expo(.04f, 6, (k - .4f) / .6f); }   // from 11 o'clock the matrix starts to move
inline float rotorHz(float k) { return expo(.5f, 8, k); }
inline float filterHz(float k) { return expo(60, 14000, k); }
inline float cents(float k) { return 1 + 34 * k; }
inline int semis(float k) {                                     // major scale plus minor third and seventh, either way
    static const int up[] = {0, 2, 3, 4, 5, 7, 9, 10, 11, 12}, down[] = {0, -1, -2, -3, -5, -7, -8, -9, -10, -12};
    float t = (k - .5f) * 2;
    int i = std::min(9, int(std::abs(t) * 9 + .5f));
    return t < 0 ? down[i] : up[i];
}
}  // namespace eg
