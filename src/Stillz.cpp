// Stillz: a freeze and synth pedal with eleven effects.
//
//   in --+--> Dry -------------------------------------------------------------+
//        |                                                                     +--> Level --> out
//        +--> freezer (Attack Decay Layer Gliss) --> low cut --> effect --> width --> Effect --+
//        '--> onset detector (Threshold) / footswitch / clock: says when to freeze
//
//   Live FX mode: in --> effect --> Effect, no freezing. Released (Freeze off): the dry signal passes at unity.
//   EXP moves RATE (or, once Exp Mode is Morph, all seven knobs towards their Toe values).
// SPDX-License-Identifier: MIT
#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "eg_freeze.h"
#include "eg_fx.h"
#include <initializer_list>
#include <utility>

using namespace eg;

class Stillz : public mpc::Plugin {
    Freezer ice;
    Fx fx;
    float sr = 44100;
    // detector
    float fast = 0, slow = 0;
    int sinceHit = 0, countdown = -1;
    bool armed = false, held = false, grabbed = false, fresh = true;
    double freeBeat = 0, lastCell = -1;
    // smoothed
    float gDry = 1, gWet = 0, gLevel = 1, gWidth = 1, hp[2] = {}, hpK = 0;

    static mpc::PluginInfo describe() {
        mpc::PluginInfo i;
        i.name = "Stillz"; i.vendor = "GreasyCratez"; i.uniqueId = MPC_FOURCC('S', 't', 'i', 'l');
        i.version = 1000; i.isInstrument = false; i.numInputs = i.numOutputs = 2; i.tailSamples = 44100 * 20;
        return i;
    }
    void program(const char* name, std::initializer_list<std::pair<int, float>> set) {
        std::vector<float> v;
        for (int i = 0; i < COUNT; i++) v.push_back(param(i).def);
        for (auto& s : set) v[size_t(s.first)] = s.second;
        addProgram(name, v);
    }
    void knob(const char* id, const char* name, int def) { addParam(mpc::intParam(id, name, 0, 100, def, "")); }

public:
    Stillz() : mpc::Plugin(describe()) {
        addParam(mpc::floatParam("level", "Level", -24, 12, 0, "", 1));
        knob("dry", "Dry", 66); knob("effect", "Effect", 39);
        knob("attack", "Attack", 10); knob("decay", "Decay", 80); knob("threshold", "Threshold", 65); knob("layer", "Layer", 0); knob("gliss", "Gliss", 0);
        knob("rate", "Rate", 45); knob("depth", "Depth", 50);
        addParam(mpc::choiceParam("type", "Type", {"Detune", "Echo", "Delay", "Flange", "Phase", "Mod", "Rotary", "Trem 1", "Trem 2", "Pitch", "Filter"}, 0));
        addParam(mpc::boolParam("fx_on", "FX On", true));
        addParam(mpc::choiceParam("mode", "Mode", {"Moment", "Sustain", "Auto", "Latch", "Live FX"}, AUTO));
        addParam(mpc::boolParam("freeze", "Freeze", true));
        addParam(mpc::boolParam("grab", "Grab", false));
        addParam(mpc::boolParam("lock", "Lock", false));
        addParam(mpc::choiceParam("clock", "Clock", {"Off", "1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bars"}, 0));
        addParam(mpc::logParam("low_cut", "Low Cut", 20, 1000, 20, "", 0));
        addParam(mpc::intParam("width", "Width", 0, 150, 100, ""));
        knob("exp", "Exp", 0);
        addParam(mpc::choiceParam("exp_mode", "Exp Mode", {"Effect", "Morph"}, 0));
        knob("toe_attack", "Toe Attack", 10); knob("toe_decay", "Toe Decay", 80); knob("toe_thresh", "Toe Thresh", 65); knob("toe_layer", "Toe Layer", 0);
        knob("toe_gliss", "Toe Gliss", 0); knob("toe_rate", "Toe Rate", 45); knob("toe_depth", "Toe Depth", 50);
        knob("b_drift", "Drift", 0); knob("b_stretch", "Stretch", 0); knob("b_rot", "Rot", 0); knob("b_stick", "Stick", 0); knob("b_crush", "Crush", 0); knob("b_bleed", "Bleed", 0);
        addParam(mpc::choiceParam("b_read", "Read", {"All", "Odd", "High"}, 0));
        addParam(mpc::boolParam("b_bend", "Bend", false));
        programs();
    }
    void programs();

