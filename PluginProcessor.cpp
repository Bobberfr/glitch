#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

static const char* kEnableIds[GlitchProcessor::kNumFx] = { "en_0", "en_1", "en_2", "en_3", "en_4", "en_5" };

static float lfoShape (float p, int shape)
{
    switch (shape)
    {
        case 0:  return std::sin (juce::MathConstants<float>::twoPi * p);
        case 1:  return p < 0.5f ? 1.0f : -1.0f;
        case 2:  return 1.0f - 4.0f * std::abs (p - 0.5f);
        default: return 2.0f * p - 1.0f;
    }
}

GlitchProcessor::GlitchProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (auto& w : waveform)  w.store (0.0f);
    for (auto& a : activity)  a.store (0.0f);
}

juce::AudioProcessorValueTreeState::ParameterLayout GlitchProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto F = [&layout] (const char* id, const char* name, float mn, float mx, float step, float def)
    {
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id, 1 }, name, NormalisableRange<float> (mn, mx, step), def));
    };
    auto B = [&layout] (const char* id, const char* name, bool def)
    {
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def));
    };
    auto C = [&layout] (const char* id, const char* name, StringArray items, int def)
    {
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def));
    };

    // stutter
    F ("s_amt",  "Stutter Amount", 0.0f, 100.0f, 1.0f, 0.0f);
    C ("s_rate", "Stutter Rate", StringArray { "1/2", "1/4", "1/8", "1/16", "1/32" }, 1);
    F ("s_rep",  "Repeats", 1.0f, 16.0f, 1.0f, 4.0f);
    F ("s_gate", "Gate", 0.0f, 100.0f, 1.0f, 70.0f);

    // reverse
    F ("r_amt", "Reverse Amount", 0.0f, 100.0f, 1.0f, 0.0f);
    F ("r_len", "Reverse Length", 50.0f, 500.0f, 1.0f, 200.0f);
    F ("r_mix", "Reverse Mix", 0.0f, 100.0f, 1.0f, 50.0f);

    // granular
    F ("g_amt",   "Granular Amount", 0.0f, 100.0f, 1.0f, 0.0f);
    F ("g_size",  "Grain Size", 5.0f, 500.0f, 1.0f, 80.0f);
    F ("g_dens",  "Grain Density", 1.0f, 100.0f, 1.0f, 20.0f);
    F ("g_pitch", "Grain Pitch", -24.0f, 24.0f, 1.0f, 0.0f);
    F ("g_rand",  "Grain Randomness", 0.0f, 100.0f, 1.0f, 0.0f);
    F ("g_pos",   "Grain Position", 0.0f, 100.0f, 1.0f, 30.0f);
    F ("g_tex",   "Grain Texture", 0.0f, 100.0f, 1.0f, 30.0f);

    // pitch
    F ("p_amt",  "Pitch Mix", 0.0f, 100.0f, 1.0f, 0.0f);
    F ("p_semi", "Pitch Shift", -24.0f, 24.0f, 1.0f, 0.0f);
    F ("p_fine", "Fine Pitch", -100.0f, 100.0f, 1.0f, 0.0f);
    F ("p_rand", "Pitch Randomization", 0.0f, 100.0f, 1.0f, 0.0f);
    F ("p_move", "Pitch Movement", 0.0f, 100.0f, 1.0f, 0.0f);

    // degradation
    F ("d_amt",   "Degrade Amount", 0.0f, 100.0f, 1.0f, 0.0f);
    F ("d_bits",  "Bit Depth", 1.0f, 24.0f, 1.0f, 24.0f);
    F ("d_rate",  "Sample Rate Reduction", 0.0f, 100.0f, 1.0f, 0.0f);
    F ("d_noise", "Digital Noise", 0.0f, 100.0f, 1.0f, 0.0f);
    F ("d_lofi",  "Lo-Fi", 0.0f, 100.0f, 1.0f, 0.0f);
    F ("d_dist",  "Distortion", 0.0f, 100.0f, 1.0f, 0.0f);

    // modulation
    F ("m_amt",   "Modulation Amount", 0.0f, 100.0f, 1.0f, 0.0f);
    F ("m_trem",  "Tremolo", 0.0f, 100.0f, 1.0f, 0.0f);
    F ("m_chop",  "Volume Chop", 0.0f, 100.0f, 1.0f, 0.0f);
    F ("m_pan",   "Auto-Pan", 0.0f, 100.0f, 1.0f, 0.0f);
    F ("m_hz",    "LFO Rate", 0.05f, 20.0f, 0.01f, 2.0f);
    C ("m_shape", "LFO Shape", StringArray { "Sine", "Square", "Triangle", "Saw" }, 0);
    B ("m_sync",  "LFO Sync", false);
    C ("m_div",   "LFO Division", StringArray { "1/1", "1/2", "1/4", "1/8", "1/16" }, 2);

    // global
    F ("in_gain",  "Input Gain", -24.0f, 24.0f, 0.1f, 0.0f);
    F ("out_gain", "Output Gain", -24.0f, 24.0f, 0.1f, 0.0f);
    F ("mix",      "Dry/Wet", 0.0f, 100.0f, 1.0f, 100.0f);
    F ("master",   "Master Effect Amount", 0.0f, 100.0f, 1.0f, 100.0f);

    C ("routing", "Routing", StringArray {
        "STUTTER > REVERSE > GRANULAR > PITCH > DEGRADE > MOD",
        "DEGRADE > PITCH > GRANULAR > STUTTER > REVERSE > MOD",
        "REVERSE > STUTTER > PITCH > GRANULAR > MOD > DEGRADE",
        "GRANULAR > PITCH > MOD > DEGRADE > STUTTER > REVERSE" }, 0);

    B ("bypass", "Bypass", false);
    B ("freeze", "Freeze", false);

    for (auto* id : kEnableIds)
        B (id, "Enable", true);

    return layout;
}

