#include "PluginEditor.h"
#include <cmath>
#include <cstring>

struct CtrlDef
{
    const char* id;
    const char* label;
    int section;          // 0-5 = effect section, -1 = always visible (global strip)
    juce::uint32 colour;
};

static const juce::uint32 kSectionColours[6] = { 0xffe040fb, 0xff00e5ff, 0xffff4fa0, 0xffc084fc, 0xffff8a3d, 0xff69f0ae };
static const char* kSectionNames[6] = { "STUTTER", "REVERSE", "GRANULAR", "PITCH", "DEGRADE", "MODULATE" };
static const char* kEnableIds[6]    = { "en_0", "en_1", "en_2", "en_3", "en_4", "en_5" };

static const CtrlDef kCtrl[] = {
    { "s_amt",  "AMOUNT",       0, kSectionColours[0] },
    { "s_rate", "RATE",         0, kSectionColours[0] },
    { "s_rep",  "REPEATS",      0, kSectionColours[0] },
    { "s_gate", "GATE",         0, kSectionColours[0] },

    { "r_amt",  "AMOUNT",       1, kSectionColours[1] },
    { "r_len",  "LENGTH (ms)",  1, kSectionColours[1] },
    { "r_mix",  "REVERSE MIX",  1, kSectionColours[1] },

    { "g_amt",  "AMOUNT",       2, kSectionColours[2] },
    { "g_size", "GRAIN (ms)",   2, kSectionColours[2] },
    { "g_dens", "DENSITY",      2, kSectionColours[2] },
    { "g_pitch","GRAIN PITCH",  2, kSectionColours[2] },
    { "g_rand", "RANDOMNESS",   2, kSectionColours[2] },
    { "g_pos",  "POSITION",     2, kSectionColours[2] },
    { "g_tex",  "TEXTURE",      2, kSectionColours[2] },

    { "p_amt",  "MIX",          3, kSectionColours[3] },
    { "p_semi", "SEMITONES",    3, kSectionColours[3] },
    { "p_fine", "CENTS",        3, kSectionColours[3] },
    { "p_rand", "RANDOMIZE",    3, kSectionColours[3] },
    { "p_move", "MOVEMENT",     3, kSectionColours[3] },

    { "d_amt",  "AMOUNT",       4, kSectionColours[4] },
    { "d_bits", "BIT DEPTH",    4, kSectionColours[4] },
    { "d_rate", "RATE REDUCE",  4, kSectionColours[4] },
    { "d_noise","NOISE",        4, kSectionColours[4] },
    { "d_lofi", "LO-FI",        4, kSectionColours[4] },
    { "d_dist", "DISTORTION",   4, kSectionColours[4] },

    { "m_amt",  "MIX",          5, kSectionColours[5] },
    { "m_trem", "TREMOLO",      5, kSectionColours[5] },
    { "m_chop", "CHOP",         5, kSectionColours[5] },
    { "m_pan",  "AUTO-PAN",     5, kSectionColours[5] },
    { "m_hz",   "LFO RATE",     5, kSectionColours[5] },
    { "m_shape","LFO SHAPE",    5, kSectionColours[5] },
    { "m_div",  "LFO DIVISION", 5, kSectionColours[5] },

    { "in_gain",  "INPUT",      -1, 0xffe1bee7 },
    { "out_gain", "OUTPUT",     -1, 0xffe1bee7 },
    { "mix",      "DRY/WET",    -1, 0xffe1bee7 },
    { "master",   "MASTER FX",  -1, 0xffe1bee7 }
};

static_assert (sizeof (kCtrl) / sizeof (kCtrl[0]) == 36, "control count must match kCtrlCount");

static float hash01 (juce::uint32 n)
{
    n = (n ^ 61u) ^ (n >> 16);
    n *= 9u;
    n ^= n >> 4;
    n *= 0x27d4eb2du;
    n ^= n >> 15;
    return (float) (n & 0xffffu) / 65535.0f;
}

