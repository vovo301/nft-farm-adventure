#include "PluginEditor.h"

namespace
{
    namespace colours
    {
        const juce::Colour background { 0xff0a0c0e };
        const juce::Colour panel      { 0xff14171a };
        const juce::Colour raised     { 0xff1c2024 };
        const juce::Colour stroke     { 0xff2c3238 };
        const juce::Colour screen     { 0xff07090a };
        const juce::Colour text       { 0xffeef1ea };
        const juce::Colour muted      { 0xff7f878e };
        const juce::Colour accent     { 0xffc8f53a };   // neon lime
        const juce::Colour hot        { 0xffff4a2b };   // meter clip
        const juce::Colour warm       { 0xffffcf3a };   // meter upper range
    }

    juce::Path circle (juce::Point<float> c, float r)
    {
        juce::Path p;
        p.addEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        return p;
    }

    juce::String gainToText (float y)
    {
        if (y <= 0.0005f) return "-inf dB";
        return juce::String (20.0f * std::log10 (y), 1) + " dB";
    }

    juce::Font monoFont (float size)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, juce::Font::bold));
    }
}

//==============================================================================
PhaseXpertLookAndFeel::PhaseXpertLookAndFeel()
{
    setColour (juce::ComboBox::textColourId, colours::accent);
    setColour (juce::PopupMenu::backgroundColourId, colours::raised);
    setColour (juce::PopupMenu::textColourId, colours::text);
    setColour (juce::PopupMenu::headerTextColourId, colours::muted);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::accent);
    setColour (juce::PopupMenu::highlightedTextColourId, colours::background);
    setColour (juce::TooltipWindow::backgroundColourId, colours::raised);
    setColour (juce::TooltipWindow::textColourId, colours::text);
    setColour (juce::TooltipWindow::outlineColourId, colours::accent.withAlpha (0.5f));
    setColour (juce::Label::textColourId, colours::text);
}

juce::Font PhaseXpertLookAndFeel::uiFont (float size, bool bold)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)).withExtraKerningFactor (0.06f);
}

bool PhaseXpertLookAndFeel::isLit (const juce::Button& b)
{
    return b.getToggleState() || (bool) b.getProperties()["led"];
}

void PhaseXpertLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                              float sliderPos, float startAngle, float endAngle,
                                              juce::Slider& slider)
{
    auto area = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
    auto nameArea = area.removeFromBottom (16.0f);
    auto valueArea = area.removeFromBottom (24.0f);
    area.removeFromBottom (6.0f);

    const float size = juce::jmin (area.getWidth(), area.getHeight());
    const auto c = area.getCentre();
    const float ringR = size * 0.5f - 6.0f;
    const float bodyR = ringR * 0.74f;
    const float pos = juce::jlimit (0.0f, 1.0f, sliderPos);
    const float angle = startAngle + pos * (endAngle - startAngle);
    const auto dir = [] (float a) { return juce::Point<float> (std::sin (a), -std::cos (a)); };
    const bool enabled = slider.isEnabled();

    // Track + neon value arc.
    juce::Path track;
    track.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, startAngle, endAngle, true);
    g.setColour (colours::stroke);
    g.strokePath (track, juce::PathStrokeType (4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (pos > 0.001f)
    {
        juce::Path arc;
        arc.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, startAngle, angle, true);
        g.setColour (colours::accent.withAlpha (0.16f));
        g.strokePath (arc, juce::PathStrokeType (11.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (colours::accent);
        g.strokePath (arc, juce::PathStrokeType (4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Body: soft drop shadow, satin gradient, rim light.
    juce::DropShadow (juce::Colours::black.withAlpha (0.7f), 16, { 0, 6 }).drawForPath (g, circle (c, bodyR));
    juce::ColourGradient body (juce::Colour (0xff30363c), c.x, c.y - bodyR,
                               juce::Colour (0xff111416), c.x, c.y + bodyR, false);
    g.setGradientFill (body);
    g.fillPath (circle (c, bodyR));

    juce::ColourGradient face (juce::Colour (0xff262b30), c.x, c.y - bodyR * 0.8f,
                               juce::Colour (0xff15181b), c.x, c.y + bodyR * 0.8f, false);
    g.setGradientFill (face);
    g.fillPath (circle (c, bodyR * 0.86f));

    g.setColour (juce::Colours::white.withAlpha (0.10f));
    juce::Path rim;
    rim.addCentredArc (c.x, c.y, bodyR - 0.5f, bodyR - 0.5f, 0.0f, -2.2f, 2.2f, true);
    g.strokePath (rim, juce::PathStrokeType (1.0f));

    // Pointer.
    const auto p1 = c + dir (angle) * (bodyR * 0.30f);
    const auto p2 = c + dir (angle) * (bodyR * 0.74f);
    g.setColour (enabled ? colours::text : colours::muted);
    g.drawLine (p1.x, p1.y, p2.x, p2.y, 3.0f);
    g.setColour (colours::accent.withAlpha (enabled ? 1.0f : 0.4f));
    g.fillEllipse (p2.x - 2.6f, p2.y - 2.6f, 5.2f, 5.2f);

    g.setColour (enabled ? colours::text : colours::muted);
    g.setFont (monoFont (14.0f));
    g.drawText (slider.getTextFromValue (slider.getValue()), valueArea, juce::Justification::centred, false);

    g.setColour (colours::muted);
    g.setFont (uiFont (11.0f));
    g.drawText (slider.getName().toUpperCase(), nameArea, juce::Justification::centred, false);
}

void PhaseXpertLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                                  const juce::Colour&, bool highlighted, bool down)
{
    auto r = button.getLocalBounds().toFloat().reduced (2.0f);
    r.removeFromBottom (2.0f);
    const float radius = 7.0f;
    const bool lit = isLit (button);
    const float press = down ? 1.5f : 0.0f;

    // Contact shadow - gives the key its height.
    if (! down)
    {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (r.translated (0.0f, 2.0f), radius);
    }

    const auto key = r.translated (0.0f, press);
    if (lit)
    {
        g.setColour (colours::accent.withAlpha (0.12f));
        g.fillRoundedRectangle (key.expanded (3.0f), radius + 3.0f);
    }

    auto top = lit ? juce::Colour (0xff27301a) : juce::Colour (0xff252a2f);
    auto bottom = lit ? juce::Colour (0xff171c10) : juce::Colour (0xff17191c);
    if (highlighted && ! down) { top = top.brighter (0.12f); bottom = bottom.brighter (0.08f); }
    if (down)                  { top = top.darker (0.2f);    bottom = bottom.darker (0.1f); }
    juce::ColourGradient fill (top, 0.0f, key.getY(), bottom, 0.0f, key.getBottom(), false);
    g.setGradientFill (fill);
    g.fillRoundedRectangle (key, radius);

    // Top light edge.
    g.setColour (juce::Colours::white.withAlpha (down ? 0.03f : 0.09f));
    g.drawLine (key.getX() + radius, key.getY() + 1.0f, key.getRight() - radius, key.getY() + 1.0f, 1.0f);

    g.setColour (lit ? colours::accent : (highlighted ? colours::muted.withAlpha (0.6f) : colours::stroke.brighter (0.15f)));
    g.drawRoundedRectangle (key.reduced (0.5f), radius, lit ? 1.6f : 1.0f);
}

void PhaseXpertLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool down)
{
    auto r = button.getLocalBounds().toFloat().reduced (2.0f);
    r.removeFromBottom (2.0f);
    r = r.translated (0.0f, down ? 1.5f : 0.0f);
    const bool lit = isLit (button);
    g.setFont (uiFont (12.5f));
    g.setColour ((lit ? colours::accent : colours::text.withAlpha (0.85f)).withAlpha (button.isEnabled() ? 1.0f : 0.35f));
    g.drawFittedText (button.getButtonText(), r.reduced (4.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.6f);
}

void PhaseXpertLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                                          int, int, int, int, juce::ComboBox&)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (1.0f);
    g.setColour (isButtonDown ? colours::raised.brighter (0.05f) : colours::raised);
    g.fillRoundedRectangle (r, 7.0f);
    g.setColour (colours::stroke.brighter (0.15f));
    g.drawRoundedRectangle (r, 7.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) width - 14.0f, ay = (float) height * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (colours::accent);
    g.fillPath (arrow);
}

void PhaseXpertLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (10, 1, box.getWidth() - 28, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setColour (juce::Label::textColourId, colours::accent);
    label.setJustificationType (juce::Justification::centredLeft);
}

juce::Font PhaseXpertLookAndFeel::getComboBoxFont (juce::ComboBox&) { return monoFont (14.0f); }
juce::Font PhaseXpertLookAndFeel::getPopupMenuFont()                { return uiFont (14.0f, false); }

void PhaseXpertLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (colours::raised);
    g.setColour (colours::stroke.brighter (0.2f));
    g.drawRect (0, 0, width, height, 1);
}

//==============================================================================
void LcdDisplay::setRows (std::vector<Row> newRows)
{
    bool same = newRows.size() == rows.size();
    for (size_t i = 0; same && i < rows.size(); ++i)
        same = rows[i].label == newRows[i].label && rows[i].value == newRows[i].value
            && rows[i].led == newRows[i].led && rows[i].highlight == newRows[i].highlight;
    if (same)
        return;
    rows = std::move (newRows);
    repaint();
}

void LcdDisplay::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.fillAll (colours::panel);
    g.setColour (colours::screen);
    g.fillRoundedRectangle (b.reduced (0.5f), 9.0f);
    g.setColour (colours::stroke);
    g.drawRoundedRectangle (b.reduced (0.5f), 9.0f, 1.0f);

    if (rows.empty())
        return;

    auto content = b.reduced (14.0f, 8.0f);
    const float rowH = content.getHeight() / (float) rows.size();
    for (size_t i = 0; i < rows.size(); ++i)
    {
        auto row = content.removeFromTop (rowH);
        const auto& r = rows[i];
        if (i > 0)
        {
            g.setColour (colours::stroke.withAlpha (0.6f));
            g.drawHorizontalLine (juce::roundToInt (row.getY()), row.getX(), row.getRight());
        }
        if (r.led >= 0)
        {
            const auto c = juce::Point<float> (row.getX() + 4.0f, row.getCentreY());
            if (r.led > 0)
            {
                g.setColour (colours::accent.withAlpha (0.25f));
                g.fillEllipse (c.x - 7.0f, c.y - 7.0f, 14.0f, 14.0f);
                g.setColour (colours::accent);
                g.fillEllipse (c.x - 3.5f, c.y - 3.5f, 7.0f, 7.0f);
            }
            else
            {
                g.setColour (colours::muted.withAlpha (0.6f));
                g.drawEllipse (c.x - 3.5f, c.y - 3.5f, 7.0f, 7.0f, 1.2f);
            }
            row.removeFromLeft (16.0f);
        }
        g.setFont (PhaseXpertLookAndFeel::uiFont (11.0f));
        g.setColour (colours::muted);
        g.drawText (r.label.toUpperCase(), row, juce::Justification::centredLeft, false);
        g.setFont (monoFont (r.highlight ? 16.0f : 13.5f));
        g.setColour (r.highlight ? colours::accent : colours::text);
        g.drawText (r.value, row, juce::Justification::centredRight, false);
    }
}

