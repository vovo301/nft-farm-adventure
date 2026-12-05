#include "PluginEditor.h"

namespace colours = xui::colours;

//==============================================================================
CurveView::CurveView (DriveXpertAudioProcessor& p, int b) : processor (p), band (b)
{
    setOpaque (true);
    setInterceptsMouseClicks (false, false);
}

void CurveView::refresh()
{
    auto& vts = processor.getValueTreeState();
    const int t = (int) vts.getRawParameterValue (xpert::bandId (dx::id::type, band))->load();
    const float d = vts.getRawParameterValue (xpert::bandId (dx::id::drive, band))->load();
    const bool by = vts.getRawParameterValue (xpert::bandId ("bypass", band))->load() > 0.5f;
    std::array<float, 3> f { vts.getRawParameterValue ("xover1")->load(), vts.getRawParameterValue ("xover2")->load(), vts.getRawParameterValue ("xover3")->load() };
    xpert::Crossover4::constrain (f, juce::jmax (44100.0, processor.getCurrentSampleRate()));
    if (t != type || d != drive || by != bypassed || f != freqs)
    {
        type = t; drive = d; bypassed = by; freqs = f;
        repaint();
    }
}

void CurveView::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.fillAll (colours::panel);
    g.setColour (colours::screen);
    g.fillRoundedRectangle (b.reduced (0.5f), 7.0f);
    g.setColour (colours::stroke);
    g.drawRoundedRectangle (b.reduced (0.5f), 7.0f, 1.0f);

    const auto c = b.getCentre();
    const float sx = (b.getWidth() - 16.0f) * 0.5f, sy = (b.getHeight() - 14.0f) * 0.5f;
    g.setColour (colours::stroke);
    g.drawVerticalLine (juce::roundToInt (c.x), b.getY() + 4.0f, b.getBottom() - 4.0f);
    g.drawHorizontalLine (juce::roundToInt (c.y), b.getX() + 4.0f, b.getRight() - 4.0f);
    const float dashes[] { 3.0f, 3.0f };
    g.setColour (colours::muted.withAlpha (0.5f));
    g.drawDashedLine ({ c.x - sx, c.y + sy, c.x + sx, c.y - sy }, dashes, 2, 1.0f);

    const float dn = drive / dx::maxDriveDb, gain = juce::Decibels::decibelsToGain (drive);
    juce::Path curve;
    for (int k = 0; k <= 160; ++k)
    {
        const float x = -1.0f + 2.0f * (float) k / 160.0f;
        float y = type == dx::dec ? dx::quantise (x, juce::jmax (2.0f, dx::decBits (dn) - 8.0f))   // coarser steps so they are visible
                                  : dx::shape (type, x * gain);
        y = juce::jlimit (-1.25f, 1.25f, y);
        const juce::Point<float> pt (c.x + x * sx, c.y - y * sy / 1.1f);
        if (k == 0) curve.startNewSubPath (pt); else curve.lineTo (pt);
    }
    const auto col = bypassed ? colours::muted : colours::band (band);
    g.setColour (col.withAlpha (0.18f));
    g.strokePath (curve, juce::PathStrokeType (6.0f));
    g.setColour (col);
    g.strokePath (curve, juce::PathStrokeType (2.0f));

    const float lo = band == 0 ? 20.0f : freqs[(size_t) band - 1], hi = band == 3 ? 20000.0f : freqs[(size_t) band];
    g.setFont (xui::monoFont (10.0f));
    g.setColour (colours::text);
    g.drawText (xpert::hzText (lo, 0) + " - " + xpert::hzText (hi, 0), b.reduced (8.0f, 4.0f).removeFromTop (13.0f), juce::Justification::centredLeft, false);
    g.setFont (xui::monoFont (9.5f));
    g.setColour (colours::muted);
    g.drawText (bypassed ? juce::String ("BYPASS") : dx::typeNames()[type] + "  " + xpert::dbText (drive, 0),
                b.reduced (8.0f, 4.0f).removeFromBottom (13.0f), juce::Justification::centredRight, false);
}