bool GlitchProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return out == layouts.getMainInputChannelSet();
}

// ======================= STAGES =======================

void GlitchProcessor::Stage::prepare (double sr)
{
    h[0].assign (kHist, 0.0f);
    h[1].assign (kHist, 0.0f);
    w = p = capStart = holdCount = 0;
    amt = 0.0f;
    gateG = 1.0f;
    spawnAcc = pmPhase = 0.0f;
    heldL = heldR = lpL = lpR = 0.0f;
    smoothK = 1.0f - std::exp (-1.0f / (0.01f * (float) sr));
    for (auto& g : grains)
        g = Grain {};
}

float GlitchProcessor::Stage::rand01()
{
    seed = seed * 1664525u + 1013904223u;
    return (float) (seed >> 8) / 16777216.0f;
}

// A small granular engine: overlapping Hann-like grains read from the recent past
void GlitchProcessor::Stage::grainEngine (float& gl, float& gr, const Cfg& c, float size, float density,
                                          float semis, float rnd, float pos, float tex)
{
    constexpr int mask = kHist - 1;

    const float interval = c.sr / juce::jmax (1.0f, density);
    spawnAcc += 1.0f;
    if (spawnAcc >= interval)
    {
        spawnAcc -= interval;
        for (auto& g : grains)
        {
            if (g.on)
                continue;

            const int len = juce::jlimit (64, kHist / 8, (int) size);
            const float rr = (rand01() * 2.0f - 1.0f) * rnd;
            const double rate = std::pow (2.0, (double) (semis + rr * 12.0f) / 12.0);
            int lag = (int) ((float) len * (float) juce::jmax (1.0, rate)) + (int) (pos * 1.5f * c.sr) + 8;
            lag = juce::jlimit (16, kHist / 2, lag);

            g.pos = (double) (((w - lag) % kHist + kHist) % kHist);
            g.rate = rate;
            g.age = 0;
            g.len = len;
            g.on = true;
            break;
        }
    }

    const float overlap = density * size / c.sr;
    const float norm = 1.0f / std::sqrt (juce::jmax (1.0f, overlap));

    for (auto& g : grains)
    {
        if (! g.on)
            continue;

        const int i0 = (int) g.pos;
        const float fr = (float) (g.pos - (double) i0);
        const int a = i0 & mask, b = (i0 + 1) & mask;

        const float v0 = h[0][(size_t) a] + fr * (h[0][(size_t) b] - h[0][(size_t) a]);
        const float v1 = h[1][(size_t) a] + fr * (h[1][(size_t) b] - h[1][(size_t) a]);

        const float x = (float) g.age / (float) g.len;
        const float hann = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * x);
        const float win = hann + (std::sqrt (hann) - hann) * tex;   // texture: softer to harder edges

        gl += v0 * win;
        gr += v1 * win;

        g.pos += g.rate;
        if (g.pos >= (double) kHist)
            g.pos -= (double) kHist;
        if (++g.age >= g.len)
            g.on = false;
    }

    gl *= norm;
    gr *= norm;
}