//==============================================================================
void LevelMeter::pushPeak (float linearPeak)
{
    const float db = linearPeak > 1.0e-5f ? 20.0f * std::log10 (linearPeak) : -80.0f;
    levelDb = juce::jmax (db, levelDb - 1.6f);      // ~48 dB/s fall at 30 fps
    if (db >= holdDb) { holdDb = db; holdFrames = 45; }
    else if (--holdFrames <= 0) holdDb = juce::jmax (levelDb, holdDb - 1.0f);
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.fillAll (colours::panel);

    g.setFont (PhaseXpertLookAndFeel::uiFont (11.0f));
    g.setColour (colours::muted);
    g.drawText (title, b.removeFromLeft (64.0f), juce::Justification::centredLeft, false);

    auto readout = b.removeFromRight (50.0f);
    g.setFont (monoFont (13.0f));
    g.setColour (holdDb > -0.5f ? colours::hot : colours::text);
    g.drawText (holdDb <= -79.0f ? "-inf" : juce::String (holdDb, 1), readout, juce::Justification::centredRight, false);

    auto bar = b.reduced (0.0f, 8.0f).withTrimmedRight (8.0f);
    constexpr int segments = 24;
    const float gap = 2.0f;
    const float w = (bar.getWidth() - gap * (segments - 1)) / (float) segments;
    for (int i = 0; i < segments; ++i)
    {
        const float segDb = -48.0f + 48.0f * (float) (i + 1) / (float) segments;
        const auto colour = segDb > -1.5f ? colours::hot : segDb > -9.0f ? colours::warm : colours::accent;
        const bool on = levelDb >= segDb - 48.0f / segments;
        const bool hold = std::abs (holdDb - segDb) < 48.0f / segments * 0.5f;
        g.setColour (on || hold ? colour : colours::raised.brighter (0.06f));
        g.fillRoundedRectangle (bar.getX() + (float) i * (w + gap), bar.getY(), w, bar.getHeight(), 1.5f);
    }
}

//==============================================================================
PresetTile::PresetTile (int presetIndex)
    : juce::Button (px::presetNames()[presetIndex]), index (presetIndex), shape (px::makePreset (presetIndex))
{
    setTooltip ("Load the " + px::presetNames()[presetIndex] + " curve");
}

void PresetTile::setActive (bool shouldBeActive)
{
    if (active != shouldBeActive)
    {
        active = shouldBeActive;
        repaint();
    }
}