GlitchEditor::GlitchEditor (GlitchProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    for (int i = 0; i < kCtrlCount; ++i)
    {
        const auto& d = kCtrl[i];
        auto& s = sliders[i];

        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 66, 18);
        s.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (d.colour));
        s.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        s.setTooltip (d.label);

        labels[i].setText (d.label, juce::dontSendNotification);
        labels[i].setJustificationType (juce::Justification::centred);
        labels[i].setColour (juce::Label::textColourId, juce::Colour (d.colour));
        labels[i].setFont (juce::FontOptions (11.0f));

        if (d.section < 0)
        {
            addAndMakeVisible (s);
            addAndMakeVisible (labels[i]);
        }
        else
        {
            addChildComponent (s);
            addChildComponent (labels[i]);
        }

        sliderAtt[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, d.id, s);
    }

    // choice parameters show their names on the knob instead of a number
    auto nameIt = [this] (const char* id, juce::StringArray names)
    {
        for (int i = 0; i < kCtrlCount; ++i)
            if (std::strcmp (kCtrl[i].id, id) == 0)
                sliders[i].textFromValueFunction = [names] (double v)
                {
                    const int k = juce::jlimit (0, names.size() - 1, (int) std::round (v));
                    return names[k];
                };
    };
    nameIt ("s_rate",  { "1/2", "1/4", "1/8", "1/16", "1/32" });
    nameIt ("m_shape", { "SINE", "SQUARE", "TRI", "SAW" });
    nameIt ("m_div",   { "1/1", "1/2", "1/4", "1/8", "1/16" });

    for (int k = 0; k < kSections; ++k)
    {
        sectionBtn[k].setButtonText (kSectionNames[k]);
        sectionBtn[k].setColour (juce::TextButton::buttonColourId, juce::Colour (0xff15151d));
        sectionBtn[k].setColour (juce::TextButton::textColourOffId, juce::Colour (kSectionColours[k]));
        sectionBtn[k].onClick = [this, k] { selectSection (k); };
        addAndMakeVisible (sectionBtn[k]);

        enableBtn[k].setButtonText ({});
        enableBtn[k].setColour (juce::ToggleButton::tickColourId, juce::Colour (kSectionColours[k]));
        addAndMakeVisible (enableBtn[k]);
        enableAtt[k] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
            proc.apvts, kEnableIds[k], enableBtn[k]);
    }

    syncBtn.setButtonText ("LFO SYNC");
    syncBtn.setColour (juce::ToggleButton::textColourId, juce::Colour (kSectionColours[5]));
    addChildComponent (syncBtn);
    syncAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "m_sync", syncBtn);

    bypassBtn.setButtonText ("BYPASS");
    freezeBtn.setButtonText ("FREEZE");
    addAndMakeVisible (bypassBtn);
    addAndMakeVisible (freezeBtn);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "bypass", bypassBtn);
    freezeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "freeze", freezeBtn);

    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.addItemList (GlitchProcessor::getPresetNames(), 1);
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id > 0)
        {
            proc.applyPreset (id - 1);
            presetBox.setSelectedId (0, juce::dontSendNotification);
        }
    };
    addAndMakeVisible (presetBox);

    routingBox.addItemList (proc.apvts.getParameter ("routing")->getAllValueStrings(), 1);
    routingAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "routing", routingBox);
    addAndMakeVisible (routingBox);

    randomBtn.setButtonText ("RANDOMIZE");
    randomBtn.onClick = [this] { proc.randomize ((juce::uint32) juce::Time::getMillisecondCounter()); };
    addAndMakeVisible (randomBtn);

    abA.setButtonText ("A");
    abB.setButtonText ("B");
    abA.onClick = [this] { switchAB (0); };
    abB.onClick = [this] { switchAB (1); };
    addAndMakeVisible (abA);
    addAndMakeVisible (abB);
    abState[0].reset (proc.apvts.copyState().createXml().release());

    for (auto* b : { &randomBtn, &abA, &abB })
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1c1230));

    setSize (1200, 580);
    selectSection (0);
    startTimerHz (30);
}

void GlitchEditor::timerCallback()
{
    ++frame;
    for (int k = 0; k < 6; ++k)
        act[k] += (proc.activity[(size_t) k].load() - act[k]) * 0.25f;
    levelSmooth += (proc.outLevel.load() - levelSmooth) * 0.3f;
    repaint();
}

void GlitchEditor::selectSection (int k)
{
    currentSection = k;

    for (int i = 0; i < kCtrlCount; ++i)
    {
        const bool show = kCtrl[i].section == k;
        sliders[i].setVisible (kCtrl[i].section < 0 || show);
        labels[i].setVisible (kCtrl[i].section < 0 || show);
    }
    syncBtn.setVisible (k == 5);

    for (int j = 0; j < kSections; ++j)
        sectionBtn[j].setColour (juce::TextButton::buttonColourId,
                                 j == k ? juce::Colour (0xff2a1a40) : juce::Colour (0xff15151d));

    resized();
    repaint();
}

