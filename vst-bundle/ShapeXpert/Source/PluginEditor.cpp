#include "PluginEditor.h"

namespace colours = xui::colours;

//==============================================================================
EnvelopeGraph::EnvelopeGraph (ShapeXpertAudioProcessor& p, int b) : processor (p), band (b)
{
    auto& vts = processor.getValueTreeState();
    attackParam  = vts.getParameter (xpert::bandId (sx::id::attack, band));
    lengthParam  = vts.getParameter (xpert::bandId (sx::id::length, band));
    releaseParam = vts.getParameter (xpert::bandId (sx::id::release, band));
    bypassParam  = vts.getRawParameterValue (xpert::bandId ("bypass", band));
    setOpaque (true);
    setTooltip ("Drag the nodes: first = Attack gain, second = Length (and Attack), third = Release gain. Double-click resets.");
}

void EnvelopeGraph::refresh()
{
    attack = attackParam->convertFrom0to1 (attackParam->getValue());
    length = lengthParam->convertFrom0to1 (lengthParam->getValue());
    release = releaseParam->convertFrom0to1 (releaseParam->getValue());
    bypassed = bypassParam->load() > 0.5f;
    liveGainDb = processor.getBandGainDb (band);
    const int t = processor.getBandTriggers (band);
    if (t != lastTriggers) { lastTriggers = t; lastHitTime = juce::Time::getMillisecondCounter(); }
    repaint();
}

juce::Rectangle<float> EnvelopeGraph::plot() const { return getLocalBounds().toFloat().reduced (6.0f, 8.0f).withTrimmedTop (14.0f); }
float EnvelopeGraph::xForMs (float ms) const { auto p = plot(); return p.getX() + p.getWidth() * ms / windowMs; }
float EnvelopeGraph::msForX (float x) const  { auto p = plot(); return (x - p.getX()) / p.getWidth() * windowMs; }
float EnvelopeGraph::yForDb (float db) const { auto p = plot(); return p.getY() + p.getHeight() * (rangeDb - db) / (2.0f * rangeDb); }
float EnvelopeGraph::dbForY (float y) const  { auto p = plot(); return rangeDb - (y - p.getY()) / p.getHeight() * 2.0f * rangeDb; }

std::array<juce::Point<float>, 3> EnvelopeGraph::nodes() const
{
    const float fall = 3.0f * sx::EnvelopeShaperBand::fallTimeMs (length);
    const float tl = onsetMs + juce::jmax (riseMs + 2.0f, length);
    return { juce::Point<float> (xForMs (onsetMs + riseMs), yForDb (attack)),
             juce::Point<float> (xForMs (tl), yForDb (attack)),
             juce::Point<float> (xForMs (juce::jmin (windowMs - 4.0f, tl + fall)), yForDb (release)) };
}