void PresetTile::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto b = getLocalBounds().toFloat().reduced (1.5f).translated (0.0f, down ? 1.0f : 0.0f);
    if (! down)
    {
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (b.translated (0.0f, 2.0f), 9.0f);
    }
    g.setColour (active ? juce::Colour (0xff1d2414) : (highlighted ? colours::raised.brighter (0.05f) : colours::raised));
    g.fillRoundedRectangle (b, 9.0f);
    g.setColour (active ? colours::accent : (highlighted ? colours::muted.withAlpha (0.6f) : colours::stroke.brighter (0.1f)));
    g.drawRoundedRectangle (b.reduced (0.5f), 9.0f, active ? 1.8f : 1.0f);

    auto label = b.removeFromBottom (22.0f);
    auto plot = b.reduced (14.0f, 10.0f).withTrimmedTop (4.0f);
    juce::Path curve;
    for (int i = 0; i <= 48; ++i)
    {
        const float t = (float) i / 48.0f;
        const auto pt = juce::Point<float> (plot.getX() + t * plot.getWidth(),
                                            plot.getBottom() - px::evaluateShape (shape, t, false) * plot.getHeight());
        if (i == 0) curve.startNewSubPath (pt); else curve.lineTo (pt);
    }
    if (active)
    {
        g.setColour (colours::accent.withAlpha (0.2f));
        g.strokePath (curve, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (active ? colours::accent : colours::text.withAlpha (highlighted ? 0.9f : 0.65f));
    g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setFont (PhaseXpertLookAndFeel::uiFont (10.5f));
    g.setColour (active ? colours::accent : colours::muted);
    g.drawText (getButtonText().toUpperCase(), label.withTrimmedLeft (12.0f), juce::Justification::centredLeft, false);
}

//==============================================================================
EnvelopeDisplay::EnvelopeDisplay (PhaseXpertAudioProcessor& p) : processor (p)
{
    setOpaque (true);
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
    refreshFromProcessor();
}

void EnvelopeDisplay::refreshFromProcessor()
{
    const auto v = processor.getShapeVersion();
    if (v != shapeVersion || dragIndex < 0)
    {
        shape = processor.getShape();
        shapeVersion = v;
    }
    auto& vts = processor.getValueTreeState();
    linear   = vts.getRawParameterValue (px::id::linear)->load() > 0.5f;
    snap     = vts.getRawParameterValue (px::id::snap)->load() > 0.5f;
    division = (int) vts.getRawParameterValue (px::id::division)->load();
    grid     = (int) vts.getRawParameterValue (px::id::grid)->load();
    playPhase = processor.getPlayPhase();
    synced = processor.isHostSynced();
    processor.copyScope (kick.data(), bass.data(), bassOut.data());
}

juce::Rectangle<float> EnvelopeDisplay::plotArea() const
{
    return getLocalBounds().toFloat().withTrimmedLeft (52.0f).withTrimmedRight (18.0f)
                                     .withTrimmedTop (36.0f).withTrimmedBottom (28.0f);
}

juce::Point<float> EnvelopeDisplay::toScreen (float x, float y) const
{
    const auto p = plotArea();
    return { p.getX() + x * p.getWidth(), p.getBottom() - y * p.getHeight() };
}

juce::Point<float> EnvelopeDisplay::toNormal (juce::Point<float> s) const
{
    const auto p = plotArea();
    return { juce::jlimit (0.0f, 1.0f, (s.x - p.getX()) / p.getWidth()),
             juce::jlimit (0.0f, 1.0f, (p.getBottom() - s.y) / p.getHeight()) };
}

int EnvelopeDisplay::nodeAt (juce::Point<float> s) const
{
    int best = -1;
    float bestDistance = 12.0f * 12.0f;
    for (int i = 0; i < shape.count; ++i)
    {
        const auto d = toScreen (shape.x[(size_t) i], shape.y[(size_t) i]).getDistanceSquaredFrom (s);
        if (d < bestDistance)
        {
            bestDistance = d;
            best = i;
        }
    }
    return best;
}

float EnvelopeDisplay::snapX (float x, float lo, float hi, float fallback) const
{
    const auto steps = (float) px::gridSteps (division, grid);
    auto c = std::round (x * steps) / steps;
    if (c < lo) c = std::ceil (lo * steps - 1.0e-4f) / steps;
    if (c > hi) c = std::floor (hi * steps + 1.0e-4f) / steps;
    return (c >= lo - 1.0e-4f && c <= hi + 1.0e-4f) ? c : fallback;
}

void EnvelopeDisplay::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.fillAll (colours::panel);
    g.setColour (colours::screen);
    g.fillRoundedRectangle (b.reduced (0.5f), 10.0f);
    g.setColour (colours::stroke);
    g.drawRoundedRectangle (b.reduced (0.5f), 10.0f, 1.0f);

    const auto plot = plotArea();

    // ---- gain lines
    g.setFont (monoFont (10.5f));
    for (const auto level : { 1.0f, 0.5f, 0.25f, 0.0f })
    {
        const auto y = toScreen (0.0f, level).y;
        g.setColour (juce::Colours::white.withAlpha ((level > 0.99f || level < 0.01f) ? 0.10f : 0.05f));
        g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
        g.setColour (colours::muted.withAlpha (0.8f));
        g.drawText (level <= 0.0f ? "-inf" : juce::String (juce::roundToInt (20.0f * std::log10 (level))) + "dB",
                    juce::Rectangle<float> (b.getX() + 4.0f, y - 7.0f, 40.0f, 14.0f), juce::Justification::centredRight, false);
    }

    // ---- grid: the very same steps the mouse snaps to
    const int steps = px::gridSteps (division, grid);
    const float stepBeats = px::divisionBeats (division) / (float) steps;
    const float strength = snap ? 1.0f : 0.5f;
    for (int i = 0; i <= steps; ++i)
    {
        const float x = plot.getX() + plot.getWidth() * (float) i / (float) steps;
        const float beatPos = (float) i * stepBeats;
        const bool isBar  = std::abs (std::fmod (beatPos, 4.0f)) < 1.0e-4f;
        const bool isBeat = std::abs (beatPos - std::round (beatPos)) < 1.0e-4f;
        g.setColour (juce::Colours::white.withAlpha ((isBar ? 0.20f : isBeat ? 0.13f : 0.06f) * strength));
        g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());

        juce::String label;
        if (px::divisionBeats (division) > 1.0f)
        {
            if (isBeat && i < steps)
                label = juce::String ((int) (beatPos / 4.0f) + 1) + "." + juce::String ((int) std::fmod (beatPos, 4.0f) + 1);
        }
        else if (steps <= 16 && i < steps)
        {
            label = juce::String (i + 1);
        }
        if (label.isNotEmpty())
        {
            g.setFont (monoFont (10.5f));
            g.setColour (isBeat ? colours::text.withAlpha (0.7f) : colours::muted);
            g.drawText (label, juce::Rectangle<float> (x + 4.0f, plot.getY() - 20.0f, 40.0f, 14.0f),
                        juce::Justification::centredLeft, false);
        }
    }

    // ---- live scope: kick (white), bass before ducking (grey) and after ducking
    //      (neon). Both bass traces share one scale, so the ducking is read 1:1.
    {
        const float mid = plot.getCentreY(), half = plot.getHeight() * 0.46f;
        float kickPeak = 0.05f, bassPeak = 0.05f;
        for (size_t i = 0; i < kick.size(); ++i)
        {
            kickPeak = juce::jmax (kickPeak, std::abs (kick[i]));
            bassPeak = juce::jmax (bassPeak, std::abs (bass[i]), std::abs (bassOut[i]));
        }
        const auto trace = [&] (const std::array<float, PhaseXpertAudioProcessor::scopeSize>& data, float scale)
        {
            juce::Path p;
            for (int i = 0; i < PhaseXpertAudioProcessor::scopeSize; ++i)
            {
                const float x = plot.getX() + plot.getWidth() * ((float) i + 0.5f) / (float) PhaseXpertAudioProcessor::scopeSize;
                const float y = mid - data[(size_t) i] * scale;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            return p;
        };
        g.setColour (colours::muted.withAlpha (0.35f));
        g.strokePath (trace (bass, half / bassPeak), juce::PathStrokeType (1.0f));
        g.setColour (colours::text.withAlpha (0.62f));
        g.strokePath (trace (kick, half / kickPeak), juce::PathStrokeType (1.0f));
        const auto ducked = trace (bassOut, half / bassPeak);
        g.setColour (colours::accent.withAlpha (0.18f));
        g.strokePath (ducked, juce::PathStrokeType (4.0f));
        g.setColour (colours::accent.withAlpha (0.9f));
        g.strokePath (ducked, juce::PathStrokeType (1.3f));
    }

    // ---- envelope, sampled from the same function the audio thread uses
    juce::Path curvePath;
    const int width = juce::jmax (2, (int) plot.getWidth());
    for (int i = 0; i <= width; ++i)
    {
        const float phase = (float) i / (float) width;
        const auto p = toScreen (phase, px::evaluateShape (shape, phase, linear));
        if (i == 0) curvePath.startNewSubPath (p); else curvePath.lineTo (p);
    }
    auto fill = curvePath;
    fill.lineTo (plot.getRight(), plot.getBottom());
    fill.lineTo (plot.getX(), plot.getBottom());
    fill.closeSubPath();
    juce::ColourGradient fillGrad (colours::accent.withAlpha (0.14f), 0.0f, plot.getY(),
                                   colours::accent.withAlpha (0.0f), 0.0f, plot.getBottom(), false);
    g.setGradientFill (fillGrad);
    g.fillPath (fill);
    g.setColour (colours::accent.withAlpha (0.18f));
    g.strokePath (curvePath, juce::PathStrokeType (10.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (colours::accent);
    g.strokePath (curvePath, juce::PathStrokeType (2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // ---- playhead (output time = what you hear)
    {
        const float x = plot.getX() + playPhase * plot.getWidth();
        const auto onCurve = toScreen (playPhase, px::evaluateShape (shape, playPhase, linear));
        g.setColour (colours::text.withAlpha (synced ? 0.35f : 0.15f));
        g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
        g.setColour (colours::accent.withAlpha (0.3f));
        g.fillEllipse (onCurve.x - 8.0f, onCurve.y - 8.0f, 16.0f, 16.0f);
        g.setColour (colours::text);
        g.fillEllipse (onCurve.x - 3.5f, onCurve.y - 3.5f, 7.0f, 7.0f);
    }

    // ---- segment bend handles (small diamonds mid-segment)
    for (int k = 0; k < shape.count - 1; ++k)
    {
        if (toScreen (shape.x[(size_t) k + 1], 0.0f).x - toScreen (shape.x[(size_t) k], 0.0f).x <= 24.0f)
            continue;
        const auto p = segmentHandle (k);
        const bool bent = std::abs (shape.curve[(size_t) k]) >= 1.0e-3f;
        const bool on = k == curveIndex || k == curveHover;
        const float r = on ? 5.5f : 4.0f;
        juce::Path d;
        d.addQuadrilateral (p.x, p.y - r, p.x + r, p.y, p.x, p.y + r, p.x - r, p.y);
        g.setColour (colours::screen);
        g.fillPath (d);
        g.setColour (bent || on ? colours::accent : colours::muted.withAlpha (0.7f));
        g.strokePath (d, juce::PathStrokeType (1.6f));
        if (on && bent)
        {
            g.setFont (monoFont (10.5f));
            g.drawText ((shape.curveType[(size_t) k] == 1 ? "PARAB " : "EXP ") + juce::String (juce::roundToInt (shape.curve[(size_t) k] * 100.0f)),
                        juce::Rectangle<float> (p.x - 40.0f, p.y + 8.0f, 80.0f, 14.0f), juce::Justification::centred, false);
        }
    }

    // ---- nodes
    for (int i = 0; i < shape.count; ++i)
    {
        const auto p = toScreen (shape.x[(size_t) i], shape.y[(size_t) i]);
        const bool active = i == dragIndex, hover = i == hoverIndex;
        const float r = active ? 7.5f : hover ? 7.0f : 6.0f;
        if (active)
        {
            g.setColour (colours::accent.withAlpha (0.3f));
            g.drawVerticalLine (juce::roundToInt (p.x), plot.getY(), plot.getBottom());
            g.setColour (colours::accent.withAlpha (0.2f));
            g.fillEllipse (p.x - 15.0f, p.y - 15.0f, 30.0f, 30.0f);
        }
        g.setColour (active ? colours::accent : colours::screen);
        g.fillEllipse (p.x - r, p.y - r, r * 2.0f, r * 2.0f);
        g.setColour (active ? colours::text : colours::accent);
        g.drawEllipse (p.x - r, p.y - r, r * 2.0f, r * 2.0f, 2.2f);
    }

    // ---- legend
    {
        auto legend = juce::Rectangle<float> (b.getRight() - 380.0f, b.getBottom() - 22.0f, 368.0f, 14.0f);
        g.setFont (PhaseXpertLookAndFeel::uiFont (10.5f));
        const std::pair<juce::Colour, const char*> items[] { { colours::text, "KICK" }, { colours::muted.withAlpha (0.6f), "BASS IN" },
                                                             { colours::accent.withAlpha (0.8f), "BASS OUT" }, { colours::accent, "GAIN" } };
        for (const auto& [colour, text] : items)
        {
            auto slot = legend.removeFromLeft (92.0f);
            g.setColour (colour);
            g.fillRoundedRectangle (slot.removeFromLeft (14.0f).withSizeKeepingCentre (14.0f, 3.0f), 1.5f);
            g.setColour (colours::muted);
            g.drawText (text, slot.withTrimmedLeft (6.0f), juce::Justification::centredLeft, false);
        }
    }

    // ---- drag readout
    if (dragIndex >= 0 && dragIndex < shape.count)
    {
        const float x = shape.x[(size_t) dragIndex], y = shape.y[(size_t) dragIndex];
        const juce::String where = dragSnapped
            ? "step " + juce::String (juce::roundToInt (x * (float) steps)) + "/" + juce::String (steps)
            : juce::String (x * 100.0f, 1) + "%";
        auto p = toScreen (x, y);
        auto box = juce::Rectangle<float> (p.x + 14.0f, p.y - 32.0f, 156.0f, 22.0f);
        if (box.getRight() > plot.getRight()) box.setX (p.x - 170.0f);
        if (box.getY() < plot.getY()) box.setY (p.y + 14.0f);
        g.setColour (colours::raised);
        g.fillRoundedRectangle (box, 6.0f);
        g.setColour (colours::accent);
        g.drawRoundedRectangle (box, 6.0f, 1.2f);
        g.setFont (monoFont (11.5f));
        g.setColour (colours::text);
        g.drawText (where + "   " + gainToText (y), box, juce::Justification::centred, false);
    }
}

void EnvelopeDisplay::mouseMove (const juce::MouseEvent& e)
{
    const auto hit = nodeAt (e.position);
    const auto seg = hit < 0 ? segmentHandleAt (e.position) : -1;
    if (hit != hoverIndex || seg != curveHover)
    {
        hoverIndex = hit;
        curveHover = seg;
        setMouseCursor (hit >= 0 ? juce::MouseCursor::DraggingHandCursor
                                 : seg >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::CrosshairCursor);
        setTooltip (seg >= 0 ? "Drag up/down to bend this segment (Shift = fine). Right-click: exponential / parabolic. Double-click: reset." : juce::String());
        repaint();
    }
}

void EnvelopeDisplay::mouseExit (const juce::MouseEvent&)
{
    hoverIndex = -1;
    repaint();
}

void EnvelopeDisplay::mouseDown (const juce::MouseEvent& e)
{
    const auto hit = nodeAt (e.position);
    const auto seg = hit < 0 ? segmentHandleAt (e.position) : -1;
    if (seg >= 0)
    {
        if (e.mods.isPopupMenu())
            showSegmentMenu (seg);
        else if (e.getNumberOfClicks() >= 2)
            processor.setSegmentCurve (seg, 0.0f);          // double-click: back to automatic
        else
        {
            curveIndex = seg;
            curveStart = shape.curve[(size_t) seg];
            curveStartY = e.position.y;
        }
        shape = processor.getShape();
        shapeVersion = processor.getShapeVersion();
        repaint();
        return;
    }

    if (e.mods.isPopupMenu())
    {
        if (hit >= 0)
            processor.removeShapePoint (hit);
        else
            showContextMenu();
    }
    else if (e.getNumberOfClicks() >= 2)
    {
        if (hit >= 0)
        {
            processor.removeShapePoint (hit);
        }
        else
        {
            const auto n = toNormal (e.position);
            const bool doSnap = snap && ! e.mods.isShiftDown();
            const auto x = doSnap ? snapX (n.x, 0.0f, 1.0f, n.x) : n.x;
            dragIndex = processor.addShapePoint (x, n.y);
            if (dragIndex < 0 && doSnap)                 // grid line already taken: put it where clicked
                dragIndex = processor.addShapePoint (n.x, n.y);
            dragSnapped = doSnap && dragIndex >= 0 && std::abs (x - n.x) < 1.0e-6f;
        }
    }
    else
    {
        dragIndex = hit;
        dragSnapped = snap && ! e.mods.isShiftDown();
    }

    shape = processor.getShape();
    shapeVersion = processor.getShapeVersion();
    hoverIndex = nodeAt (e.position);
    repaint();
}

void EnvelopeDisplay::dragNode (const juce::MouseEvent& e)
{
    if (dragIndex < 0 || dragIndex >= shape.count)
        return;

    const auto n = toNormal (e.position);
    const auto i = (size_t) dragIndex;
    const float lo = dragIndex > 0 ? shape.x[i - 1] + px::minPointSpacing : 0.0f;
    const float hi = dragIndex < shape.count - 1 ? shape.x[i + 1] - px::minPointSpacing : 1.0f;

    dragSnapped = snap && ! e.mods.isShiftDown();       // hold Shift for free placement
    float x = juce::jlimit (lo, juce::jmax (lo, hi), n.x);
    if (dragSnapped)
        x = snapX (n.x, lo, hi, x);

    processor.moveShapePoint (dragIndex, x, n.y);
    shape = processor.getShape();
    shapeVersion = processor.getShapeVersion();
    repaint();
}

void EnvelopeDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (curveIndex >= 0)
    {
        // Drag up/down: the segment bows (exponential or parabolic, per its law).
        const auto i = (size_t) curveIndex;
        const float rising = shape.y[i + 1] >= shape.y[i] ? 1.0f : -1.0f;
        const float scale = e.mods.isShiftDown() ? 600.0f : 150.0f;
        const float bend = juce::jlimit (-1.0f, 1.0f, curveStart - rising * (curveStartY - e.position.y) / scale);
        processor.setSegmentCurve (curveIndex, std::abs (bend) < 0.02f ? 0.0f : bend);
        shape = processor.getShape();
        shapeVersion = processor.getShapeVersion();
        repaint();
        return;
    }
    dragNode (e);
}

juce::Point<float> EnvelopeDisplay::segmentHandle (int segment) const
{
    const auto i = (size_t) segment;
    const float x = 0.5f * (shape.x[i] + shape.x[i + 1]);
    return toScreen (x, px::evaluateShape (shape, x, linear));
}

int EnvelopeDisplay::segmentHandleAt (juce::Point<float> s) const
{
    for (int k = 0; k < shape.count - 1; ++k)
        if (toScreen (shape.x[(size_t) k + 1], 0.0f).x - toScreen (shape.x[(size_t) k], 0.0f).x > 24.0f
            && segmentHandle (k).getDistanceSquaredFrom (s) < 8.0f * 8.0f)
            return k;
    return -1;
}

void EnvelopeDisplay::showSegmentMenu (int segment)
{
    const auto type = shape.curveType[(size_t) segment];
    const auto bend = shape.curve[(size_t) segment];
    juce::PopupMenu menu;
    menu.addSectionHeader ("Segment curve");
    menu.addItem (1, "Exponential", true, std::abs (bend) >= 1.0e-3f && type == 0);
    menu.addItem (2, "Parabolic", true, std::abs (bend) >= 1.0e-3f && type == 1);
    menu.addItem (3, "Automatic (smooth / straight)", true, std::abs (bend) < 1.0e-3f);
    juce::Component::SafePointer<EnvelopeDisplay> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                        [safe, segment, bend] (int result)
                        {
                            if (safe == nullptr || result <= 0)
                                return;
                            if (result == 3)
                                safe->processor.setSegmentCurve (segment, 0.0f);
                            else   // keep the amount the user dialled in, or start from a clear bow
                                safe->processor.setSegmentCurve (segment, std::abs (bend) >= 1.0e-3f ? bend : 0.5f, result - 1);
                            safe->refreshFromProcessor();
                            safe->repaint();
                        });
}

void EnvelopeDisplay::mouseUp (const juce::MouseEvent& e)
{
    curveIndex = -1;
    dragIndex = -1;
    hoverIndex = nodeAt (e.position);
    repaint();
}

void EnvelopeDisplay::showContextMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Load curve");
    for (int i = 0; i < px::presetNames().size(); ++i)
        menu.addItem (i + 1, px::presetNames()[i]);

    juce::Component::SafePointer<EnvelopeDisplay> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                        [safe] (int result)
                        {
                            if (safe != nullptr && result > 0)
                            {
                                safe->processor.applyPreset (result - 1);
                                safe->refreshFromProcessor();
                                safe->repaint();
                            }
                        });
}