//==============================================================================
BandStrip::BandStrip (DriveXpertAudioProcessor& p, int b)
    : processor (p), band (b), keys (p.getValueTreeState(), b),
      types (p.getValueTreeState(), xpert::bandId (dx::id::type, b)), curve (p, b)
{
    auto& vts = processor.getValueTreeState();
    types.setButtonTooltip (0, "Tape: soft, round saturation with a gentle top-end roll-off");
    types.setButtonTooltip (1, "Tube: warm, asymmetric (even harmonics)");
    types.setButtonTooltip (2, "Distortion: hard knee, aggressive");
    types.setButtonTooltip (3, "Amp: two gain stages, crunchy");
    types.setButtonTooltip (4, "Decimator: bit and sample-rate reduction (Drive sets the amount)");
    drive.attach (*this, vts, xpert::bandId (dx::id::drive, b), "Drive", "Saturation amount.", false);
    gate.attach (*this, vts, xpert::bandId (dx::id::gate, b), "Gate", "Mutes the band below this level before saturating (OFF at minimum).", true);
    width.attach (*this, vts, xpert::bandId (dx::id::width, b), "Width", "Stereo width: 0 % = mono, 200 % = extra wide.", true);
    pan.attach (*this, vts, xpert::bandId (dx::id::pan, b), "Pan", "Balance of the band.", true, true);
    mix.attach (*this, vts, xpert::bandId (dx::id::bmix, b), "Mix", "Dry / saturated balance of this band.", true);
    out.attach (*this, vts, xpert::bandId (dx::id::gain, b), "Out", "Band level.", true, true);
    for (auto* c : std::initializer_list<juce::Component*> { &keys, &types, &curve, &inMeter, &outMeter })
        addAndMakeVisible (c);
}

void BandStrip::refresh()
{
    inMeter.pushPeak (processor.takeBandInPeak (band));
    outMeter.pushPeak (processor.takeBandOutPeak (band));
    curve.refresh();
}

void BandStrip::paint (juce::Graphics& g)
{
    xui::panelBox (g, getLocalBounds().toFloat(), {});
    g.setColour (colours::band (band));
    g.fillEllipse (18.0f, 16.0f, 8.0f, 8.0f);
    g.setColour (colours::muted);
    g.setFont (xui::uiFont (11.5f));
    g.drawText ("BAND " + juce::String (band + 1), 32, 12, 100, 16, juce::Justification::centredLeft, false);
    g.setFont (xui::uiFont (9.0f));
    g.drawText ("IN", 8, 284, 22, 12, juce::Justification::centred, false);
    g.drawText ("OUT", getWidth() - 32, 284, 26, 12, juce::Justification::centred, false);
}

void BandStrip::resized()
{
    const int w = getWidth();
    keys.setBounds (w - 94, 8, 84, 26);
    types.setBounds (12, 40, w - 24, 28);
    curve.setBounds (12, 74, w - 24, 78);
    inMeter.setBounds (14, 164, 10, 118);
    outMeter.setBounds (w - 24, 164, 10, 118);
    drive.slider.setBounds (30, 158, 140, 132);
    gate.slider.setBounds (168, 176, 80, 104);
    const int kw = (w - 12) / 4;
    int x = 6;
    for (auto* k : { &width, &pan, &mix, &out }) { k->slider.setBounds (x, 302, kw, 92); x += kw; }
}

//==============================================================================
DriveXpertPanel::DriveXpertPanel (DriveXpertAudioProcessor& p)
    : processor (p), presetBar (p.getPresetManager()), crossover (p),
      oversampling (p.getValueTreeState(), dx::id::oversampling)
{
    setOpaque (true);
    auto& vts = processor.getValueTreeState();
    for (auto* c : std::initializer_list<juce::Component*> { &presetBar, &inMeter, &outMeter, &crossover, &oversampling })
        addAndMakeVisible (c);
    oversampling.setButtonTooltip (0, "No oversampling: zero latency, more aliasing at high drive");
    oversampling.setButtonTooltip (1, "2x oversampling (recommended)");
    oversampling.setButtonTooltip (2, "4x oversampling: cleanest, more CPU");

    autoGainButton.setClickingTogglesState (true);
    autoGainButton.setTooltip ("Keeps each band at the same loudness while you change Drive.");
    addAndMakeVisible (autoGainButton);
    autoGainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (vts, dx::id::autoGain, autoGainButton);
    mix.attach (*this, vts, dx::id::mix, "Mix", "Dry / saturated balance of the whole plugin.", true);
    output.attach (*this, vts, dx::id::output, "Output", "Final level.", true, true);

    for (int b = 0; b < DriveXpertAudioProcessor::numBands; ++b)
        addAndMakeVisible (strips.add (new BandStrip (processor, b)));

    setSize (designWidth, designHeight);
    timerCallback();
    startTimerHz (30);
}