void EnvelopeGraph::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.fillAll (colours::panel);
    g.setColour (colours::screen);
    g.fillRoundedRectangle (b.reduced (0.5f), 7.0f);
    g.setColour (colours::stroke);
    g.drawRoundedRectangle (b.reduced (0.5f), 7.0f, 1.0f);

    const auto p = plot();
    for (float t = 50.0f; t < windowMs; t += 50.0f)
    {
        g.setColour (colours::stroke.withAlpha (0.5f));
        g.drawVerticalLine (juce::roundToInt (xForMs (t)), p.getY(), p.getBottom());
    }
    for (float db = -18.0f; db <= 18.0f; db += 6.0f)
    {
        g.setColour (colours::stroke.withAlpha (db == 0.0f ? 1.0f : 0.45f));
        g.drawHorizontalLine (juce::roundToInt (yForDb (db)), p.getX(), p.getRight());
    }

    // Range text.
    std::array<float, 3> f { processor.getValueTreeState().getRawParameterValue ("xover1")->load(),
                             processor.getValueTreeState().getRawParameterValue ("xover2")->load(),
                             processor.getValueTreeState().getRawParameterValue ("xover3")->load() };
    xpert::Crossover4::constrain (f, juce::jmax (44100.0, processor.getCurrentSampleRate()));
    const float lo = band == 0 ? 20.0f : f[(size_t) band - 1], hi = band == 3 ? 20000.0f : f[(size_t) band];
    g.setFont (xui::monoFont (10.5f));
    g.setColour (colours::text);
    g.drawText (xpert::hzText (lo, 0) + " - " + xpert::hzText (hi, 0), b.reduced (8.0f, 4.0f).removeFromTop (14.0f), juce::Justification::centredLeft, false);
    g.setColour (colours::muted);
    g.setFont (xui::monoFont (9.0f));
    g.drawText ("0 dB", juce::Rectangle<float> (p.getRight() - 40.0f, yForDb (0.0f) - 13.0f, 38.0f, 12.0f), juce::Justification::centredRight, false);

    // Curve: rendered from the same two-stage smoothing the audio uses (rise exaggerated so it is visible).
    const float floorDb = -rangeDb;
    const float riseTau = riseMs * 0.3f, fallTau = sx::EnvelopeShaperBand::fallTimeMs (length) * 0.5f;
    const float tl = onsetMs + juce::jmax (riseMs + 2.0f, length);
    // Sample the envelope, then round every corner with two passes of a moving average (no pointy tips).
    constexpr float dt = 0.25f;
    const int count = (int) (windowMs / dt) + 1;
    std::vector<float> lv ((size_t) count);
    float stage = floorDb, level = floorDb;
    for (int k = 0; k < count; ++k)
    {
        const float t = (float) k * dt;
        const float target = t < onsetMs ? floorDb : t < tl ? attack : release;
        const float cf = std::exp (-dt / (t < tl ? riseTau : fallTau));
        stage = cf * stage + (1.0f - cf) * target;
        level = cf * level + (1.0f - cf) * stage;
        lv[(size_t) k] = level;
    }
    const int radius = juce::jmax (2, (int) (juce::jlimit (3.0f, 12.0f, length * 0.25f) / dt));
    for (int pass = 0; pass < 2; ++pass)
    {
        std::vector<float> src (lv);
        for (int k = 0; k < count; ++k)
        {
            float sum = 0.0f; int num = 0;
            for (int j = juce::jmax (0, k - radius); j <= juce::jmin (count - 1, k + radius); ++j) { sum += src[(size_t) j]; ++num; }
            lv[(size_t) k] = sum / (float) num;
        }
    }
    juce::Path curve;
    for (int k = 0; k < count; ++k)
    {
        const juce::Point<float> pt (xForMs ((float) k * dt), yForDb (lv[(size_t) k]));
        if (k == 0) curve.startNewSubPath (pt); else curve.lineTo (pt);
    }
    const auto c = bypassed ? colours::muted : colours::band (band);
    juce::Path fill (curve);
    fill.lineTo (p.getRight(), p.getBottom());
    fill.lineTo (p.getX(), p.getBottom());
    fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (c.withAlpha (0.38f), 0.0f, p.getY(), c.withAlpha (0.04f), 0.0f, p.getBottom(), false));
    g.fillPath (fill);
    g.setColour (c.withAlpha (0.18f));
    g.strokePath (curve, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c);
    g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Live gain line and hit flash.
    const bool hit = juce::Time::getMillisecondCounter() - lastHitTime < 150;
    if (! bypassed && std::abs (liveGainDb) > 0.1f)
    {
        g.setColour (colours::accent.withAlpha (0.6f));
        const float y = yForDb (juce::jlimit (-rangeDb, rangeDb, liveGainDb));
        const float dashes[] { 2.0f, 3.0f };
        g.drawDashedLine (juce::Line<float> (p.getX(), y, p.getRight(), y), dashes, 2, 1.0f);
    }

    const auto n = nodes();
    for (int i = 0; i < 3; ++i)
    {
        const bool lit = (i == 0 && hit) || i == dragIndex || i == hoverIndex;
        if (lit)
        {
            g.setColour (colours::accent.withAlpha (0.18f));
            g.fillEllipse (n[(size_t) i].x - 11.0f, n[(size_t) i].y - 11.0f, 22.0f, 22.0f);
        }
        const float r = lit ? 6.0f : 4.5f;
        g.setColour (colours::screen);
        g.fillEllipse (n[(size_t) i].x - r, n[(size_t) i].y - r, r * 2.0f, r * 2.0f);
        g.setColour (lit ? colours::accent : colours::text);
        g.drawEllipse (n[(size_t) i].x - r, n[(size_t) i].y - r, r * 2.0f, r * 2.0f, 1.8f);
    }
}

int EnvelopeGraph::nodeAt (juce::Point<float> pos) const
{
    const auto n = nodes();
    for (int i = 2; i >= 0; --i)
        if (n[(size_t) i].getDistanceFrom (pos) < 10.0f)
            return i;
    return -1;
}

void EnvelopeGraph::set (juce::RangedAudioParameter* p, float plain) { p->setValueNotifyingHost (p->convertTo0to1 (plain)); }

