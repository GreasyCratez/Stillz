// Stillz: what the engine really does, measured. Includes the plugin itself; runs in seconds.
#define GC_PLUGIN_ENTRY(C)
#include "../src/Stillz.cpp"
#include <chrono>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
static int bad = 0;
static void check(bool ok, const char* fmt, double a = 0, double b = 0, double c = 0) { std::fputs(ok ? "  ok    " : "  FAIL  ", stdout); std::printf(fmt, a, b, c); std::puts(""); bad += !ok; }
using Buf = std::vector<float>;
struct Rig {
    std::unique_ptr<Stillz> own{new Stillz}; Stillz& e = *own; double sr; int block; double t = 0; long long at = 0; mpc::Transport tr;
    Rig(double s = 44100, int b = 128) : sr(s), block(b) { e.internalSetSampleRate(s); e.internalSetBlockSize(b); e.internalResume(); }
    Rig& set(std::initializer_list<std::pair<int, float>> l) { for (auto& p : l) e.set(p.first, p.second); return *this; }
    Rig& program(int i) { e.setProgram(i); return *this; }
    // f(time, channel) -> output (two channels, one after the other)
    void run(double sec, const std::function<float(double, int)>& f, Buf& L, Buf& R) {
        mpc::ScopedDenormalsOff off;
        Buf a(block), b(block);
        for (int left = int(sec * sr); left > 0; left -= block) {
            int n = std::min(block, left);
            for (int i = 0; i < n; i++) { const double now = double(at + i) / sr; a[i] = f(now, 0); b[i] = f(now, 1); }
            float* io[2] = {a.data(), b.data()};
            mpc::ProcessContext c; c.inputs = io; c.outputs = io; c.numInputs = c.numOutputs = 2; c.numFrames = n; c.sampleRate = sr; c.transport = tr;
            e.process(c);
            if (tr.playing) tr.ppqPos += n / sr * tr.bpm / 60;
            L.insert(L.end(), a.begin(), a.begin() + n); R.insert(R.end(), b.begin(), b.begin() + n); at += n; t = double(at) / sr;
        }
    }
    Buf run(double sec, const std::function<float(double, int)>& f) { Buf l, r; run(sec, f, l, r); return l; }
};
static const double TAU = 6.283185307179586;
static float zero(double, int) { return 0; }
static float pluck(double t, double hz, double tau = .8) { if (t < 0) return 0; double s = 0; for (int h = 1; h <= 8; h++) s += std::sin(TAU * hz * h * t) / (h * 1.4) * std::exp(-t / tau * (1 + .15 * h)); return float(.3 * s * std::min(1., t / .003)); }
static double rms(const Buf& x, double sr, double a, double b) { double s = 0; size_t i0 = size_t(a * sr), i1 = std::min(x.size(), size_t(b * sr)); for (size_t i = i0; i < i1; i++) s += x[i] * x[i]; return std::sqrt(s / std::max<size_t>(1, i1 - i0)); }
static double db(double x) { return 20 * std::log10(std::max(1e-9, x)); }
static double amp(const Buf& x, double sr, double hz, double a, double len) { double c = 0, s = 0, w = 0; int n = int(len * sr), i0 = int(a * sr); for (int i = 0; i < n; i++) { double g = .5 - .5 * std::cos(TAU * i / n), p = TAU * hz * i / sr; c += g * x[i0 + i] * std::cos(p); s += g * x[i0 + i] * std::sin(p); w += g; } return 2 * std::sqrt(c * c + s * s) / w; }
static double peakHz(const Buf& x, double sr, double lo, double hi, double a, double len) { double best = lo, m = 0; for (int pass = 0; pass < 4; pass++) { double st = (hi - lo) / 60; m = 0; for (double f = lo; f <= hi; f += st) { double v = amp(x, sr, f, a, len); if (v > m) { m = v; best = f; } } lo = best - st; hi = best + st; } return best; }
static double cent(double a, double b) { return 1200 * std::log2(a / b); }