void GlitchEditor::switchAB (int slot)
{
    if (slot == abSlot)
        return;

    abState[abSlot].reset (proc.apvts.copyState().createXml().release());
    abSlot = slot;

    if (abState[slot] != nullptr)
        proc.apvts.replaceState (juce::ValueTree::fromXml (*abState[slot]));
    else
        abState[slot].reset (proc.apvts.copyState().createXml().release());
}

void GlitchEditor::resized()
{
    presetBox.setBounds (180, 12, 200, 28);
    routingBox.setBounds (392, 12, 380, 28);
    randomBtn.setBounds (786, 12, 110, 28);
    abA.setBounds (904, 12, 40, 28);
    abB.setBounds (950, 12, 40, 28);
    freezeBtn.setBounds (1002, 12, 80, 28);
    bypassBtn.setBounds (1090, 12, 90, 28);

    leftPanel = { 12, 60, 190, 440 };
    for (int k = 0; k < kSections; ++k)
    {
        enableBtn[k].setBounds (14, 70 + k * 68, 36, 40);
        sectionBtn[k].setBounds (56, 70 + k * 68, 140, 40);
    }

    viz = { 214, 60, 580, 380 };

    // global strip under the visualizer
    globalPanel = { 214, 448, 580, 120 };
    int gi = 0;
    for (int i = 0; i < kCtrlCount; ++i)
    {
        if (kCtrl[i].section != -1)
            continue;
        auto cell = juce::Rectangle<int> (214 + gi * 145 + 2, 452, 141, 112);
        labels[i].setBounds (cell.removeFromTop (18));
        sliders[i].setBounds (cell);
        ++gi;
    }

    // right panel: the selected section's controls
    rightPanel = { 806, 60, 380, 508 };
    int idx = 0;
    for (int i = 0; i < kCtrlCount; ++i)
    {
        if (kCtrl[i].section != currentSection)
            continue;

        const int col = idx % 2, row = idx / 2;
        auto cell = juce::Rectangle<int> (812 + col * 186, 90 + row * 112, 184, 110);
        labels[i].setBounds (cell.removeFromTop (18));
        sliders[i].setBounds (cell);
        ++idx;
    }

    if (currentSection == 5)
        syncBtn.setBounds (812 + 1 * 186 + 40, 90 + 3 * 112 + 30, 100, 28);
}

// ======================= PAINT =======================

void GlitchEditor::paint (juce::Graphics& g)
{
    const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;

    g.fillAll (juce::Colour (0xff060608));

    // title
    g.setColour (juce::Colour (0xffff4fa0));
    g.setFont (juce::FontOptions (26.0f));
    g.drawText ("GLITCH", 14, 12, 150, 30, juce::Justification::centredLeft);

    // panels
    auto panel = [&g] (juce::Rectangle<int> r, juce::uint32 border)
    {
        g.setColour (juce::Colour (0xff101018));
        g.fillRoundedRectangle (r.toFloat(), 12.0f);
        g.setColour (juce::Colour (border));
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 12.0f, 1.2f);
    };
    panel (leftPanel, 0xff3a1a5a);
    panel (rightPanel, kSectionColours[currentSection]);
    panel (globalPanel, 0xff3a1a5a);

    // right panel heading
    g.setColour (juce::Colour (kSectionColours[currentSection]));
    g.setFont (juce::FontOptions (16.0f));
    g.drawText (juce::String (kSectionNames[currentSection]) + "  CONTROLS",
                rightPanel.getX() + 14, rightPanel.getY() + 8, rightPanel.getWidth() - 28, 24,
                juce::Justification::centredLeft);

    drawVisualizer (g, viz.toFloat(), (float) t);
}