void EnvelopeGraph::mouseMove (const juce::MouseEvent& e)
{
    const int i = nodeAt (e.position);
    if (i != hoverIndex) { hoverIndex = i; repaint(); }
    setMouseCursor (i == 1 ? juce::MouseCursor::DraggingHandCursor : i >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void EnvelopeGraph::mouseExit (const juce::MouseEvent&) { hoverIndex = -1; repaint(); }

void EnvelopeGraph::mouseDown (const juce::MouseEvent& e)
{
    dragIndex = nodeAt (e.position);
    if (dragIndex == 0 || dragIndex == 1) attackParam->beginChangeGesture();
    if (dragIndex == 1) lengthParam->beginChangeGesture();
    if (dragIndex == 2) releaseParam->beginChangeGesture();
}

void EnvelopeGraph::mouseDrag (const juce::MouseEvent& e)
{
    if (dragIndex < 0) return;
    const float db = juce::jlimit (-20.0f, 20.0f, dbForY (e.position.y));
    const float fine = e.mods.isShiftDown() ? 0.1f : 0.5f;
    const float snapped = std::round (db / fine) * fine;
    if (dragIndex == 2) set (releaseParam, snapped);
    else set (attackParam, snapped);
    if (dragIndex == 1)
        set (lengthParam, juce::jlimit (5.0f, 200.0f, msForX (e.position.x) - onsetMs));
    refresh();
}

void EnvelopeGraph::mouseUp (const juce::MouseEvent&)
{
    if (dragIndex == 0 || dragIndex == 1) attackParam->endChangeGesture();
    if (dragIndex == 1) lengthParam->endChangeGesture();
    if (dragIndex == 2) releaseParam->endChangeGesture();
    dragIndex = -1;
}

void EnvelopeGraph::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = nodeAt (e.position);
    auto reset = [] (juce::RangedAudioParameter* p) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); };
    if (i == 0 || i == 1) reset (attackParam);
    if (i == 1) reset (lengthParam);
    if (i == 2) reset (releaseParam);
}

//==============================================================================
BandStrip::BandStrip (ShapeXpertAudioProcessor& p, int b)
    : processor (p), band (b), keys (p.getValueTreeState(), b), graph (p, b)
{
    auto& vts = processor.getValueTreeState();
    attack.attach (*this, vts, xpert::bandId (sx::id::attack, b), "Attack", "Gain on the hit, held for Length.", true, true);
    length.attach (*this, vts, xpert::bandId (sx::id::length, b), "Length", "How long the Attack gain lasts after each hit.", true);
    release.attach (*this, vts, xpert::bandId (sx::id::release, b), "Release", "Gain on the tail, until the next hit.", true, true);
    sensitivity.attach (*this, vts, xpert::bandId (sx::id::sens, b), "Sensitivity", "Hits quieter than this are ignored.", true);
    output.attach (*this, vts, xpert::bandId (sx::id::gain, b), "Output", "Band level after shaping.", true, true);
    addAndMakeVisible (keys);
    addAndMakeVisible (meter);
    addAndMakeVisible (graph);
}

void BandStrip::refresh()
{
    meter.pushPeak (processor.takeBandPeak (band));
    graph.refresh();
}

void BandStrip::paint (juce::Graphics& g)
{
    xui::panelBox (g, getLocalBounds().toFloat(), {});
    g.setColour (colours::band (band));
    g.fillEllipse (18.0f, 16.0f, 8.0f, 8.0f);
    g.setColour (colours::muted);
    g.setFont (xui::uiFont (11.5f));
    g.drawText ("BAND " + juce::String (band + 1), 32, 12, 100, 16, juce::Justification::centredLeft, false);
}

void BandStrip::resized()
{
    const int w = getWidth();
    keys.setBounds (w - 94, 8, 84, 26);
    meter.setBounds (14, 44, 10, 150);
    graph.setBounds (30, 44, w - 44, 150);
    const int kw = (w - 12) / 3;
    attack.slider.setBounds (6, 204, kw, 96);
    length.slider.setBounds (6 + kw, 204, kw, 96);
    release.slider.setBounds (6 + 2 * kw, 204, kw, 96);
    sensitivity.slider.setBounds (w / 2 - 96, 302, 96, 96);
    output.slider.setBounds (w / 2, 302, 96, 96);
}