//==============================================================================
PhaseXpertPanel::PhaseXpertPanel (PhaseXpertAudioProcessor& p)
    : processor (p), envelope (p)
{
    setOpaque (true);
    auto& vts = processor.getValueTreeState();

    const auto setupKnob = [this] (juce::Slider& s, const juce::String& name, const juce::String& tip)
    {
        s.setName (name);
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        s.setMouseDragSensitivity (220);
        s.setTooltip (tip);
        addAndMakeVisible (s);
    };
    setupKnob (delayKnob, "Delay", "Manual bass delay against the kick. Double-click to reset. Shift-drag for fine steps.");
    setupKnob (mixKnob, "Duck amount", "How much of the envelope is applied to the bass.");
    setupKnob (thresholdKnob, "Kick detect", "Sidechain level that counts as a kick hit for Adaptive and Learn.");
    delayKnob.setDoubleClickReturnValue (true, 0.0);
    mixKnob.setDoubleClickReturnValue (true, 1.0);
    setupKnob (smoothKnob, "Smooth", "Softens the ducking edges. Raise it if hard curves click on your bass.");
    thresholdKnob.setDoubleClickReturnValue (true, -40.0);
    smoothKnob.setDoubleClickReturnValue (true, 1.0);
    smoothAttachment = std::make_unique<SliderAttachment> (vts, px::id::smooth, smoothKnob);
    delayAttachment     = std::make_unique<SliderAttachment> (vts, px::id::delay, delayKnob);
    mixAttachment       = std::make_unique<SliderAttachment> (vts, px::id::mix, mixKnob);
    thresholdAttachment = std::make_unique<SliderAttachment> (vts, px::id::threshold, thresholdKnob);

    for (auto* b : { &adaptiveButton, &invertButton, &snapButton, &straightButton, &balanceButton, &symmetryButton, &cycleLockButton, &autoPolarityButton })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (*b);
    }
    adaptiveButton.setTooltip ("Re-aligns the bass to every kick in real time, ready before the kick is heard.");
    invertButton.setTooltip ("Flip bass polarity. Adaptive and Learn take this into account.");
    snapButton.setTooltip ("Nodes snap to the grid lines. Hold Shift while dragging to place freely.");
    straightButton.setTooltip ("Straight segments instead of smooth curves.");
    adaptiveAttachment = std::make_unique<ButtonAttachment> (vts, px::id::adaptive, adaptiveButton);
    invertAttachment   = std::make_unique<ButtonAttachment> (vts, px::id::invert, invertButton);
    snapAttachment     = std::make_unique<ButtonAttachment> (vts, px::id::snap, snapButton);
    straightAttachment = std::make_unique<ButtonAttachment> (vts, px::id::linear, straightButton);
    balanceAttachment  = std::make_unique<ButtonAttachment> (vts, px::id::balance, balanceButton);
    symmetryAttachment = std::make_unique<ButtonAttachment> (vts, px::id::symmetry, symmetryButton);
    cycleLockAttachment = std::make_unique<ButtonAttachment> (vts, px::id::cycleLock, cycleLockButton);
    autoPolarityAttachment = std::make_unique<ButtonAttachment> (vts, px::id::autoPolarity, autoPolarityButton);
    autoPolarityButton.setTooltip ("Auto polarity (Adaptive): a note may be inverted when that lines it up with the kick "
                                   "better than moving it in time. Switched under the duck, with the delay crossfade.");
    cycleLockButton.setTooltip ("Keeps the bass cycles on the kick cycles in real time while the kick tail and the bass "
                                "overlap. Notes different from the kick bend slightly during the overlap only "
                                "(Cycle Lock Amount, host parameter: 50% by default), then glide back.");
    symmetryButton.setTooltip ("Evens out the waveform: each half-cycle that is bigger than its opposite neighbours is "
                               "compressed down to them, following the note's natural decay. The smaller side is never touched.");
    balanceButton.setTooltip ("Keeps L and R of the bass at the same loudness in real time, without touching timing or phase. "
                              "Total level is preserved; holds still in silence.");

    learnButton.getProperties().set ("led", false);
    learnButton.setTooltip ("Listens to the next 8 kicks and sets Delay to the median best match.");
    learnButton.onClick = [this] { processor.startLearn(); };
    addAndMakeVisible (learnButton);

    resetButton.setTooltip ("Delay back to 0 ms (manual and adaptive).");
    resetButton.onClick = [this]
    {
        setParameter (px::id::delay, 0.0f);
        processor.requestAlignReset();
    };
    addAndMakeVisible (resetButton);

    stereoButton.setTooltip ("One-shot fix: measures L/R level, timing and polarity from recent audio and corrects them. Click again to switch off; switch on again to re-measure.");
    stereoButton.onClick = [this] { stereoButtonClicked(); };
    addAndMakeVisible (stereoButton);

    for (int i = 0; i < (int) cycleChips.size(); ++i)
    {
        auto& chip = cycleChips[(size_t) i];
        chip.setButtonText (px::divisionNames()[i]);
        chip.setTooltip ("Envelope cycle: " + px::divisionNames()[i]);
        chip.onClick = [this, i] { setParameter (px::id::division, (float) i); };
        addAndMakeVisible (chip);
    }

    for (int i = 0; i < px::presetNames().size(); ++i)
    {
        auto tile = std::make_unique<PresetTile> (i);
        tile->onClick = [this, i] { processor.applyPreset (i); envelope.refreshFromProcessor(); envelope.repaint(); };
        addAndMakeVisible (*tile);
        presetTiles.push_back (std::move (tile));
    }

    gridBox.addItemList (px::gridNames(), 1);
    gridBox.setTooltip ("Grid resolution for drawing and snapping");
    addAndMakeVisible (gridBox);
    gridAttachment = std::make_unique<ComboBoxAttachment> (vts, px::id::grid, gridBox);

    tempoLabel.setFont (monoFont (13.0f));
    tempoLabel.setColour (juce::Label::textColourId, colours::muted);
    tempoLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (tempoLabel);

    addAndMakeVisible (envelope);
    addAndMakeVisible (alignLcd);
    addAndMakeVisible (stereoLcd);
    addAndMakeVisible (kickMeter);
    addAndMakeVisible (outMeter);

    setSize (designWidth, designHeight);
    timerCallback();
    startTimerHz (30);
}