void GlitchProcessor::Stage::process (float& l, float& r, const Cfg& c, float target, int id)
{
    constexpr int mask = kHist - 1;

    amt += (target - amt) * smoothK;

    // record the input so the effects have something to play back (frozen = stop recording)
    if (! c.freeze)
    {
        h[0][(size_t) w] = l;
        h[1][(size_t) w] = r;
        w = (w + 1) & mask;
    }

    if (amt < 0.0005f)
        return;

    float wl = l, wr = r;

    switch (id)
    {
        case 0:   // STUTTER: repeat the most recent slice, gated
        {
            const int slice = c.stutterSlice;
            if (p >= slice)
                p = 0;
            if (p == 0)
                capStart = (w - slice) & mask;

            const int idx = (capStart + p) & mask;
            const float open = (float) p < c.stutterGate * (float) slice ? 1.0f : 0.0f;
            gateG += (open - gateG) * 0.05f;

            wl = h[0][(size_t) idx] * gateG;
            wr = h[1][(size_t) idx] * gateG;
            ++p;
            break;
        }

        case 1:   // REVERSE: play the last chunk backwards, mixed by Reverse Mix
        {
            const int L = c.revLen;
            if (p >= L)
                p = 0;
            if (p == 0)
                capStart = (w - L) & mask;

            const int fi = (capStart + p) & mask;
            const int ri = (capStart + (L - 1 - p)) & mask;
            const float mixR = c.revMix;
            const float env = juce::jmin (1.0f, juce::jmin ((float) p, (float) (L - p)) / 64.0f);

            wl = env * (h[0][(size_t) fi] * (1.0f - mixR) + h[0][(size_t) ri] * mixR);
            wr = env * (h[1][(size_t) fi] * (1.0f - mixR) + h[1][(size_t) ri] * mixR);
            ++p;
            break;
        }

        case 2:   // GRANULAR
        {
            float gl = 0.0f, gr = 0.0f;
            grainEngine (gl, gr, c, c.grainSize, c.grainDensity, c.grainSemis, c.grainRand, c.grainPos, c.grainTex);
            wl = gl;
            wr = gr;
            break;
        }

        case 3:   // PITCH: granular pitch shifting, with optional movement and randomness
        {
            pmPhase += juce::MathConstants<float>::twoPi * 0.3f / c.sr;
            if (pmPhase > juce::MathConstants<float>::twoPi)
                pmPhase -= juce::MathConstants<float>::twoPi;

            const float semis = c.pitchSemis + c.pitchMove * std::sin (pmPhase);
            if (std::abs (semis) < 0.001f && c.pitchRand < 0.001f)
                break;

            float gl = 0.0f, gr = 0.0f;
            grainEngine (gl, gr, c, c.pitchSize, c.pitchDensity, semis, c.pitchRand, 0.0f, 0.0f);
            wl = gl;
            wr = gr;
            break;
        }

        case 4:   // DEGRADE: bit depth, sample-rate reduction, noise, lo-fi, distortion
        {
            if (c.bits < 23.5f)
            {
                const float q = std::pow (2.0f, juce::jmax (1.0f, c.bits) - 1.0f);
                wl = std::round (wl * q) / q;
                wr = std::round (wr * q) / q;
            }

            const int hold = 1 + (int) (c.rateRed * c.rateRed * 48.0f);
            if (holdCount == 0)
            {
                heldL = wl;
                heldR = wr;
            }
            holdCount = (holdCount + 1) % hold;
            wl = heldL;
            wr = heldR;

            if (c.noise > 0.001f)
            {
                wl += c.noise * 0.05f * (rand01() * 2.0f - 1.0f);
                wr += c.noise * 0.05f * (rand01() * 2.0f - 1.0f);
            }

            if (c.lofi > 0.001f)
            {
                const float fc = 9000.0f - 8000.0f * c.lofi;
                const float a = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * fc / c.sr);
                lpL += a * (wl - lpL);
                lpR += a * (wr - lpR);
                wl = wl * (1.0f - c.lofi) + lpL * c.lofi;
                wr = wr * (1.0f - c.lofi) + lpR * c.lofi;
            }

            if (c.dist > 0.001f)
            {
                const float drive = 1.0f + 9.0f * c.dist;
                const float norm = std::tanh (drive);
                wl = std::tanh (wl * drive) / norm;
                wr = std::tanh (wr * drive) / norm;
            }
            break;
        }

        case 5:   // MODULATION: tremolo, volume chop, auto-pan driven by the LFO
        {
            float g = 1.0f - c.trem * (0.5f + 0.5f * c.lfo);
            g *= 1.0f - c.chop * (0.5f - 0.5f * c.sq);

            const float ang = (c.lfoPan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            const float gL = 1.0f + c.pan * (std::cos (ang) * 1.41421356f - 1.0f);
            const float gR = 1.0f + c.pan * (std::sin (ang) * 1.41421356f - 1.0f);

            wl = l * g * gL;
            wr = r * g * gR;
            break;
        }

        default:
            break;
    }

    l = l * (1.0f - amt) + wl * amt;
    r = r * (1.0f - amt) + wr * amt;
}