void GlitchEditor::drawVisualizer (juce::Graphics& g, juce::Rectangle<float> area, float t)
{
    // background
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a0a26), area.getCentreX(), area.getCentreY(),
                                             juce::Colour (0xff050508), area.getX(), area.getY(), true));
    g.fillRoundedRectangle (area, 12.0f);

    // waveform: the recent peak history, drawn as mirrored bars
    const int writeIdx = proc.waveIndex.load();
    const float bw = area.getWidth() / (float) GlitchProcessor::kWaveSize;
    for (int i = 0; i < GlitchProcessor::kWaveSize; ++i)
    {
        const int idx = (writeIdx + 1 + i) % GlitchProcessor::kWaveSize;
        const float amp = juce::jlimit (0.0f, 1.0f, proc.waveform[(size_t) idx].load() * 1.6f) * area.getHeight() * 0.42f;
        const float x = area.getX() + (float) i * bw;
        const float glitch = (act[0] + act[4]) * 0.5f;
        const float jitter = glitch > 0.2f ? (hash01 ((juce::uint32) (i * 7 + frame / 2)) - 0.5f) * glitch * 10.0f : 0.0f;

        g.setColour (juce::Colour (0xffff4fa0).interpolatedWith (juce::Colour (0xffa64dff), (float) i / (float) GlitchProcessor::kWaveSize)
                         .withAlpha (0.25f + 0.5f * amp / (area.getHeight() * 0.42f + 0.001f)));
        g.fillRect (x + jitter, area.getCentreY() - amp, bw + 0.5f, amp * 2.0f);
    }

    // glitch slices across the waveform when stutter or degrade are active
    if (act[0] + act[4] > 0.15f)
    {
        for (int k = 0; k < 5; ++k)
        {
            const float sy = area.getY() + hash01 ((juce::uint32) (frame / 2 + k * 31)) * area.getHeight();
            const float off = (hash01 ((juce::uint32) (frame / 2 + k * 17)) - 0.5f) * 60.0f;
            g.setColour (juce::Colour (0xff00e5ff).withAlpha (0.25f * (act[0] + act[4])));
            g.fillRect (area.getX() + off, sy, area.getWidth(), 3.0f);
        }
    }

    // the mascot in the centre
    drawMascot (g, { area.getCentreX(), area.getCentreY() - 20.0f }, area.getHeight() / 340.0f, t);

    // active effect indicators along the bottom
    for (int k = 0; k < 6; ++k)
    {
        const juce::Rectangle<float> pill (area.getX() + 12.0f + (float) k * 95.0f, area.getBottom() - 34.0f, 88.0f, 22.0f);
        const float a = juce::jlimit (0.0f, 1.0f, act[k]);
        g.setColour (juce::Colour (kSectionColours[k]).withAlpha (0.12f + 0.8f * a));
        g.fillRoundedRectangle (pill, 8.0f);
        g.setColour (juce::Colours::white.withAlpha (0.4f + 0.6f * a));
        g.setFont (juce::FontOptions (10.0f));
        g.drawText (kSectionNames[k], pill.toNearestInt(), juce::Justification::centred);
    }

    // output level bar on the left edge
    const float lvl = juce::jlimit (0.0f, 1.0f, levelSmooth * 2.0f);
    g.setColour (juce::Colour (0xff1a1a24));
    g.fillRoundedRectangle (area.getX() + 6.0f, area.getY() + 20.0f, 6.0f, area.getHeight() - 70.0f, 3.0f);
    g.setColour (juce::Colour (0xff69f0ae));
    g.fillRoundedRectangle (area.getX() + 6.0f, area.getBottom() - 50.0f - (area.getHeight() - 70.0f) * lvl,
                            6.0f, (area.getHeight() - 70.0f) * lvl, 3.0f);

    g.setColour (juce::Colour (0xff3a1a5a));
    g.drawRoundedRectangle (area, 12.0f, 1.2f);
}

// ======================= MASCOT =======================