int main(int argc, char** argv) {
    const int only = argc > 1 ? std::atoi(argv[1]) : -1;      // one section, so they can run side by side
    setvbuf(stdout, nullptr, _IONBF, 0);
    auto two = [](double t, int) { return pluck(t - .2, 146.83, .25) + pluck(t - 2.2, 220, .25); };
    if (only < 0 || only == 0) {
    std::puts("-- bypass");
    { Rig r; r.set({{FREEZE, 0}, {B_BLEED, 90}, {TYPE, ECHO}}); std::mt19937 g(1); std::uniform_real_distribution<float> u(-.8f, .8f); Buf in; auto out = r.run(1, [&](double, int c) { float v = u(g); if (!c) in.push_back(v); return v; });
      double d = 0; for (size_t i = 0; i < out.size(); i++) d = std::max(d, double(std::abs(out[i] - in[i]))); check(d == 0, "released: output is the input, bit for bit (%g)", d); }
    }
    if (only < 0 || only == 1) {
    std::puts("-- freeze by hand (Moment, Latch)");
    for (double sr : {44100., 48000., 96000.}) {
        Rig r(sr); r.set({{MODE, MOMENT}, {DRY, 0}, {EFFECT, 70.8f}, {ATTACK, 0}, {DECAY, 50}, {FXON, 0}, {FREEZE, 0}});
        auto tone = [](double t, int c) { return float(.2 * std::sin(TAU * 220 * t) + .1 * std::sin(TAU * 329.63 * t + c)); };
        r.run(.5, tone); r.set({{FREEZE, 1}}); auto o = r.run(.02, tone); auto p = r.run(8, zero); o.insert(o.end(), p.begin(), p.end());
        double in = std::sqrt(.02 + .005), first = .03; while (first < .5 && rms(o, sr, first, first + .01) < in * .5) first += .002;
        check(first < .06, "%.0f Hz: speaks %.0f ms after the press", sr, first * 1000);
        check(std::abs(cent(peakHz(o, sr, 210, 230, 1, 2), 220)) < 1.5 && std::abs(cent(peakHz(o, sr, 320, 340, 1, 2), 329.63)) < 1.5, "both notes in tune: %.2f and %.2f cents", cent(peakHz(o, sr, 210, 230, 1, 2), 220), cent(peakHz(o, sr, 320, 340, 1, 2), 329.63));
        check(std::abs(db(rms(o, sr, 1, 2) / in)) < 1 && std::abs(db(rms(o, sr, 6, 8) / rms(o, sr, .3, 2))) < .3, "level %.2f dB against the input, %.2f dB change in 6 s", db(rms(o, sr, 1, 2) / in), db(rms(o, sr, 6, 8) / rms(o, sr, .3, 2)));
        double lo = 1e9, hi = 0; for (double t = .1; t < .5; t += .02) { double v = rms(o, sr, t, t + .1); lo = std::min(lo, v); hi = std::max(hi, v); }
        check(db(hi / lo) < 1.2, "no bump while it builds up (%.2f dB)", db(hi / lo));
        r.set({{FREEZE, 0}}); auto q = r.run(2.5, zero); check(rms(q, sr, 2.2, 2.5) < 1e-3 * in, "let go: gone after its decay (%.0f dB)", db(rms(q, sr, 2.2, 2.5) / in));
    }
    { Rig r; r.set({{MODE, LATCH}, {DRY, 0}, {DECAY, 100}, {FXON, 0}, {FREEZE, 0}}); r.run(.3, zero); r.set({{FREEZE, 1}}); auto s = r.run(.5, zero); auto o = r.run(3, [](double t, int) { return pluck(t - 1, 196); });
      check(rms(s, 44100, 0, .5) < 1e-5 && rms(o, 44100, 2, 3) > .02, "Latch pressed in silence waits for the next note (%.1f dB)", db(rms(o, 44100, 2, 3)));
      r.set({{FREEZE, 0}}); auto q = r.run(2.6, zero); check(rms(q, 44100, 2.2, 2.6) < 1e-4, "bypass fades within 2 s even when Endless (%.0f dB)", db(rms(q, 44100, 2.2, 2.6))); }
    }
    if (only < 0 || only == 2) {
    std::puts("-- Auto");
    { Rig r; r.set({{DRY, 0}, {ATTACK, 0}, {DECAY, 100}, {FXON, 0}}); auto o = r.run(4.5, two);
      check(std::abs(cent(peakHz(o, 44100, 140, 155, 1, 1), 146.83)) < 2 && std::abs(cent(peakHz(o, 44100, 210, 230, 3, 1), 220)) < 2, "each note replaces the last, in tune (%.2f, %.2f cents)", cent(peakHz(o, 44100, 140, 155, 1, 1), 146.83), cent(peakHz(o, 44100, 210, 230, 3, 1), 220));
      check(db(amp(o, 44100, 146.83, 3, 1) / amp(o, 44100, 146.83, 1, 1)) < -40, "Layer 0: the old note is gone (%.0f dB)", db(amp(o, 44100, 146.83, 3, 1) / amp(o, 44100, 146.83, 1, 1))); }
    { Rig r; r.set({{DRY, 0}, {ATTACK, 0}, {DECAY, 100}, {FXON, 0}, {LAYER, 100}}); auto o = r.run(4.5, two); double k = db(amp(o, 44100, 146.83, 3, 1) / amp(o, 44100, 220, 3, 1)); check(std::abs(k) < 4, "Layer 100: both sound (%.1f dB apart)", k); }
    { Rig r; r.set({{DRY, 0}, {ATTACK, 0}, {DECAY, 100}, {FXON, 0}, {GLISS, 65}}); auto o = r.run(5.5, two); std::printf("        glide 146.8 -> 220:");
      double last = 0; bool up = true; for (double t = 2.3; t < 4.4; t += .15) { double f = peakHz(o, 44100, 130, 240, t, .12); std::printf(" %.0f", f); up = up && f > last - 3; last = f; } std::puts("");
      check(up && std::abs(cent(peakHz(o, 44100, 205, 235, 4.4, 1), 220)) < 2, "Gliss (%.2f s) climbs and lands in tune (%.2f cents)", glissSec(.65f), cent(peakHz(o, 44100, 205, 235, 4.4, 1), 220)); }
    // A3 and C4 are 41 Hz apart: inside a 93 ms picture they lean on each other by a few cents
    { auto chords = [](double t, int) { float s = 0; for (double f : {196., 246.94, 293.66}) s += .5f * pluck(t - .2, f, .3); for (double f : {220., 261.63, 329.63}) s += .5f * pluck(t - 2.2, f, .3); return s; };
      Rig r; r.set({{DRY, 0}, {ATTACK, 0}, {DECAY, 100}, {FXON, 0}, {GLISS, 60}}); auto o = r.run(5.5, chords);
      double c1 = cent(peakHz(o, 44100, 214, 226, 4.4, 1), 220), c2 = cent(peakHz(o, 44100, 255, 268, 4.4, 1), 261.63), c3 = cent(peakHz(o, 44100, 322, 337, 4.4, 1), 329.63); check(std::abs(c1) < 9 && std::abs(c2) < 5 && std::abs(c3) < 5, "a chord glides into a chord and lands (%.1f, %.1f, %.1f cents)", c1, c2, c3); }
    { Rig r; r.set({{DRY, 0}, {ATTACK, 0}, {DECAY, 60}, {FXON, 0}}); auto o = r.run(5, two); check(db(rms(o, 44100, 1.8, 2.1) / rms(o, 44100, .5, .7)) < -15, "Decay %.1f s fades on its own (%.0f dB)", decaySec(.6f), db(rms(o, 44100, 1.8, 2.1) / rms(o, 44100, .5, .7))); }
    { Rig r; r.set({{DRY, 0}, {DECAY, 100}, {FXON, 0}}); auto o = r.run(1.5, two); r.set({{LOCK, 1}}); auto p = r.run(3, two); check(amp(p, 44100, 146.83, 1.7, 1) > 5 * amp(p, 44100, 220, 1.7, 1), "Lock keeps the old note"); }
    { Rig r; r.set({{DRY, 0}, {THRESH, 10}, {FXON, 0}}); auto o = r.run(1.5, [&](double t, int c) { return .1f * two(t, c); }); Rig q; q.set({{DRY, 0}, {THRESH, 100}, {FXON, 0}}); auto p = q.run(1.5, [&](double t, int c) { return .1f * two(t, c); }); check(rms(o, 44100, 0, 1.5) < 1e-5 && rms(p, 44100, .5, 1.5) > 1e-3, "Threshold: soft notes ignored low (%.0f dB), taken high (%.0f dB)", db(rms(o, 44100, 0, 1.5)), db(rms(p, 44100, .5, 1.5))); }
    { Rig r; r.set({{DRY, 0}, {ATTACK, 0}, {DECAY, 100}, {FXON, 0}}); auto o = r.run(1, two); double f = .2; while (f < 1 && rms(o, 44100, f, f + .01) < .02) f += .002; check(f - .2 < .13, "Auto speaks %.0f ms after the note", (f - .2) * 1000); }
    { Rig r; r.set({{MODE, LATCH}, {FREEZE, 0}, {DRY, 0}, {ATTACK, 0}, {FXON, 0}}); auto f = [](double t, int) { return float(.2 * std::sin(TAU * (t < 1 ? 300 : 500) * t)); }; r.run(.5, f); r.set({{FREEZE, 1}}); r.run(1, f); auto a = r.run(.5, f); r.set({{GRAB, 1}}); r.run(.3, f); auto b = r.run(.5, f); check(amp(a, 44100, 300, 0, .4) > 10 * amp(a, 44100, 500, 0, .4) && amp(b, 44100, 500, 0, .4) > 10 * amp(b, 44100, 300, 0, .4), "Grab swaps the held sound for the present one"); }
    }
    if (only < 0 || only == 3) {
    std::puts("-- clock");
    { Rig r; r.tr.valid = r.tr.playing = r.tr.tempoValid = r.tr.ppqValid = true; r.tr.bpm = 120; r.set({{MODE, LATCH}, {DRY, 0}, {CLOCK, 3}, {ATTACK, 0}, {FXON, 0}});
      auto o = r.run(4, [](double t, int) { return float(.2 * std::sin(TAU * (std::fmod(t, 1.) < .5 ? 300 : 500) * t)); });
      int good = 0; for (int k = 2; k < 7; k++) { double a = amp(o, 44100, 300, k * .5 + .2, .25), b = amp(o, 44100, 500, k * .5 + .2, .25); good += (k & 1) ? a > b * 3 : b > a * 3; } check(good == 5, "1/4 at 120 BPM takes a new still on every beat (%.0f of 5)", good); }
    }
    if (only < 0 || only == 4) {
    std::puts("-- effects");
    { auto base = [&](int type, float rate, float depth, bool live) { Rig r; r.set({{MODE, live ? LIVE : AUTO}, {DRY, 0}, {ATTACK, 0}, {DECAY, 100}, {TYPE, float(type)}, {RATE, rate}, {DEPTH, depth}, {FXON, type >= 0 ? 1.f : 0.f}}); return r.run(4, [](double t, int) { return pluck(t - .2, 220, 3); }); };
      auto dry = base(-1, 0, 0, false), dryL = base(-1, 0, 0, true); const char* nm[] = {"Detune", "Echo", "Delay", "Flange", "Phase", "Mod", "Rotary", "Trem 1", "Trem 2", "Pitch", "Filter"};
      for (int i = 0; i < 11; i++) for (int live = 0; live < 2; live++) { auto o = base(i, 70, 80, live); auto& d = live ? dryL : dry; double e = 0; for (size_t k = 44100; k < o.size(); k++) e += std::pow(o[k] - d[k], 2); e = std::sqrt(e / (o.size() - 44100)); double g = db(rms(o, 44100, 1, 4) / rms(d, 44100, 1, 4)); std::printf("  %s  %-7s %-6s change %.0f dB, level %+.1f dB\n", e > .003 && g > -14 && g < 3 ? "ok  " : "FAIL", nm[i], live ? "live" : "frozen", db(e / rms(d, 44100, 1, 4)), g); bad += !(e > .003 && g > -14 && g < 3); }
      for (int live = 0; live < 2; live++) { auto o = base(PITCH, 100, 100, live); double f = peakHz(o, 44100, 425, 455, 1, 1); check(std::abs(cent(f, 440)) < (live ? 25 : 2), live ? "Pitch +12 live: %.1f cents" : "Pitch +12 frozen: %.2f cents", cent(f, 440)); } }
    }
    if (only < 0 || only == 5) {
    std::puts("-- Bend Off changes nothing");
    { auto play = [&](bool k) { Rig r; r.set({{LAYER, 50}}); if (k) r.set({{B_DRIFT, 80}, {B_STRETCH, 70}, {B_ROT, 90}, {B_STICK, 60}, {B_CRUSH, 80}, {B_BLEED, 100}, {B_READ, 2}}); return r.run(3, two); }; check(play(false) == play(true), "bit-identical"); }
    { Rig a, b(44100, 512); check(a.run(3, two) == b.run(3, two), "block size changes nothing"); }
    }
    if (only < 0 || only == 6) {
    std::puts("-- every program: safe, audible, quiet after");
    { Rig q; int n = q.e.numPrograms(); for (int i = 0; i < n; i++) { Rig r; r.program(i); auto in = [](double t, int) { double b = std::fmod(t, 1.); return .9f * pluck(b, 110 * std::pow(2, int(t) * .25), .5); }; Buf L, R, il; r.run(6, in, L, R); double pk = 0; for (float v : L) pk = std::max(pk, std::isfinite(v) ? double(std::abs(v)) : 99.); for (float v : R) pk = std::max(pk, std::isfinite(v) ? double(std::abs(v)) : 99.);
        Rig d; d.set({{FREEZE, 0}}); auto dr = d.run(6, in); double lv = db(rms(L, 44100, 1, 6) / rms(dr, 44100, 1, 6)); r.set({{FREEZE, 0}}); r.run(26, zero); auto tail = r.run(.5, zero); double tl = rms(tail, 44100, 0, .5);
        bool ok = pk < 1 && lv > -14 && lv < 3 && tl < 1e-4; bad += !ok; std::printf("  %s  %2d %-20s level %+5.1f dB  peak %.2f  tail %.0f dB\n", ok ? "ok  " : "FAIL", i, r.e.programName(i), lv, pk, db(tl)); } }
    }
    if (only < 0 || only == 7) {
    std::puts("-- fuzz and time");
    { std::mt19937 g(7); std::uniform_real_distribution<float> u(0, 1); double pk = 0; bool fin = true; for (double sr : {44100., 96000.}) for (int bl : {32, 77, 512}) { Rig r(sr, bl); for (int k = 0; k < 60; k++) { for (int j = 0; j < 6; j++) { int p = int(u(g) * COUNT) % COUNT; if (p != LEVEL) r.e.setNormalised(p, u(g)); } Buf L, R; float a = u(g) * 1.2f; r.run(.12, [&](double, int) { return (u(g) - .5f) * 2 * a; }, L, R); for (float v : L) { fin = fin && std::isfinite(v); pk = std::max(pk, double(std::abs(v))); } } } check(fin && pk < 4.1, "random knobs, loud noise: finite, peak %.2f", pk); }
    { Rig r(44100, 128); r.set({{LAYER, 100}, {DECAY, 100}, {GLISS, 60}, {TYPE, PITCH}, {RATE, 70}, {DEPTH, 50}, {CLOCK, 2}, {B_BEND, 1}, {B_DRIFT, 60}, {B_ROT, 20}}); std::mt19937 g(3); std::uniform_real_distribution<float> u(-.3f, .3f); r.run(3, [&](double, int) { return u(g); });
      mpc::ScopedDenormalsOff off; std::vector<double> ts; Buf a(128), b(128); auto t0 = std::chrono::steady_clock::now(); for (int k = 0; k < 344 * 8; k++) { for (int i = 0; i < 128; i++) { a[i] = u(g); b[i] = u(g); } float* io[2] = {a.data(), b.data()}; mpc::ProcessContext c; c.inputs = io; c.outputs = io; c.numInputs = c.numOutputs = 2; c.numFrames = 128; auto s = std::chrono::steady_clock::now(); r.e.process(c); ts.push_back(std::chrono::duration<double>(std::chrono::steady_clock::now() - s).count()); } (void)t0; double sum = 0; for (double t : ts) sum += t; std::sort(ts.begin(), ts.end());
      std::printf("        worst case (6 noise layers, gliding, Pitch, bends): %.1f %% of real time, 99th percentile block %.1f %%\n", 100 * sum / ts.size() / (128 / 44100.), 100 * ts[ts.size() * 99 / 100] / (128 / 44100.)); }
    { Rig r; auto f = [](double t, int) { return pluck(std::fmod(t, 1.), 220, .5); }; auto s = std::chrono::steady_clock::now(); for (double t = 0; t < 10; t += 1. / 44100) { volatile float v = f(t, 0) + f(t, 1); (void)v; } auto m = std::chrono::steady_clock::now(); r.run(10, f); auto e = std::chrono::steady_clock::now(); std::printf("        Init program: about %.2f %% of real time\n", 10 * std::chrono::duration<double>((e - m) - (m - s)).count()); }
    }
    std::printf("%s (%d)\n", bad ? "FAILED" : "ALL PASS", bad);
    return bad != 0;
}