// ======================= PROCESSING =======================

void GlitchProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    cfg.sr = (float) sr;
    lfoPhase = 0.0;
    peakAcc = 0.0f;
    peakCount = 0;
    for (auto& s : stages)
        s.prepare (sr);
}

void GlitchProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int n = buffer.getNumSamples();
    const int chs = juce::jmin (buffer.getNumChannels(), 2);
    if (chs == 0 || n == 0)
        return;

    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    auto on  = [&get] (const char* id) { return get (id) > 0.5f; };

    // tempo from the host
    double bpm = 120.0;
    bool hasTempo = false;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm())
            {
                if (*b > 20.0)
                {
                    bpm = *b;
                    hasTempo = true;
                }
            }
            if (auto ppq = pos->getPpqPosition())
                beatPos.store ((float) (*ppq - std::floor (*ppq)));
        }
    }
    bpmNow.store (hasTempo ? (float) bpm : 0.0f);

    const float sr = (float) sampleRate;
    const float master = get ("master") / 100.0f;

    static const float kDivQ[5]   = { 2.0f, 1.0f, 0.5f, 0.25f, 0.125f };
    static const float kLfoDiv[5] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };
    static const int kOrder[4][kNumFx] = {
        { 0, 1, 2, 3, 4, 5 },
        { 4, 3, 2, 0, 1, 5 },
        { 1, 0, 3, 2, 5, 4 },
        { 2, 3, 5, 4, 0, 1 } };

    Cfg& c = cfg;
    c.sr = sr;
    c.freeze = on ("freeze");

    // stutter: slice length = division / repeats, kept short enough to stay responsive
    const int rep = juce::jmax (1, (int) get ("s_rep"));
    const float divLen = kDivQ[juce::jlimit (0, 4, (int) get ("s_rate"))] * (float) (60.0 / bpm) * sr;
    c.stutterSlice = juce::jlimit (64, (int) (0.25f * sr), (int) (divLen / (float) rep));
    c.stutterGate = get ("s_gate") / 100.0f;

    c.revLen = juce::jlimit (64, (int) (0.5f * sr), (int) (get ("r_len") * 0.001f * sr));
    c.revMix = get ("r_mix") / 100.0f;

    c.grainSize = get ("g_size") * 0.001f * sr;
    c.grainDensity = get ("g_dens");
    c.grainSemis = get ("g_pitch");
    c.grainRand = get ("g_rand") / 100.0f;
    c.grainPos = get ("g_pos") / 100.0f;
    c.grainTex = get ("g_tex") / 100.0f;

    c.pitchSize = 0.06f * sr;
    c.pitchDensity = 40.0f;
    c.pitchSemis = get ("p_semi") + get ("p_fine") / 100.0f;
    c.pitchRand = get ("p_rand") / 100.0f;
    c.pitchMove = get ("p_move") / 100.0f;

    c.bits = get ("d_bits");
    c.rateRed = get ("d_rate") / 100.0f;
    c.noise = get ("d_noise") / 100.0f;
    c.lofi = get ("d_lofi") / 100.0f;
    c.dist = get ("d_dist") / 100.0f;

    c.trem = get ("m_trem") / 100.0f;
    c.chop = get ("m_chop") / 100.0f;
    c.pan = get ("m_pan") / 100.0f;

    const float lfoHz = on ("m_sync")
        ? (float) (bpm / 60.0) * kLfoDiv[juce::jlimit (0, 4, (int) get ("m_div"))]
        : get ("m_hz");
    const int shape = juce::jlimit (0, 3, (int) get ("m_shape"));

    float target[kNumFx];
    target[0] = get ("s_amt") / 100.0f * master;
    target[1] = get ("r_amt") / 100.0f * master;
    target[2] = get ("g_amt") / 100.0f * master;
    target[3] = get ("p_amt") / 100.0f * master;
    target[4] = get ("d_amt") / 100.0f * master;
    target[5] = get ("m_amt") / 100.0f * master;

    bool enabled[kNumFx];
    for (int k = 0; k < kNumFx; ++k)
        enabled[k] = on (kEnableIds[k]);

    const int routing = juce::jlimit (0, 3, (int) get ("routing"));
    const float inG = juce::Decibels::decibelsToGain (get ("in_gain"));
    const float outG = juce::Decibels::decibelsToGain (get ("out_gain"));
    const float mixV = get ("mix") / 100.0f;
    const bool bypassed = on ("bypass");

    float blockPeak = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        lfoPhase += (double) lfoHz / sampleRate;
        if (lfoPhase >= 1.0)
            lfoPhase -= 1.0;

        const float lfo = lfoShape ((float) lfoPhase, shape);
        c.lfo = lfo;
        c.sq = lfoPhase < 0.5 ? 1.0f : -1.0f;
        c.lfoPan = lfo;

        const float x0 = buffer.getSample (0, i);
        const float x1 = chs > 1 ? buffer.getSample (1, i) : x0;

        float l = x0 * inG;
        float r = x1 * inG;
        const float dl = l, dr = r;

        // the chain: each enabled effect feeds the next, in the chosen order
        for (int k = 0; k < kNumFx; ++k)
        {
            const int id = kOrder[routing][k];
            if (enabled[id])
                stages[id].process (l, r, c, target[id], id);
        }

        float outL = (dl * (1.0f - mixV) + l * mixV) * outG;
        float outR = (dr * (1.0f - mixV) + r * mixV) * outG;

        if (bypassed)
        {
            outL = x0;
            outR = x1;
        }

        buffer.setSample (0, i, outL);
        if (chs > 1)
            buffer.setSample (1, i, outR);

        blockPeak = juce::jmax (blockPeak, std::abs (outL), std::abs (outR));

        // waveform display: one peak value every 1024 samples
        peakAcc = juce::jmax (peakAcc, std::abs (outL));
        if (++peakCount >= 1024)
        {
            const int next = (waveIndex.load() + 1) % kWaveSize;
            waveform[(size_t) next].store (peakAcc);
            waveIndex.store (next);
            peakAcc = 0.0f;
            peakCount = 0;
        }
    }

    outLevel.store (blockPeak);
    for (int k = 0; k < kNumFx; ++k)
        activity[(size_t) k].store (enabled[k] ? stages[k].amt : 0.0f);
}