    // ---- texts: the value a knob really has, in the unit of the effect it is on -----------------------------------
    bool formatValue(int i, float v, std::string& out) override {
        char b[32] = "";
        const float k = v * .01f;
        auto secs = [&](float s) { if (s < 1) std::snprintf(b, sizeof b, "%d ms", int(s * 1000 + .5f)); else std::snprintf(b, sizeof b, "%.1f s", double(s)); };
        auto hertz = [&](float h) { if (h < 10) std::snprintf(b, sizeof b, "%.2f Hz", double(h)); else if (h < 1000) std::snprintf(b, sizeof b, "%d Hz", int(h + .5f)); else std::snprintf(b, sizeof b, "%.1f kHz", double(h * .001f)); };
        auto pct = [&](float x) { std::snprintf(b, sizeof b, "%d %%", int(x * 100 + .5f)); };
        switch (i) {
        case LEVEL: std::snprintf(b, sizeof b, "%+.1f dB", double(std::abs(v) < .05f ? 0 : v)); if (b[1] == '0' && b[3] == '0') std::snprintf(b, sizeof b, "0.0 dB"); break;
        case DRY: case EFFECT:
            if (v < .5f) std::snprintf(b, sizeof b, "Off");
            else { float d = 20 * std::log10(gainOf(k)); std::snprintf(b, sizeof b, std::abs(d) < .05f ? "0.0 dB" : "%+.1f dB", double(d)); }
            break;
        case ATTACK: case T_ATTACK: secs(attackSec(k)); break;
        case DECAY: case T_DECAY: if (endless(k)) std::snprintf(b, sizeof b, "Endless"); else secs(decaySec(k)); break;
        case THRESH: case T_THRESH: std::snprintf(b, sizeof b, "%d dB", int(std::lround(threshDb(k)))); break;
        case GLISS: case T_GLISS: if (glissSec(k) <= 0) std::snprintf(b, sizeof b, "Off"); else secs(glissSec(k)); break;
        case LAYER: case T_LAYER: case EXP: case WIDTH: case B_DRIFT: case B_STRETCH: case B_ROT: case B_STICK: case B_CRUSH: case B_BLEED: pct(k); break;
        case LOWCUT: if (v < 20.5f) std::snprintf(b, sizeof b, "Off"); else hertz(v); break;
        case RATE: case T_RATE:
            switch (getInt(TYPE)) {
            case DETUNE: std::snprintf(b, sizeof b, "%d ct", int(cents(k) + .5f)); break;
            case ECHO: case DELAY: secs(echoSec(k)); break;
            case FLANGE: if (k <= .4f) std::snprintf(b, sizeof b, "Set %d", int(k * 250 + .5f)); else hertz(flangeHz(k)); break;
            case PHASE: hertz(expo(.05f, 8, k)); break;
            case MOD: hertz(expo(.1f, 10, k)); break;
            case ROTARY: hertz(rotorHz(k)); break;
            case TREM1: case TREM2: hertz(expo(.5f, 16, k)); break;
            case PITCH: std::snprintf(b, sizeof b, semis(k) ? "%+d st" : "Unison", semis(k)); break;
            default: hertz(filterHz(k));
            }
            break;
        case DEPTH: case T_DEPTH:
            if (getInt(TYPE) == MOD) {
                int d = int(std::lround((k - .5f) * 200));
                if (!d) std::snprintf(b, sizeof b, "Still"); else std::snprintf(b, sizeof b, "%s %d", d < 0 ? "Vib" : "Cho", std::abs(d));
            } else if (getInt(TYPE) == ROTARY) {
                int d = int(std::lround((k - .5f) * 200));
                if (!d) std::snprintf(b, sizeof b, "Even"); else std::snprintf(b, sizeof b, "%s %d", d < 0 ? "Bass" : "Horn", std::abs(d));
            } else pct(k);
            break;
        default: return false;
        }
        out = b;
        return true;
    }