PhaseXpertPanel::~PhaseXpertPanel()
{
    stopTimer();
}

void PhaseXpertPanel::setParameter (const char* id, float plainValue)
{
    if (auto* param = processor.getValueTreeState().getParameter (id))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
        param->endChangeGesture();
    }
}

void PhaseXpertPanel::stereoButtonClicked()
{
    const bool turnOn = processor.getValueTreeState().getRawParameterValue (px::id::stereoAlign)->load() < 0.5f;
    setParameter (px::id::stereoAlign, turnOn ? 1.0f : 0.0f);
    processor.resetStereoAlignment();
    if (turnOn)
        processor.alignStereoChannels();
    timerCallback();
}

void PhaseXpertPanel::resized()
{
    tempoLabel.setBounds (300, 20, 260, 24);
    kickMeter.setBounds (568, 16, 286, 32);
    outMeter.setBounds (878, 16, 286, 32);

    // Left: alignment
    delayKnob.setBounds (34, 110, 200, 190);
    adaptiveButton.setBounds (32, 312, 146, 44);
    autoPolarityButton.setBounds (182, 312, 54, 44);
    learnButton.setBounds (32, 362, 204, 44);
    invertButton.setBounds (32, 412, 99, 44);
    resetButton.setBounds (137, 412, 99, 44);
    alignLcd.setBounds (32, 468, 204, 200);

    // Centre: envelope
    for (int i = 0; i < (int) cycleChips.size(); ++i)
        cycleChips[(size_t) i].setBounds (278 + i * 57, 106, 55, 38);
    gridBox.setBounds (628, 108, 86, 34);
    snapButton.setBounds (720, 106, 86, 38);
    straightButton.setBounds (810, 106, 92, 38);
    envelope.setBounds (280, 154, 620, 382);
    const int gap = 8, count = (int) presetTiles.size();
    const int w = (620 - gap * (count - 1)) / count;
    for (int i = 0; i < count; ++i)
        presetTiles[(size_t) i]->setBounds (280 + i * (w + gap), 568, w, 84);

    // Right: sidechain & stereo
    mixKnob.setBounds (946, 104, 200, 168);
    thresholdKnob.setBounds (936, 280, 112, 150);
    smoothKnob.setBounds (1044, 280, 112, 150);
    balanceButton.setBounds (944, 436, 204, 38);
    stereoButton.setBounds (944, 478, 204, 38);
    symmetryButton.setBounds (944, 520, 100, 38);
    cycleLockButton.setBounds (1048, 520, 100, 38);
    stereoLcd.setBounds (944, 564, 204, 104);
}