// GLITCH: a charcoal figure made of broken pixels. Each effect changes the figure:
//  stutter = head jitters and copies trail behind, reverse = a mirrored ghost,
//  granular = particles orbit, pitch = head bobs and sparkles, degrade = pixel tears,
//  modulation = body pulses with the chop, output level = mouth LEDs and core glow.
void GlitchEditor::drawMascot (juce::Graphics& g, juce::Point<float> c, float s, double t)
{
    const float tt = (float) t;
    const float lvl = juce::jlimit (0.0f, 1.0f, levelSmooth * 3.0f);

    const juce::Colour charcoal (0xff1d1d27), charcoalHi (0xff2c2c3a), edge (0xff7a2cc0);
    const juce::Colour magenta (0xffff4fa0), cyan (0xff00e5ff), purple (0xffa64dff);

    // stutter jitter: the whole figure shakes in short steps
    const float jitter = act[0] > 0.15f ? (hash01 ((juce::uint32) (std::floor (tt * 24.0f))) - 0.5f) * act[0] * 14.0f : 0.0f;

    // reverse ghost: a mirrored copy drifts behind when reverse is active
    if (act[1] > 0.05f)
    {
        g.setColour (cyan.withAlpha (0.18f * act[1]));
        g.fillEllipse (c.x - 46.0f * s - 30.0f * act[1], c.y - 130.0f * s, 92.0f * s, 96.0f * s);
    }

    // stutter repeats: copies to the left
    for (int k = 1; k <= 3; ++k)
    {
        if (act[0] < 0.1f)
            break;
        g.setColour (magenta.withAlpha (0.14f * act[0] / (float) k));
        g.fillRoundedRectangle (c.x - 60.0f * s * (float) k + jitter, c.y - 110.0f * s, 120.0f * s, 200.0f * s, 8.0f);
    }

    const float bob = act[3] * std::sin (tt * 3.0f) * 6.0f * s;
    const float headScale = 1.0f + 0.10f * act[3];

    // legs with cyan trim
    for (int side = -1; side <= 1; side += 2)
    {
        const float lx = c.x + (float) side * 26.0f * s + jitter;
        g.setColour (charcoal);
        g.fillRoundedRectangle (lx - 16.0f * s, c.y + 60.0f * s, 32.0f * s, 96.0f * s, 6.0f * s);
        g.setColour (cyan.withAlpha (0.7f));
        g.drawLine (lx - 16.0f * s, c.y + 72.0f * s, lx + 16.0f * s, c.y + 72.0f * s, 2.0f);
        g.setColour (edge);
        g.drawRoundedRectangle (lx - 16.0f * s, c.y + 60.0f * s, 32.0f * s, 96.0f * s, 6.0f * s, 1.5f);
    }

    // torso with circuit lines and a pulsing core
    const float pulse = 0.5f + 0.5f * std::sin (tt * 6.0f) * (0.4f + act[5]);
    juce::Path torso;
    torso.startNewSubPath (c.x - 52.0f * s + jitter, c.y - 36.0f * s);
    torso.lineTo (c.x + 52.0f * s + jitter, c.y - 36.0f * s);
    torso.lineTo (c.x + 40.0f * s + jitter, c.y + 66.0f * s);
    torso.lineTo (c.x - 40.0f * s + jitter, c.y + 66.0f * s);
    torso.closeSubPath();
    g.setGradientFill (juce::ColourGradient (charcoalHi, c.x, c.y - 36.0f * s, charcoal, c.x, c.y + 66.0f * s, false));
    g.fillPath (torso);
    g.setColour (edge);
    g.strokePath (torso, juce::PathStrokeType (2.0f));

    g.setColour (purple.withAlpha (0.5f));
    for (int k = 0; k < 4; ++k)
    {
        const float y = c.y - 20.0f * s + (float) k * 18.0f * s;
        g.drawLine (c.x - 36.0f * s, y, c.x - 14.0f * s, y, 1.5f);
        g.drawLine (c.x + 14.0f * s, y, c.x + 36.0f * s, y, 1.5f);
    }

    const float coreR = (10.0f + 6.0f * lvl) * s;
    g.setColour (magenta.withAlpha (0.25f + 0.5f * pulse));
    g.fillEllipse (c.x - coreR * 1.8f, c.y + 14.0f * s - coreR * 1.8f, coreR * 3.6f, coreR * 3.6f);
    g.setColour (magenta);
    g.fillEllipse (c.x - coreR, c.y + 14.0f * s - coreR, coreR * 2.0f, coreR * 2.0f);

    // arms: segmented, and they swing with granular and modulation activity
    for (int side = -1; side <= 1; side += 2)
    {
        const float sd = (float) side;
        const float swing = std::sin (tt * 2.5f + sd) * 0.15f + act[2] * 0.4f;
        const float ax = c.x + sd * 58.0f * s + jitter;
        const float ay = c.y - 26.0f * s;
        for (int seg = 0; seg < 3; ++seg)
        {
            const float len = 28.0f * s;
            const float x0 = ax + sd * (float) seg * len * std::cos (swing);
            const float y0 = ay + (float) seg * len * std::sin (swing) + (float) seg * len * 0.7f;
            g.setColour (seg % 2 ? charcoal : charcoalHi);
            g.fillRoundedRectangle (x0 - 8.0f * s, y0, 16.0f * s, len, 4.0f * s);
            g.setColour (edge.withAlpha (0.8f));
            g.drawRoundedRectangle (x0 - 8.0f * s, y0, 16.0f * s, len, 4.0f * s, 1.0f);
        }
    }

    // head: a visor on a cube-like shell, with split colours
    const float hx = c.x + jitter, hy = c.y - 96.0f * s + bob;
    const float hw = 92.0f * s * headScale, hh = 84.0f * s * headScale;

    g.setColour (magenta.withAlpha (0.35f * act[4]));
    g.fillRoundedRectangle (hx - hw / 2.0f - 4.0f, hy - hh / 2.0f + 3.0f, hw, hh, 16.0f * s);

    g.setGradientFill (juce::ColourGradient (charcoalHi, hx, hy - hh / 2.0f, charcoal, hx, hy + hh / 2.0f, false));
    g.fillRoundedRectangle (hx - hw / 2.0f, hy - hh / 2.0f, hw, hh, 16.0f * s);
    g.setColour (edge);
    g.drawRoundedRectangle (hx - hw / 2.0f, hy - hh / 2.0f, hw, hh, 16.0f * s, 2.0f);

    // visor with two eye slits; they blink every few seconds
    const float blink = std::fmod (tt, 3.3f) < 0.1f ? 0.15f : 1.0f;
    g.setColour (juce::Colour (0xff050508));
    g.fillRoundedRectangle (hx - hw * 0.40f, hy - hh * 0.12f, hw * 0.80f, hh * 0.28f, 6.0f * s);
    g.setColour (cyan);
    for (int side = -1; side <= 1; side += 2)
    {
        const float ex = hx + (float) side * hw * 0.20f;
        g.fillRect (ex - 8.0f * s, hy - 2.0f * s, 16.0f * s, 6.0f * s * blink);
    }

    // degrade: pixel tears across the head when degrade is active
    if (act[4] > 0.1f)
    {
        for (int k = 0; k < 4; ++k)
        {
            const float ty = hy - hh / 2.0f + hash01 ((juce::uint32) (frame / 2 + k * 13)) * hh;
            const float off = (hash01 ((juce::uint32) (frame / 2 + k * 29)) - 0.5f) * 30.0f * act[4];
            g.setColour ((k % 2 ? magenta : cyan).withAlpha (0.6f * act[4]));
            g.fillRect (hx - hw / 2.0f + off, ty, hw, 4.0f * s);
        }
    }

    // mouth: an LED equaliser that follows the output level
    for (int k = 0; k < 5; ++k)
    {
        const float bh = (4.0f + 14.0f * lvl * (0.4f + 0.6f * hash01 ((juce::uint32) (k * 3 + frame / 3)))) * s;
        g.setColour (k % 2 ? cyan : magenta);
        g.fillRect (hx - 22.0f * s + (float) k * 10.0f * s, hy + hh * 0.30f - bh / 2.0f, 6.0f * s, bh);
    }

    // antennae with pulsing tips
    for (int side = -1; side <= 1; side += 2)
    {
        const float ax = hx + (float) side * 26.0f * s;
        const float ay = hy - hh / 2.0f;
        g.setColour (edge);
        g.drawLine (ax, ay, ax + (float) side * 8.0f * s, ay - 24.0f * s, 2.0f);
        g.setColour (cyan.withAlpha (0.5f + 0.5f * std::sin (tt * 5.0f + (float) side)));
        g.fillEllipse (ax + (float) side * 8.0f * s - 4.0f * s, ay - 28.0f * s, 8.0f * s, 8.0f * s);
    }

    // granular: particles orbit the head
    if (act[2] > 0.05f)
    {
        for (int k = 0; k < 14; ++k)
        {
            const float a = tt * 1.4f + (float) k * 0.45f;
            const float rad = (80.0f + 30.0f * hash01 ((juce::uint32) k)) * s;
            g.setColour (magenta.withAlpha (0.7f * act[2]));
            g.fillRect (hx + std::cos (a) * rad, hy + std::sin (a) * rad * 0.6f, 4.0f * s, 4.0f * s);
        }
    }

    // pitch: sparkles at the head
    if (act[3] > 0.05f)
    {
        for (int k = 0; k < 8; ++k)
        {
            const float px = hx + (hash01 ((juce::uint32) (k * 5 + frame / 4)) - 0.5f) * 180.0f * s;
            const float py = hy + (hash01 ((juce::uint32) (k * 9 + frame / 4)) - 0.5f) * 160.0f * s;
            g.setColour (cyan.withAlpha (0.6f * act[3]));
            g.drawLine (px - 4.0f, py, px + 4.0f, py, 1.5f);
            g.drawLine (px, py - 4.0f, px, py + 4.0f, 1.5f);
        }
    }
}