//==============================================================================
ShapeXpertPanel::ShapeXpertPanel (ShapeXpertAudioProcessor& p)
    : processor (p), presetBar (p.getPresetManager()), crossover (p)
{
    setOpaque (true);
    auto& vts = processor.getValueTreeState();
    addAndMakeVisible (presetBar);
    addAndMakeVisible (inMeter);
    addAndMakeVisible (outMeter);
    addAndMakeVisible (crossover);

    liveButton.setClickingTogglesState (true);
    liveButton.setTooltip ("Live: no lookahead and no latency. Off: 2 ms lookahead catches the very start of each hit.");
    addAndMakeVisible (liveButton);
    liveAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (vts, sx::id::live, liveButton);
    mix.attach (*this, vts, sx::id::mix, "Mix", "Dry / shaped balance.", false);
    output.attach (*this, vts, sx::id::output, "Output", "Final level.", false, true);

    for (int b = 0; b < ShapeXpertAudioProcessor::numBands; ++b)
        addAndMakeVisible (strips.add (new BandStrip (processor, b)));

    setSize (designWidth, designHeight);
    timerCallback();
    startTimerHz (30);
}

ShapeXpertPanel::~ShapeXpertPanel() { stopTimer(); }

void ShapeXpertPanel::resized()
{
    presetBar.setBounds (330, 16, 276, 32);
    inMeter.setBounds (620, 16, 268, 32);
    outMeter.setBounds (904, 16, 260, 32);
    crossover.setBounds (32, 106, 888, 192);
    liveButton.setBounds (964, 108, 184, 36);
    mix.slider.setBounds (958, 152, 98, 124);
    output.slider.setBounds (1056, 152, 98, 124);
    for (int b = 0; b < strips.size(); ++b)
        strips[b]->setBounds (16 + b * 290, 322, 278, 404);
}

void ShapeXpertPanel::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    xui::drawHeader (g, designWidth, "ShapeXpert", [] (juce::Graphics& gg, juce::Rectangle<float> r)
    {
        juce::Path spike, shaped;
        const float x = r.getX(), y = r.getBottom(), w = r.getWidth(), h = r.getHeight();
        spike.startNewSubPath (x, y); spike.lineTo (x + w * 0.15f, y); spike.lineTo (x + w * 0.24f, y - h); spike.lineTo (x + w * 0.35f, y); spike.lineTo (x + w, y);
        shaped.startNewSubPath (x, y); shaped.lineTo (x + w * 0.15f, y);
        shaped.quadraticTo (x + w * 0.2f, y - h * 0.85f, x + w * 0.3f, y - h * 0.85f);
        shaped.lineTo (x + w * 0.5f, y - h * 0.85f);
        shaped.quadraticTo (x + w * 0.62f, y - h * 0.4f, x + w, y - h * 0.4f);
        gg.setColour (colours::text.withAlpha (0.7f));
        gg.strokePath (spike, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        gg.setColour (colours::accent);
        gg.strokePath (shaped, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    });
    xui::panelBox (g, { 16.0f, 78.0f, 920.0f, 232.0f }, "CROSSOVER  /  SPECTRUM");
    xui::panelBox (g, { 948.0f, 78.0f, 216.0f, 232.0f }, "MASTER");
    g.setColour (colours::muted);
    g.setFont (xui::monoFont (10.5f));
    g.drawText (latencyText, 948, 280, 216, 16, juce::Justification::centred, false);
    g.setColour (colours::muted.withAlpha (0.75f));
    g.setFont (xui::uiFont (10.5f, false));
    g.drawText ("Drag crossover lines and envelope nodes  /  double-click to reset  /  Shift-drag for fine steps",
                16, 736, 1148, 16, juce::Justification::centred, false);
}

void ShapeXpertPanel::timerCallback()
{
    inMeter.pushPeak (processor.takeInputPeak());
    outMeter.pushPeak (processor.takeOutputPeak());
    presetBar.refresh();

    auto& vts = processor.getValueTreeState();
    bool anySolo = false;
    for (int b = 0; b < 4; ++b)
        anySolo = anySolo || vts.getRawParameterValue (xpert::bandId ("solo", b))->load() > 0.5f;
    for (int b = 0; b < 4; ++b)
    {
        const bool audible = vts.getRawParameterValue (xpert::bandId ("mute", b))->load() < 0.5f
                          && (! anySolo || vts.getRawParameterValue (xpert::bandId ("solo", b))->load() > 0.5f);
        const bool bypass = vts.getRawParameterValue (xpert::bandId ("bypass", b))->load() > 0.5f;
        crossover.setBandInfo (b, audible, bypass ? juce::String ("BYPASS") : xpert::dbText (processor.getBandGainDb (b), 0));
        strips[b]->refresh();
    }
    crossover.refresh();

    const auto lat = processor.getLatencySamples() > 0 ? "LOOKAHEAD " + juce::String (processor.getLatencyMs(), 1) + " ms"
                                                       : juce::String ("LIVE  /  0 ms");
    if (lat != latencyText) { latencyText = lat; repaint (948, 280, 216, 16); }
}
