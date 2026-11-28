#include "PluginEditor.h"
#include "BinaryData.h"

using namespace juce;

namespace
{
    constexpr int W = 640, H = 560;
    constexpr float fps = 30.0f;
    const Colour ink   { 0xff1d5f78 };   // deep teal text
    const Colour mint  { 0xff6fe3c8 };
    const Colour aqua  { 0xff58c7f0 };
    const Point<float> mouthFrac { 0.23f, 0.47f };   // where the fish's mouth sits in the artwork
    const Point<float> fishCentre { 320.0f, 266.0f };
    constexpr float fishW = 360.0f;

    float lerp (float a, float b, float k) { return a + (b - a) * k; }
}

//==============================================================================
PufferLookAndFeel::PufferLookAndFeel()
{
    round = Typeface::createSystemTypefaceFor (BinaryData::pufferround_ttf, BinaryData::pufferround_ttfSize);
}

Font PufferLookAndFeel::font (float size) const { return Font (FontOptions (round).withHeight (size)); }

void PufferLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h,
                                          float pos, float startAngle, float endAngle, Slider& s)
{
    const auto area = Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float r = jmin (area.getWidth(), area.getHeight()) * 0.5f;
    const auto c = area.getCentre();
    const Colour accent = s.getName() == "high" ? aqua : mint;
    const float ang = startAngle + pos * (endAngle - startAngle);

    // value ring
    Path track, value;
    track.addCentredArc (c.x, c.y, r - 3.0f, r - 3.0f, 0.0f, startAngle, endAngle, true);
    value.addCentredArc (c.x, c.y, r - 3.0f, r - 3.0f, 0.0f, startAngle, ang, true);
    g.setColour (Colours::white.withAlpha (0.55f));
    g.strokePath (track, PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (accent);
    g.strokePath (value, PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded));

    // glossy candy body
    const float br = r * 0.74f;
    auto body = Rectangle<float> (br * 2.0f, br * 2.0f).withCentre (c);
    g.setColour (Colours::black.withAlpha (0.12f));
    g.fillEllipse (body.translated (0.0f, 4.0f));
    g.setGradientFill (ColourGradient (Colours::white, c.x, body.getY(), accent.interpolatedWith (Colours::white, 0.35f),
                                       c.x, body.getBottom(), false));
    g.fillEllipse (body);
    g.setColour (accent.darker (0.2f).withAlpha (0.8f));
    g.drawEllipse (body, 2.0f);
    g.setColour (Colours::white.withAlpha (0.9f));
    g.fillEllipse (Rectangle<float> (br * 0.9f, br * 0.45f).withCentre ({ c.x - br * 0.18f, c.y - br * 0.5f }));

    // pointer dot
    const auto p = c.getPointOnCircumference (br * 0.62f, ang);
    g.setColour (ink);
    g.fillEllipse (Rectangle<float> (br * 0.24f, br * 0.24f).withCentre (p));
}

void PufferLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool hover, bool)
{
    const bool on = b.getToggleState();
    auto area = b.getLocalBounds().toFloat().reduced (2.0f);

    if (b.getName() == "link")
    {
        // two chain links: joined when ON, apart when OFF
        auto c = area.getCentre();
        const float gap = on ? 5.0f : 11.0f;
        g.setColour ((on ? aqua : Colours::white).withAlpha (hover ? 1.0f : 0.9f));
        Path link1, link2;
        link1.addRoundedRectangle (Rectangle<float> (22.0f, 12.0f).withCentre (c.translated (-gap, 0.0f)), 6.0f);
        link2.addRoundedRectangle (Rectangle<float> (22.0f, 12.0f).withCentre (c.translated ( gap, 0.0f)), 6.0f);
        g.strokePath (link1, PathStrokeType (3.2f));
        g.strokePath (link2, PathStrokeType (3.2f));
        return;
    }

    // ether pill
    auto pill = area;
    g.setColour (on ? Colours::white : Colours::white.withAlpha (0.35f));
    g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);
    g.setColour (on ? aqua : Colours::white.withAlpha (0.8f));
    g.drawRoundedRectangle (pill, pill.getHeight() * 0.5f, 2.0f);
    g.setColour (on ? ink : Colours::white);
    g.setFont (font (b.getButtonText().length() > 3 ? 15.0f : 17.0f));
    g.drawText (b.getButtonText(), pill, Justification::centred);
}