void PhaseXpertPanel::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);

    // Header.
    g.setColour (colours::panel);
    g.fillRect (0, 0, designWidth, 64);
    g.setColour (colours::stroke);
    g.drawHorizontalLine (64, 0.0f, (float) designWidth);

    // Mark: white kick wave locking into a neon bass wave.
    {
        const juce::Point<float> c (40.0f, 32.0f);
        g.setColour (colours::raised);
        g.fillRoundedRectangle (c.x - 20.0f, c.y - 20.0f, 40.0f, 40.0f, 10.0f);
        for (int w = 0; w < 2; ++w)
        {
            juce::Path wave;
            for (int i = 0; i <= 40; ++i)
            {
                const float t = (float) i / 40.0f;
                const float x = c.x - 13.0f + t * 26.0f;
                const float y = c.y - std::sin (t * juce::MathConstants<float>::twoPi * 1.5f + (w == 0 ? 0.0f : 0.4f))
                                      * 9.0f * (1.0f - 0.5f * t);
                if (i == 0) wave.startNewSubPath (x, y); else wave.lineTo (x, y);
            }
            g.setColour (w == 0 ? colours::text.withAlpha (0.7f) : colours::accent);
            g.strokePath (wave, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    g.setColour (colours::text);
    const auto titleFont = juce::Font (juce::FontOptions (26.0f, juce::Font::bold)).withExtraKerningFactor (-0.01f);
    g.setFont (titleFont);
    g.drawText ("PhaseXpert", 72, 14, 200, 36, juce::Justification::centredLeft, false);
    // Version right after the title, measured with the font actually in use.
    const auto titleWidth = juce::GlyphArrangement::getStringWidth (titleFont, "PhaseXpert");
    g.setColour (colours::accent);
    g.setFont (monoFont (13.0f));
    g.drawText (juce::String ("v") + JucePlugin_VersionString,
                juce::roundToInt (72.0f + titleWidth + 8.0f), 16, 60, 36, juce::Justification::centredLeft, false);

    // Panels.
    const auto panelBox = [&g] (juce::Rectangle<float> r, const juce::String& title)
    {
        g.setColour (colours::panel);
        g.fillRoundedRectangle (r, 14.0f);
        g.setColour (colours::stroke.withAlpha (0.8f));
        g.drawRoundedRectangle (r.reduced (0.5f), 14.0f, 1.0f);
        if (title.isNotEmpty())
        {
            g.setColour (colours::muted);
            g.setFont (PhaseXpertLookAndFeel::uiFont (11.5f));
            g.drawText (title, juce::Rectangle<float> (r.getX() + 18.0f, r.getY() + 12.0f, r.getWidth() - 36.0f, 16.0f),
                        juce::Justification::centredLeft, false);
        }
    };
    panelBox ({ 16.0f, 78.0f, 236.0f, 606.0f }, "ALIGNMENT");
    panelBox ({ 264.0f, 78.0f, 652.0f, 606.0f }, {});
    panelBox ({ 928.0f, 78.0f, 236.0f, 606.0f }, "SIDECHAIN  /  STEREO");

    g.setColour (colours::muted);
    g.setFont (PhaseXpertLookAndFeel::uiFont (11.5f));
    g.drawText ("CYCLE", 282, 88, 120, 16, juce::Justification::centredLeft, false);
    g.drawText ("GRID", 630, 88, 80, 16, juce::Justification::centredLeft, false);
    g.drawText ("SHAPE PRESETS", 282, 546, 200, 16, juce::Justification::centredLeft, false);

    g.setColour (colours::muted.withAlpha (0.75f));
    g.setFont (PhaseXpertLookAndFeel::uiFont (10.5f, false));
    g.drawText ("Drag nodes  /  double-click to add or remove  /  drag a diamond to bend  /  Shift = no snap",
                280, 660, 620, 16, juce::Justification::centred, false);
}

void PhaseXpertPanel::timerCallback()
{
    envelope.refreshFromProcessor();
    envelope.repaint();
    kickMeter.pushPeak (processor.takeKickPeak());
    outMeter.pushPeak (processor.takeOutputPeak());

    const auto now = juce::Time::getMillisecondCounter();
    auto& vts = processor.getValueTreeState();
    const bool adaptive = vts.getRawParameterValue (px::id::adaptive)->load() > 0.5f;
    delayKnob.setAlpha (adaptive ? 0.45f : 1.0f);   // manual delay is overridden while Adaptive runs

    // ---- cycle chips & preset tiles reflect the current state
    const int division = (int) vts.getRawParameterValue (px::id::division)->load();
    for (int i = 0; i < (int) cycleChips.size(); ++i)
        cycleChips[(size_t) i].setToggleState (i == division, juce::dontSendNotification);

    const auto current = processor.getShape();
    for (int i = 0; i < (int) presetTiles.size(); ++i)
    {
        const auto preset = px::makePreset (i);
        bool same = preset.count == current.count;
        for (int k = 0; same && k < preset.count; ++k)
            same = std::abs (preset.x[(size_t) k] - current.x[(size_t) k]) < 1.0e-4f
                && std::abs (preset.y[(size_t) k] - current.y[(size_t) k]) < 1.0e-4f;
        presetTiles[(size_t) i]->setActive (same);
    }

    // ---- learn
    float learnedMs = 0.0f;
    if (processor.takeLearnResult (learnedMs))
    {
        setParameter (px::id::delay, learnedMs);
        learnMessage = "set " + juce::String (learnedMs, 2) + " ms";
        learnMessageTime = now;
    }
    const int learnState = processor.getLearnState();
    const bool learnLit = learnState == 1 && ((now / 220) % 2 == 0);
    if ((bool) learnButton.getProperties()["led"] != learnLit)
    {
        learnButton.getProperties().set ("led", learnLit);
        learnButton.repaint();
    }

    // ---- kick activity
    const int hits = processor.getKickHitCount();
    if (hits != lastHitCount)
    {
        lastHitCount = hits;
        lastHitTime = now;
    }
    const bool kickFlash = now - lastHitTime < 120;
    const bool hasSidechain = processor.getSidechainChannels() > 0;

    juce::String learnText = "idle";
    if (learnState == 1)
        learnText = juce::String (processor.getLearnProgress()) + "/" + juce::String (PhaseXpertAudioProcessor::learnHits);
    else if (learnMessage.isNotEmpty() && now - learnMessageTime < 4000)
        learnText = learnMessage;

    const float confidence = processor.getMatchConfidence();
    alignLcd.setRows ({
        { "Mode",  adaptive ? "adaptive" : "manual", adaptive ? 1 : 0, false },
        { "Delay", juce::String (processor.getAppliedDelayMs(), 2) + " ms", -1, true },
        { "Match", confidence > 0.0f ? juce::String (juce::roundToInt (confidence * 100.0f)) + " %" : "--", -1, false },
        { "Kick",  hasSidechain ? (kickFlash ? "hit" : "waiting") : "no sidechain", hasSidechain ? (kickFlash ? 1 : 0) : 0, false },
        { "Learn", learnText, -1, false }
    });

    // ---- header
    const bool synced = processor.isHostSynced();
    const auto tempoText = juce::String (processor.getCurrentBpm(), 1) + " BPM   "
                         + (synced ? "SYNC" : "FREE") + "   LAT " + juce::String (processor.getLatencyMs(), 1) + " ms";
    if (tempoLabel.getText() != tempoText)
    {
        tempoLabel.setText (tempoText, juce::dontSendNotification);
        tempoLabel.setColour (juce::Label::textColourId, synced ? colours::text : colours::muted);
    }

    // ---- stereo
    const bool stereoOn = vts.getRawParameterValue (px::id::stereoAlign)->load() > 0.5f;
    float inL = -120.0f, inR = -120.0f, trimL = 0.0f, trimR = 0.0f, delayL = 0.0f, delayR = 0.0f;
    int channels = 0;
    processor.getStereoAlignReadout (inL, inR, trimL, trimR, delayL, delayR, channels);
    if (stereoOn && ! processor.isStereoCalibrationReady() && channels >= 2 && inL > -90.0f && inR > -90.0f)
        processor.alignStereoChannels();

    stereoButton.setToggleState (stereoOn, juce::dontSendNotification);
    const juce::String stereoText = stereoOn ? (processor.isStereoCalibrationReady() ? "STEREO FIX ON" : "LISTENING...")
                                             : "STEREO FIX";
    if (stereoButton.getButtonText() != stereoText)
        stereoButton.setButtonText (stereoText);

    if (channels < 2)
        stereoLcd.setRows ({ { "Input", "mono", -1, false }, { "Stereo", "n/a", -1, false } });
    else if (inL < -90.0f && inR < -90.0f)
        stereoLcd.setRows ({ { "Input", "silent", -1, false }, { "Play audio", "", -1, false } });
    else
    {
        float outL = -120.0f, outR = -120.0f, gainL = 0.0f, gainR = 0.0f;
        processor.getBalanceReadout (outL, outR, gainL, gainR);
        const bool balanceOn = vts.getRawParameterValue (px::id::balance)->load() > 0.5f;
        const auto signedDb = [] (float v) { return (v >= 0.0f ? "+" : "") + juce::String (v, 1); };
        const float diffIn = inL - inR, diffOut = outL - outR;
        float symIn = 0.0f, symOut = 0.0f, symReduction = 0.0f;
        processor.getSymmetryReadout (symIn, symOut, symReduction);
        const bool symOn = vts.getRawParameterValue (px::id::symmetry)->load() > 0.5f;
        const auto pct = [] (float v) { return (v >= 0.0f ? "+" : "") + juce::String (juce::roundToInt (v * 100.0f)) + "%"; };
        juce::ignoreUnused (gainL, gainR, trimL, trimR, delayL, delayR);
        stereoLcd.setRows ({
            { "L-R in",   signedDb (diffIn) + " dB", -1, false },
            { "L-R out",  signedDb (diffOut) + " dB", balanceOn ? (std::abs (diffOut) < 0.5f ? 1 : 0) : -1, balanceOn },
            { "Sym +/-",  pct (symIn) + " > " + pct (symOut), symOn ? (std::abs (symOut) < 0.05f ? 1 : 0) : -1, symOn },
            { "Peak cut", symOn ? juce::String (symReduction, 1) + " dB" : "off", -1, false }
        });
    }
}

//==============================================================================
PhaseXpertAudioProcessorEditor::PhaseXpertAudioProcessorEditor (PhaseXpertAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), panel (p)
{
    const auto scale = juce::jlimit (0.6f, 1.6f, processor.getEditorScale());   // read before any resize
    panel.setLookAndFeel (&lookAndFeel);
    addAndMakeVisible (panel);

    constexpr auto w = PhaseXpertPanel::designWidth, h = PhaseXpertPanel::designHeight;
    setResizable (true, true);
    setResizeLimits (juce::roundToInt (w * 0.6), juce::roundToInt (h * 0.6), juce::roundToInt (w * 1.6), juce::roundToInt (h * 1.6));
    if (auto* sizeConstrainer = getConstrainer())
        sizeConstrainer->setFixedAspectRatio ((double) w / (double) h);

    setSize (juce::roundToInt (w * scale), juce::roundToInt (h * scale));
}

PhaseXpertAudioProcessorEditor::~PhaseXpertAudioProcessorEditor()
{
    panel.setLookAndFeel (nullptr);
}

void PhaseXpertAudioProcessorEditor::resized()
{
    const auto scale = (float) getWidth() / (float) PhaseXpertPanel::designWidth;
    panel.setTransform (juce::AffineTransform::scale (scale));
    panel.setBounds (0, 0, PhaseXpertPanel::designWidth, PhaseXpertPanel::designHeight);
    processor.setEditorScale (scale);
}