    void prepare(double rate, int) override {
        sr = clampf(float(rate), 8000, 192000);
        ice.prepare(sr); fx.prepare(sr);
        reset();
    }
    void reset() override {
        ice.reset(); fx.reset();
        fast = slow = 0; sinceHit = 1 << 20; countdown = -1; armed = held = false; grabbed = getBool(GRAB); fresh = true;
        freeBeat = 0; lastCell = -1; hp[0] = hp[1] = 0;
    }

    void process(mpc::ProcessContext& ctx) override {
        const int mode = getInt(MODE), type = getInt(TYPE), clock = getInt(CLOCK);
        const bool pedal = getBool(FREEZE), lock = getBool(LOCK), fxOn = getBool(FXON), live = mode == LIVE, bend = getBool(B_BEND);
        // ---- the knobs, with EXP on top
        float kn[7];
        static const int heel[7] = {ATTACK, DECAY, THRESH, LAYER, GLISS, RATE, DEPTH};
        const float ex = get(EXP) * .01f;
        const bool morph = getInt(EXPMODE) == 1;
        for (int i = 0; i < 7; i++) { kn[i] = get(heel[i]) * .01f; if (morph) kn[i] += (get(T_ATTACK + i) * .01f - kn[i]) * ex; }
        float rate = kn[5];
        const float depth = kn[6];
        float whammy = 0;
        if (!morph) { if (type == PITCH) whammy = ex; else rate += (1 - rate) * ex; }
        const float ratio = std::exp2(semis(rate) / 12.f + whammy);
        fx.pitchRatio = ratio;

        FreezeCtl fc;
        fc.attack = attackSec(kn[0]); fc.endless = endless(kn[1]); fc.decay = decaySec(kn[1]);
        fc.layer = mode == MOMENT ? 0 : kn[3]; fc.gliss = glissSec(kn[4]);
        fc.fadeInAuto = mode == AUTO; fc.holding = pedal && !live;
        fc.release = mode == AUTO || mode == LATCH || live ? std::min(2.f, fc.decay) : fc.decay;   // bypass fades within 2 s
        if (type == PITCH && fxOn) { fc.pitch = ratio; fc.pitchMix = depth; }
        fc.bend.on = bend;
        fc.bend.drift = get(B_DRIFT) * .01f; fc.bend.stretch = get(B_STRETCH) * .01f; fc.bend.rot = get(B_ROT) * .01f; fc.bend.stick = get(B_STICK) * .01f; fc.bend.read = getInt(B_READ);
        ice.set(fc);

        // ---- footswitch and Grab
        const bool byHand = mode == MOMENT || mode == LATCH;
        if (pedal && !held && byHand) { if (fresh) armed = true; else { countdown = 0; } }
        if (!pedal || live) { armed = false; countdown = -1; }
        held = pedal;
        const bool g = getBool(GRAB);
        if (g != grabbed) { grabbed = g; if (pedal && !live) countdown = 0; }

        const float thr = std::pow(10.f, .05f * threshDb(byHand ? .75f : kn[2]));
        const float kUp = 1 - std::exp(-1 / (.0015f * sr)), kDn = 1 - std::exp(-1 / (.03f * sr)), kSlowUp = 1 - std::exp(-1 / (.05f * sr)), kSlowDn = 1 - std::exp(-1 / (.09f * sr));
        const int settle = int(.075f * sr), gap = int(.11f * sr);
        const float tDry = pedal ? gainOf(get(DRY) * .01f) : 1;
        const float tWet = live && !pedal ? 0 : gainOf(get(EFFECT) * .01f), tLevel = std::abs(get(LEVEL)) < .01f ? 1 : std::pow(10.f, .05f * get(LEVEL)), tWidth = get(WIDTH) * .01f;
        const float kG = 1 - std::exp(-1 / (.008f * sr));
        const float lc = get(LOWCUT); const bool cut = lc > 20.5f; hpK = 1 - std::exp(-6.2832f * lc / sr);
        const float crush = bend ? get(B_CRUSH) * .01f : 0, bleed = bend ? get(B_BLEED) * .009f : 0;
        const float steps = std::exp2(15 - 12.5f * crush);
        if (fresh) { gDry = tDry; gWet = tWet; gLevel = tLevel; gWidth = tWidth; }

        // ---- clock
        static const double beats[7] = {0, .25, .5, 1, 2, 4, 8};
        double beat = beats[clock], pos = 0, perSample = 0;
        if (clock) {
            const auto& t = ctx.transport;
            if (clock >= 5 && t.valid && t.timeSigDenominator > 0) beat = (clock == 5 ? 1 : 2) * t.timeSigNumerator * 4.0 / t.timeSigDenominator;
            perSample = (t.tempoValid && t.bpm > 1 ? t.bpm : 120) / 60 / sr;
            pos = t.playing && t.ppqValid ? t.ppqPos : freeBeat;
        }
        fresh = false;

        for (int i = 0; i < ctx.numFrames; i++) {
            float x[2] = {0, 0};
            for (int c = 0; c < 2; c++) {
                const int j = ctx.numInputs == 1 ? 0 : c;
                if (ctx.inputs && j < ctx.numInputs && ctx.inputs[j]) { float v = ctx.inputs[j][i]; x[c] = std::isfinite(v) ? clampf(v, -8, 8) : 0; }
            }
            // when to freeze
            const float a = std::max(std::abs(x[0]), std::abs(x[1]));
            fast += (a - fast) * (a > fast ? kUp : kDn);
            const bool hit = fast > thr && fast > 1.5f * slow && sinceHit > gap;
            slow += (fast - slow) * (fast > slow ? kSlowUp : kSlowDn);
            if (hit) sinceHit = 0; else if (sinceHit < 1 << 20) sinceHit++;
            const bool open = pedal && !live;
            if (hit && open) {
                if (armed) { armed = false; countdown = settle; }
                else if (!byHand && !clock && !lock) countdown = settle;
            }
            if (clock) {
                const double cell = std::floor(pos / beat + 1e-9);
                if (cell != lastCell) { if (lastCell >= 0 && open && !lock) countdown = 0; lastCell = cell; }
                pos += perSample;
            }
            if (countdown >= 0 && countdown-- == 0) ice.freeze();
            if (ice.waitForSound) { ice.waitForSound = false; if (byHand && open && !ice.sounding()) armed = true; }

            float w[2];
            ice.tickIn(x[0] + loop[0] * bleed, x[1] + loop[1] * bleed, w[0], w[1]);
            if (live) { w[0] += x[0]; w[1] += x[1]; }
            if (cut && !live) for (int c = 0; c < 2; c++) { hp[c] += (w[c] - hp[c]) * hpK; w[c] -= hp[c]; }
            fx.run(w[0], w[1], type, rate, depth, fxOn, live);
            if (crush > 0) for (float& v : w) v = std::floor(v * steps + .5f) / steps;
            gDry += (tDry - gDry) * kG; gWet += (tWet - gWet) * kG; gLevel += (tLevel - gLevel) * kG; gWidth += (tWidth - gWidth) * kG;
            if (std::abs(tDry - gDry) < 1e-5f) gDry = tDry;
            if (std::abs(tLevel - gLevel) < 1e-5f) gLevel = tLevel;
            const float m = .5f * (w[0] + w[1]), s = .5f * (w[0] - w[1]) * gWidth;
            w[0] = soft(m + s); w[1] = soft(m - s);
            loop[0] = w[0]; loop[1] = w[1];
            for (int c = 0; c < 2; c++) if (c < ctx.numOutputs && ctx.outputs && ctx.outputs[c]) {
                const float wet = w[c] * gWet, y = (x[c] * gDry + wet) * gLevel;
                ctx.outputs[c][i] = std::abs(wet) > 1e-7f || gDry != 1 ? ceiling(y) : y;
            }
        }
        if (clock) freeBeat = pos; else lastCell = -1;
    }
private:
    float loop[2] = {};
    static float soft(float x) { const float a = std::abs(x); return a < .7f ? x : std::copysign(.7f + .3f * (a - .7f) / std::sqrt(.09f + (a - .7f) * (a - .7f)), x); }
    static float ceiling(float x) { const float a = std::abs(x); return a < .9f ? x : std::copysign(.9f + .095f * (a - .9f) / std::sqrt(.009f + (a - .9f) * (a - .9f)), x); }
};