//==============================================================================
PufferEditor::PufferEditor (PufferProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    auto img = [] (const char* data, int size) { return ImageCache::getFromMemory (data, size); };
    solidOpen   = img (BinaryData::fish_solid_open_png,   BinaryData::fish_solid_open_pngSize);
    solidSquint = img (BinaryData::fish_solid_squint_png, BinaryData::fish_solid_squint_pngSize);
    glassOpen   = img (BinaryData::fish_glass_open_png,   BinaryData::fish_glass_open_pngSize);
    glassSquint = img (BinaryData::fish_glass_squint_png, BinaryData::fish_glass_squint_pngSize);
    logo        = img (BinaryData::logo_png,              BinaryData::logo_pngSize);

    for (auto* k : { &midKnob, &highKnob })
    {
        k->setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        k->setMouseDragSensitivity (220);
        addAndMakeVisible (*k);
    }
    midKnob.setName ("mid");
    highKnob.setName ("high");
    midAttach  = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "mid",  midKnob);
    highAttach = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "high", highKnob);
    lastMid = midKnob.getValue();
    lastHigh = highKnob.getValue();

    // LINK: move one knob, the other follows by the same amount
    midKnob.onValueChange  = [this] { linkedMove (midKnob,  highKnob, lastMid);  lastHigh = highKnob.getValue(); };
    highKnob.onValueChange = [this] { linkedMove (highKnob, midKnob,  lastHigh); lastMid  = midKnob.getValue(); };

    etherButton.setName ("ether");
    etherButton.setButtonText (String (CharPointer_UTF8 ("\xe7\xa9\xba\xe9\x9d\x88")));                          // 空靈
    deessButton.setName ("deess");
    deessButton.setButtonText (String (CharPointer_UTF8 ("\xe5\x94\x87\xe9\xbd\x92\xe8\x81\xb2\xe6\xb6\x88\xe9\x99\xa4"))); // 唇齒聲消除
    linkButton.setName ("link");
    addAndMakeVisible (etherButton);
    addAndMakeVisible (deessButton);
    addAndMakeVisible (linkButton);
    deessAttach = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "deess", deessButton);
    etherAttach = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "ether", etherButton);
    linkAttach  = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "link",  linkButton);

    // static background, drawn once
    background = Image (Image::RGB, W * 2, H * 2, true);
    {
        Graphics bg (background);
        bg.addTransform (AffineTransform::scale (2.0f));
        bg.setGradientFill (ColourGradient (Colour (0xffe4fdff), 0.0f, 0.0f, Colour (0xff3fb6d3), 0.0f, (float) H, false));
        bg.fillAll();
        Random r (7);
        for (int i = 0; i < 9; ++i)   // soft light patches
        {
            const Point<float> c { r.nextFloat() * W, r.nextFloat() * H * 0.7f };
            const float rad = 80.0f + r.nextFloat() * 160.0f;
            bg.setGradientFill (ColourGradient (Colours::white.withAlpha (0.18f), c, Colours::transparentWhite, c.translated (rad, 0.0f), true));
            bg.fillEllipse (Rectangle<float> (rad * 2.0f, rad * 2.0f).withCentre (c));
        }
        // sandy glow at the bottom
        bg.setGradientFill (ColourGradient (Colours::transparentWhite, 0.0f, H * 0.72f, Colour (0xff2a8fb0).withAlpha (0.55f), 0.0f, (float) H, false));
        bg.fillRect (0, 0, W, H);
    }
    fishLayer   = Image (Image::ARGB, (int) (fishW * 2.0f), (int) (fishW * 2.0f * solidOpen.getHeight() / solidOpen.getWidth()), true);
    squintLayer = Image (Image::ARGB, fishLayer.getWidth(), fishLayer.getHeight(), true);

    Random r (11);
    for (int i = 0; i < 22; ++i)
        motes.push_back ({ { fishCentre.x + (r.nextFloat() - 0.5f) * 460.0f, fishCentre.y + (r.nextFloat() - 0.5f) * 300.0f },
                           r.nextFloat() * MathConstants<float>::twoPi, 2.0f + r.nextFloat() * 4.0f });

    setSize (W, H);
    startTimerHz ((int) fps);
}