DriveXpertPanel::~DriveXpertPanel() { stopTimer(); }

void DriveXpertPanel::resized()
{
    presetBar.setBounds (330, 16, 276, 32);
    inMeter.setBounds (620, 16, 268, 32);
    outMeter.setBounds (904, 16, 260, 32);
    crossover.setBounds (32, 106, 888, 192);
    oversampling.setBounds (962, 126, 186, 30);
    autoGainButton.setBounds (962, 160, 186, 32);
    mix.slider.setBounds (958, 194, 98, 110);
    output.slider.setBounds (1056, 194, 98, 110);
    for (int b = 0; b < strips.size(); ++b)
        strips[b]->setBounds (16 + b * 290, 322, 278, 404);
}

void DriveXpertPanel::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    xui::drawHeader (g, designWidth, "DriveXpert", [] (juce::Graphics& gg, juce::Rectangle<float> r)
    {
        juce::Path clean, driven;
        for (int i = 0; i <= 40; ++i)
        {
            const float t = (float) i / 40.0f, x = r.getX() + t * r.getWidth();
            const float s = std::sin (t * juce::MathConstants<float>::twoPi * 1.5f);
            const float y1 = r.getCentreY() - s * r.getHeight() * 0.48f;
            const float y2 = r.getCentreY() - std::tanh (s * 3.0f) / std::tanh (3.0f) * r.getHeight() * 0.33f;
            if (i == 0) { clean.startNewSubPath (x, y1); driven.startNewSubPath (x, y2); }
            else { clean.lineTo (x, y1); driven.lineTo (x, y2); }
        }
        gg.setColour (colours::text.withAlpha (0.55f));
        gg.strokePath (clean, juce::PathStrokeType (1.8f));
        gg.setColour (colours::accent);
        gg.strokePath (driven, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    });
    xui::panelBox (g, { 16.0f, 78.0f, 920.0f, 232.0f }, "CROSSOVER  /  SPECTRUM");
    xui::panelBox (g, { 948.0f, 78.0f, 216.0f, 232.0f }, "MASTER");
    g.setColour (colours::muted);
    g.setFont (xui::uiFont (10.0f));
    g.drawText ("OVERSAMPLING", 966, 106, 180, 16, juce::Justification::centredLeft, false);
    g.setColour (colours::muted.withAlpha (0.75f));
    g.setFont (xui::uiFont (10.5f, false));
    g.drawText ("Drag crossover lines  /  double-click to reset  /  Shift-drag for fine steps  /  Auto Gain keeps the level while you drive",
                16, 736, 1148, 16, juce::Justification::centred, false);
}

void DriveXpertPanel::timerCallback()
{
    inMeter.pushPeak (processor.takeInputPeak());
    outMeter.pushPeak (processor.takeOutputPeak());
    presetBar.refresh();

    auto& vts = processor.getValueTreeState();
    const auto get = [&vts] (const char* base, int b) { return vts.getRawParameterValue (xpert::bandId (base, b))->load(); };
    bool anySolo = false;
    for (int b = 0; b < 4; ++b) anySolo = anySolo || get ("solo", b) > 0.5f;
    for (int b = 0; b < 4; ++b)
    {
        const bool audible = get ("mute", b) < 0.5f && (! anySolo || get ("solo", b) > 0.5f);
        const auto badge = get ("bypass", b) > 0.5f ? juce::String ("BYPASS")
                         : dx::typeNames()[(int) get (dx::id::type, b)] + " " + juce::String (get (dx::id::drive, b), 1) + " dB";
        crossover.setBandInfo (b, audible, badge);
        strips[b]->refresh();
    }
    crossover.refresh();
}