// ======================= PRESETS + RANDOMIZE =======================

void GlitchProcessor::setParam (const char* id, float value)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

juce::StringArray GlitchProcessor::getPresetNames()
{
    return { "Vocal Chaos", "Digital Tears", "Broken Radio", "Time Freeze",
             "Glitched Memories", "Stutter Dreams", "Digital Angel", "Reverse World" };
}

void GlitchProcessor::applyPreset (int index)
{
    // start every control from its default so presets never inherit leftovers
    for (auto* p : getParameters())
        p->setValueNotifyingHost (p->getDefaultValue());

    switch (index)
    {
        case 0:   // Vocal Chaos
            setParam ("s_amt", 45); setParam ("s_rate", 2); setParam ("s_rep", 8); setParam ("s_gate", 60);
            setParam ("r_amt", 25); setParam ("r_len", 200); setParam ("r_mix", 50);
            setParam ("g_amt", 30); setParam ("g_size", 60); setParam ("g_dens", 35);
            setParam ("g_rand", 40); setParam ("g_pos", 40);
            setParam ("p_amt", 40); setParam ("p_semi", 5); setParam ("p_move", 35);
            setParam ("d_amt", 30); setParam ("d_bits", 10); setParam ("d_noise", 10);
            setParam ("routing", 0);
            break;

        case 1:   // Digital Tears
            setParam ("g_amt", 60); setParam ("g_size", 300); setParam ("g_dens", 12);
            setParam ("g_pitch", -7); setParam ("g_tex", 80);
            setParam ("d_amt", 60); setParam ("d_bits", 8); setParam ("d_rate", 40); setParam ("d_lofi", 60);
            setParam ("r_amt", 30);
            setParam ("routing", 2); setParam ("mix", 80);
            break;

        case 2:   // Broken Radio
            setParam ("d_amt", 90); setParam ("d_bits", 6); setParam ("d_rate", 70);
            setParam ("d_noise", 40); setParam ("d_lofi", 80); setParam ("d_dist", 50);
            setParam ("s_amt", 25); setParam ("s_rate", 3);
            setParam ("routing", 1);
            break;

        case 3:   // Time Freeze
            setParam ("g_amt", 80); setParam ("g_size", 400); setParam ("g_dens", 60);
            setParam ("g_pos", 70); setParam ("g_tex", 20);
            setParam ("r_amt", 40); setParam ("r_len", 500); setParam ("r_mix", 70);
            setParam ("routing", 3);
            setParam ("freeze", 1);
            break;

        case 4:   // Glitched Memories
            setParam ("r_amt", 50); setParam ("r_len", 350); setParam ("r_mix", 60);
            setParam ("s_amt", 40); setParam ("s_rate", 1); setParam ("s_rep", 4);
            setParam ("g_amt", 35); setParam ("g_size", 120); setParam ("g_dens", 25);
            setParam ("d_amt", 35); setParam ("d_bits", 12); setParam ("d_noise", 15);
            setParam ("m_amt", 30); setParam ("m_trem", 60);
            setParam ("routing", 0);
            break;

        case 5:   // Stutter Dreams
            setParam ("s_amt", 90); setParam ("s_rate", 3); setParam ("s_rep", 16); setParam ("s_gate", 45);
            setParam ("m_amt", 30); setParam ("m_chop", 40); setParam ("m_hz", 4);
            setParam ("m_sync", 1); setParam ("m_div", 2);
            setParam ("routing", 0);
            break;

        case 6:   // Digital Angel
            setParam ("p_amt", 70); setParam ("p_semi", 12); setParam ("p_move", 20);
            setParam ("g_amt", 30); setParam ("g_size", 90); setParam ("g_dens", 30); setParam ("g_tex", 40);
            setParam ("m_amt", 25); setParam ("m_pan", 60); setParam ("m_hz", 0.3f);
            setParam ("d_amt", 20); setParam ("d_bits", 14);
            setParam ("routing", 2);
            break;

        case 7:   // Reverse World
            setParam ("r_amt", 100); setParam ("r_len", 450); setParam ("r_mix", 100);
            setParam ("s_amt", 20);
            setParam ("d_amt", 10); setParam ("d_lofi", 20);
            setParam ("routing", 1);
            break;

        default:
            break;
    }
}