void Stillz::programs() {
    // Program 0 is the pedal as it should first be met: play, and every note leaves itself behind.
    program("Init", {});
    program("Every Note Stays", {{DRY, 58}, {EFFECT, 35}, {DECAY, 100}, {ATTACK, 20}, {RATE, 30}, {DEPTH, 60}});
    program("Glass Organ", {{DRY, 0}, {EFFECT, 50}, {ATTACK, 5}, {DECAY, 88}, {TYPE, ROTARY}, {RATE, 80}, {DEPTH, 55}});
    program("Chord Glide", {{DRY, 0}, {EFFECT, 42}, {DECAY, 100}, {GLISS, 62}, {TYPE, DELAY}, {RATE, 68}, {DEPTH, 40}});
    program("Bowed Air", {{DRY, 25}, {EFFECT, 50}, {ATTACK, 72}, {DECAY, 100}, {GLISS, 40}, {TYPE, MOD}, {RATE, 30}, {DEPTH, 78}});
    program("Layer Cake", {{DRY, 40}, {EFFECT, 40}, {ATTACK, 45}, {DECAY, 100}, {LAYER, 72}, {TYPE, DETUNE}, {RATE, 40}, {DEPTH, 70}});
    program("Hold The Chord", {{MODE, LATCH}, {DRY, 64}, {EFFECT, 34}, {ATTACK, 30}, {DECAY, 90}, {TYPE, PHASE}, {RATE, 25}, {DEPTH, 40}});
    program("Foot Down", {{MODE, MOMENT}, {DRY, 60}, {EFFECT, 27}, {ATTACK, 10}, {DECAY, 78}, {FXON, 0}});
    program("Piano Pedal", {{MODE, SUSTAIN}, {DRY, 58}, {EFFECT, 26}, {ATTACK, 15}, {DECAY, 75}, {LAYER, 50}, {FXON, 0}});
    program("Square Heart", {{DRY, 0}, {EFFECT, 52}, {DECAY, 100}, {TYPE, TREM2}, {RATE, 72}, {DEPTH, 100}});
    program("Slow Breath", {{DRY, 30}, {EFFECT, 55}, {ATTACK, 60}, {DECAY, 100}, {TYPE, TREM1}, {RATE, 12}, {DEPTH, 70}});
    program("Octave Below", {{DRY, 50}, {EFFECT, 50}, {ATTACK, 25}, {DECAY, 86}, {TYPE, PITCH}, {RATE, 0}, {DEPTH, 60}});
    program("Fifth Above", {{DRY, 45}, {EFFECT, 48}, {ATTACK, 35}, {DECAY, 92}, {TYPE, PITCH}, {RATE, 78}, {DEPTH, 45}});
    program("Closed Door", {{DRY, 36}, {EFFECT, 34}, {ATTACK, 20}, {DECAY, 100}, {TYPE, FILTER}, {RATE, 45}, {DEPTH, 45}});
    program("Jet Stream", {{DRY, 25}, {EFFECT, 36}, {ATTACK, 40}, {DECAY, 100}, {TYPE, FLANGE}, {RATE, 55}, {DEPTH, 70}});
    program("Pad From Drums", {{DRY, 55}, {EFFECT, 39}, {THRESH, 45}, {ATTACK, 50}, {DECAY, 90}, {LAYER, 40}, {LOWCUT, 140}, {TYPE, MOD}, {RATE, 35}, {DEPTH, 85}});
    program("Eighth Note Stills", {{DRY, 0}, {EFFECT, 64}, {CLOCK, 2}, {ATTACK, 0}, {DECAY, 60}, {FXON, 0}});
    program("New Chord Every Bar", {{MODE, LATCH}, {CLOCK, 5}, {DRY, 58}, {EFFECT, 45}, {ATTACK, 40}, {GLISS, 45}, {LOWCUT, 120}, {TYPE, PHASE}, {RATE, 20}, {DEPTH, 50}});
    program("Quarter Slides", {{DRY, 0}, {EFFECT, 62}, {CLOCK, 3}, {DECAY, 100}, {GLISS, 48}, {TYPE, ECHO}, {RATE, 68}, {DEPTH, 45}});
    program("Bass Shadow", {{DRY, 64}, {EFFECT, 38}, {ATTACK, 30}, {DECAY, 70}, {LOWCUT, 220}, {TYPE, PITCH}, {RATE, 100}, {DEPTH, 50}});
    program("Live Detune", {{MODE, LIVE}, {DRY, 0}, {EFFECT, 68}, {TYPE, DETUNE}, {RATE, 35}, {DEPTH, 70}});
    program("Live Rotary", {{MODE, LIVE}, {DRY, 0}, {EFFECT, 66}, {TYPE, ROTARY}, {RATE, 82}, {DEPTH, 55}});
    program("Live Whammy", {{MODE, LIVE}, {DRY, 0}, {EFFECT, 68}, {TYPE, PITCH}, {RATE, 50}, {DEPTH, 100}, {EXP, 0}});
    program("Exp Opens Up", {{DRY, 35}, {EFFECT, 34}, {DECAY, 100}, {EXPMODE, 1}, {TYPE, FILTER}, {RATE, 25}, {DEPTH, 30}, {T_ATTACK, 60}, {T_DECAY, 100}, {T_LAYER, 60}, {T_GLISS, 50}, {T_RATE, 85}, {T_DEPTH, 60}});
    program("Bent: Bell Tower", {{DRY, 20}, {EFFECT, 58}, {ATTACK, 0}, {DECAY, 86}, {FXON, 0}, {B_STRETCH, 70}, {B_READ, 1}, {B_BEND, 1}});
    program("Bent: Stuck Motor", {{DRY, 20}, {EFFECT, 55}, {DECAY, 92}, {TYPE, FILTER}, {RATE, 62}, {DEPTH, 40}, {B_STICK, 85}, {B_BEND, 1}});
    program("Bent: Moth Eaten", {{DRY, 20}, {EFFECT, 60}, {ATTACK, 30}, {DECAY, 100}, {TYPE, DELAY}, {RATE, 60}, {DEPTH, 50}, {B_ROT, 70}, {B_DRIFT, 45}, {B_CRUSH, 30}, {B_BEND, 1}});
    program("Bent: Eats Itself", {{DRY, 35}, {EFFECT, 43}, {ATTACK, 40}, {DECAY, 100}, {GLISS, 40}, {TYPE, PITCH}, {RATE, 78}, {DEPTH, 50}, {B_BLEED, 75}, {B_DRIFT, 25}, {B_BEND, 1}});
}
GC_PLUGIN_ENTRY(Stillz)