PufferEditor::~PufferEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void PufferEditor::resized()
{
    midKnob.setBounds  (Rectangle<int> (104, 104).withCentre ({ 128, 470 }));
    highKnob.setBounds (Rectangle<int> (104, 104).withCentre ({ 512, 470 }));
    etherButton.setBounds (Rectangle<int> (124, 32).withCentre ({ 320, 418 }));
    deessButton.setBounds (Rectangle<int> (124, 32).withCentre ({ 320, 468 }));
    linkButton.setBounds  (Rectangle<int> (70, 26).withCentre ({ 320, 516 }));
}

void PufferEditor::linkedMove (Slider& moved, Slider& other, double& lastMoved)
{
    const double now = moved.getValue();
    const double delta = now - lastMoved;
    lastMoved = now;
    // only follow real user gestures, never host automation
    if (linking || ! linkButton.getToggleState() || ! moved.isMouseOverOrDragging() || std::abs (delta) < 1.0e-9) return;
    linking = true;
    other.setValue (jlimit (other.getMinimum(), other.getMaximum(), other.getValue() + delta), sendNotificationSync);
    linking = false;
}

//==============================================================================
void PufferEditor::timerCallback()
{
    const float dt = 1.0f / fps;
    t += dt;

    vMid   = lerp (vMid,   (float) proc.apvts.getParameter ("mid")->getValue(), 0.2f);
    vHigh  = lerp (vHigh,  (float) proc.apvts.getParameter ("high")->getValue(), 0.2f);
    vEther = lerp (vEther, proc.apvts.getParameter ("ether")->getValue(), 0.08f);
    vLevel = lerp (vLevel, jmin (1.0f, proc.inputLevel.load() * 2.0f), 0.35f);

    // blink every few seconds; squint when the sibilance guard works
    blinkTimer -= dt;
    if (blinkTimer <= 0.0f) { blink = 1.0f; blinkTimer = 2.5f + rng.nextFloat() * 4.0f; }
    blink = jmax (0.0f, blink - dt * 7.0f);
    const float sq = jmax (blink > 0.0f ? 1.0f : 0.0f, jmin (1.0f, proc.sibilance.load() * 1.6f));
    vSquint = lerp (vSquint, sq, sq > vSquint ? 0.6f : 0.25f);

    // 氣泡: more bubbles with MID AIR, extra bursts when the voice is loud
    const float rate = vMid * vMid * (2.2f + 6.0f * vLevel);
    int count = (int) rate;
    if (rng.nextFloat() < rate - (float) count) ++count;
    const auto mouth = fishCentre + Point<float> ((mouthFrac.x - 0.5f) * fishW - 28.0f, (mouthFrac.y - 0.5f) * fishW * 0.7375f);
    for (int i = 0; i < count; ++i)
    {
        Bubble b;
        const bool fromMouth = rng.nextFloat() < 0.55f;
        b.pos = fromMouth ? mouth + Point<float> ((rng.nextFloat() - 0.5f) * 20.0f, (rng.nextFloat() - 0.5f) * 14.0f)
                          : Point<float> (rng.nextFloat() * W, H + 10.0f);
        b.r = fromMouth ? 3.0f + rng.nextFloat() * 9.0f : 4.0f + rng.nextFloat() * 14.0f;
        b.speed = 40.0f + rng.nextFloat() * 70.0f + (20.0f - b.r) * 2.0f;
        b.phase = rng.nextFloat() * MathConstants<float>::twoPi;
        b.wobble = 4.0f + rng.nextFloat() * 10.0f;
        b.drift = fromMouth ? -(18.0f + rng.nextFloat() * 30.0f) : 0.0f;   // mouth bubbles float off to the left
        b.life = 0.0f;
        b.front = rng.nextFloat() < 0.4f;
        bubbles.push_back (b);
    }
    for (auto& b : bubbles)
    {
        b.pos.y -= b.speed * dt;
        b.life += dt;
        b.pos.x += (std::sin (b.phase + t * 2.2f) * b.wobble + b.drift) * dt;
    }
    bubbles.erase (std::remove_if (bubbles.begin(), bubbles.end(), [] (const Bubble& b) { return b.pos.y < -30.0f; }), bubbles.end());
    if (bubbles.size() > 350) bubbles.erase (bubbles.begin(), bubbles.begin() + (long) (bubbles.size() - 350));

    for (auto& m : motes) m.phase += dt * 1.3f;
    repaint();
}