void GlitchProcessor::randomize (juce::uint32 seed)
{
    juce::Random r ((int) (seed & 0x7fffffff));
    auto f = [&r] (float lo, float hi) { return lo + r.nextFloat() * (hi - lo); };
    auto chance = [&r] (float p) { return r.nextFloat() < p; };

    for (auto* p : getParameters())
        p->setValueNotifyingHost (p->getDefaultValue());

    // every value is kept inside a range that stays musical
    setParam ("s_amt", chance (0.5f) ? 0.0f : f (20.0f, 80.0f));
    setParam ("s_rate", (float) r.nextInt (5));
    setParam ("s_rep", (float) (1 + r.nextInt (16)));
    setParam ("s_gate", f (40.0f, 90.0f));

    setParam ("r_amt", chance (0.4f) ? 0.0f : f (10.0f, 70.0f));
    setParam ("r_len", f (80.0f, 400.0f));
    setParam ("r_mix", f (20.0f, 80.0f));

    setParam ("g_amt", chance (0.4f) ? 0.0f : f (10.0f, 60.0f));
    setParam ("g_size", f (20.0f, 300.0f));
    setParam ("g_dens", f (5.0f, 60.0f));
    setParam ("g_pitch", (float) (r.nextInt (25) - 12));
    setParam ("g_rand", f (0.0f, 40.0f));
    setParam ("g_pos", f (0.0f, 100.0f));
    setParam ("g_tex", f (0.0f, 100.0f));

    setParam ("p_amt", chance (0.5f) ? 0.0f : f (10.0f, 50.0f));
    setParam ("p_semi", (float) (r.nextInt (17) - 8));
    setParam ("p_rand", f (0.0f, 30.0f));
    setParam ("p_move", f (0.0f, 40.0f));

    setParam ("d_amt", chance (0.4f) ? 0.0f : f (10.0f, 60.0f));
    setParam ("d_bits", (float) (4 + r.nextInt (13)));
    setParam ("d_rate", f (0.0f, 60.0f));
    setParam ("d_noise", f (0.0f, 20.0f));
    setParam ("d_lofi", f (0.0f, 60.0f));
    setParam ("d_dist", f (0.0f, 40.0f));

    setParam ("m_amt", chance (0.4f) ? 0.0f : f (10.0f, 60.0f));
    setParam ("m_trem", f (0.0f, 80.0f));
    setParam ("m_chop", f (0.0f, 50.0f));
    setParam ("m_pan", f (0.0f, 60.0f));
    setParam ("m_hz", f (0.1f, 8.0f));
    setParam ("m_shape", (float) r.nextInt (4));
    setParam ("m_sync", chance (0.5f) ? 1.0f : 0.0f);
    setParam ("m_div", (float) r.nextInt (5));

    setParam ("routing", (float) r.nextInt (4));
}

// ======================= EDITOR + STATE =======================

juce::AudioProcessorEditor* GlitchProcessor::createEditor()
{
    return new GlitchEditor (*this);
}

void GlitchProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void GlitchProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GlitchProcessor();
}