//==============================================================================
void PufferEditor::drawBubble (Graphics& g, Point<float> c, float r, float alpha)
{
    auto e = Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c);
    g.setColour (Colours::white.withAlpha (0.10f * alpha));
    g.fillEllipse (e);
    g.setColour (Colours::white.withAlpha (0.75f * alpha));
    g.drawEllipse (e, jmax (1.0f, r * 0.12f));
    g.setColour (Colours::white.withAlpha (0.9f * alpha));
    g.fillEllipse (Rectangle<float> (r * 0.55f, r * 0.38f).withCentre (c.translated (-r * 0.35f, -r * 0.42f)));
}

void PufferEditor::paint (Graphics& g)
{
    g.setImageResamplingQuality (Graphics::mediumResamplingQuality);
    g.setOpacity (1.0f);
    g.drawImage (background, getLocalBounds().toFloat());

    // 空靈: light rays from the surface, a soft halo and twinkling motes
    if (vEther > 0.01f)
    {
        for (int i = 0; i < 5; ++i)
        {
            const float x = 90.0f + 120.0f * (float) i + std::sin (t * 0.4f + (float) i) * 18.0f;
            Path ray;
            ray.startNewSubPath (x - 18.0f, -10.0f);
            ray.lineTo (x + 18.0f, -10.0f);
            ray.lineTo (x + 90.0f, (float) H * 0.8f);
            ray.lineTo (x + 10.0f, (float) H * 0.8f);
            ray.closeSubPath();
            g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.22f * vEther * (0.7f + 0.3f * std::sin (t + (float) i))), x, 0.0f,
                                               Colours::transparentWhite, x + 50.0f, H * 0.8f, false));
            g.fillPath (ray);
        }
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.55f * vEther), fishCentre,
                                           Colour (0x0058c7f0), fishCentre.translated (230.0f, 0.0f), true));
        g.fillEllipse (Rectangle<float> (460.0f, 460.0f).withCentre (fishCentre));
    }

    // bubbles behind the fish
    for (const auto& b : bubbles)
        if (! b.front) drawBubble (g, b.pos, b.r, jmin (1.0f, b.life * 3.0f));

    // fish: solid -> glass (氧氣), open -> squint (guard / blink); breathing and bobbing
    {
        const auto fb = fishLayer.getBounds().toFloat();
        fishLayer.clear (fishLayer.getBounds());
        squintLayer.clear (squintLayer.getBounds());
        {
            Graphics fg (fishLayer);                       // eyes open: solid -> glass
            fg.setOpacity (1.0f);  fg.drawImage (solidOpen, fb);
            fg.setOpacity (vHigh); fg.drawImage (glassOpen, fb);
        }
        if (vSquint > 0.01f)
        {
            {
                Graphics sg (squintLayer);                 // eyes shut: solid -> glass
                sg.setOpacity (1.0f);  sg.drawImage (solidSquint, fb);
                sg.setOpacity (vHigh); sg.drawImage (glassSquint, fb);
            }
            Graphics fg (fishLayer);                       // squint fully replaces the open face
            fg.setOpacity (vSquint); fg.drawImage (squintLayer, fb);
        }
        const float breathe = 1.0f + 0.025f * std::sin (t * 1.7f);
        const float fw = fishW * breathe, fh = fw * (float) fishLayer.getHeight() / (float) fishLayer.getWidth();
        const auto c = fishCentre.translated (std::sin (t * 0.5f) * 6.0f, std::sin (t * 1.1f) * 8.0f);
        const auto xf = AffineTransform::scale (fw / (float) fishLayer.getWidth(), fh / (float) fishLayer.getHeight())
                            .translated (-fw * 0.5f, -fh * 0.5f)
                            .rotated (std::sin (t * 0.7f) * 0.04f)
                            .translated (c);
        g.setOpacity (1.0f - 0.55f * vHigh);   // 氧氣: the fish turns see-through
        g.drawImageTransformed (fishLayer, xf);
        g.setOpacity (1.0f);
    }

    // bubbles in front
    for (const auto& b : bubbles)
        if (b.front) drawBubble (g, b.pos, b.r, jmin (1.0f, b.life * 3.0f));

    if (vEther > 0.01f)
        for (const auto& m : motes)
        {
            const float a = vEther * (0.5f + 0.5f * std::sin (m.phase));
            const auto p = m.pos.translated (std::sin (m.phase * 0.5f) * 8.0f, -std::fmod (m.phase * 6.0f, 40.0f));
            g.setColour (Colours::white.withAlpha (a));
            g.fillEllipse (Rectangle<float> (m.size, m.size).withCentre (p));
            g.setColour (Colours::white.withAlpha (a * 0.6f));
            g.drawLine (p.x - m.size * 1.6f, p.y, p.x + m.size * 1.6f, p.y, 1.0f);
            g.drawLine (p.x, p.y - m.size * 1.6f, p.x, p.y + m.size * 1.6f, 1.0f);
        }

    // logo
    const float lw = 330.0f, lh = lw * (float) logo.getHeight() / (float) logo.getWidth();
    g.setOpacity (1.0f);
    g.drawImage (logo, Rectangle<float> (lw, lh).withCentre ({ W * 0.5f, 66.0f }));

    // knob labels (Chinese big, English small) + value while hovering
    auto label = [&] (Slider& s, const char* zh, const char* en)
    {
        auto area = Rectangle<int> (s.getX() - 30, s.getBottom() - 2, s.getWidth() + 60, 26);
        g.setFont (lnf.font (21.0f));
        g.setColour (Colours::white);
        const bool active = s.isMouseOverOrDragging();
        g.drawText (active ? String (roundToInt (s.getValue())) + "%" : String (CharPointer_UTF8 (zh)), area, Justification::centred);
        g.setFont (lnf.font (11.0f));
        g.setColour (Colours::white.withAlpha (0.85f));
        g.drawText (en, area.translated (0, 22).withHeight (14), Justification::centred);
    };
    label (midKnob,  "\xe6\xb0\xa3\xe6\xb3\xa1", "MID AIR");    // 氣泡
    label (highKnob, "\xe6\xb0\xa7\xe6\xb0\xa3", "HIGH AIR");   // 氧氣
    g.setFont (lnf.font (11.0f));
    g.setColour (Colours::white.withAlpha (0.85f));
    g.drawText ("ETHER", etherButton.getBounds().withY (etherButton.getBottom() + 1).withHeight (14).expanded (20, 0), Justification::centred);
    g.drawText ("DE-ESS", deessButton.getBounds().withY (deessButton.getBottom() + 1).withHeight (14).expanded (20, 0), Justification::centred);
    g.drawText ("LINK",  linkButton.getBounds().withY (linkButton.getBottom() - 4).withHeight (14).expanded (20, 0), Justification::centred);
}
