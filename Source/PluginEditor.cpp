#include "PluginEditor.h"
#include "BinaryData.h"

using namespace drp;

// ======================= font =======================
static juce::Typeface::Ptr pixelFace()
{
    static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::PressStart2PRegular_ttf, BinaryData::PressStart2PRegular_ttfSize);
    return t;
}
static juce::Typeface::Ptr vtFace()
{
    static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::VT323Regular_ttf, BinaryData::VT323Regular_ttfSize);
    return t;
}
juce::Font RetroFonts::pixel (float h) { return juce::Font (juce::FontOptions (pixelFace()).withHeight (h)); }
juce::Font RetroFonts::vt (float h)    { return juce::Font (juce::FontOptions (vtFace()).withHeight (h)); }

static void pixelText (juce::Graphics& g, const juce::String& t, juce::Rectangle<int> r, float size, juce::Colour c,
                       juce::Justification j = juce::Justification::centredLeft)
{
    g.setFont (RetroFonts::pixel (size)); g.setColour (c);
    g.drawText (t, r, j, false);
}

static juce::Colour groupColour (int voice)
{
    switch (voice)
    {
        case SNARE: case CLAP: return pal::yellow;
        case RIM: case CONGA_L: case CONGA_H: case BONGO: case SHAKER: return pal::green;
        case TOM_L: case TOM_M: case TOM_H: return pal::orange;
        case KICK: return pal::cream;
        case CRASH: case REVCRASH: return pal::red;
        default: return pal::aqua;
    }
}

// ======================= look and feel =======================
RetroLNF::RetroLNF() { setColour (juce::ResizableWindow::backgroundColourId, pal::body); }

void RetroLNF::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    float d = juce::jmin (r.getWidth(), r.getHeight());
    auto c = r.withSizeKeepingCentre (d, d);
    const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
    g.setColour (pal::edge);
    g.fillEllipse (c.translated (0, 3));
    juce::ColourGradient grad (juce::Colour (0xfffff3d6), c.getX() + d * 0.35f, c.getY() + d * 0.3f,
                               juce::Colour (0xff7a4a10), c.getRight(), c.getBottom(), true);
    grad.addColour (0.3, accent);
    grad.addColour (0.75, accent.darker (0.45f));
    g.setGradientFill (grad);
    g.fillEllipse (c);
    g.setColour (pal::edge);
    g.drawEllipse (c, 3.0f);
    float ang = start + (end - start) * pos;
    juce::Path notch;
    notch.addRectangle (-2.0f, -d * 0.5f + 3.0f, 4.0f, d * 0.3f);
    g.fillPath (notch, juce::AffineTransform::rotation (ang).translated (c.getCentreX(), c.getCentreY()));
    for (int i = 0; i <= 10; ++i)
    {
        float a = start + (end - start) * (float) i / 10.0f;
        g.setColour (a > ang + 0.001f ? pal::rim.brighter (0.4f) : pal::aqua.withAlpha (0.9f));
        float rr = d * 0.5f + 5.0f;
        g.fillRect (juce::Rectangle<float> (2.0f, 2.0f).withCentre ({ c.getCentreX() + std::sin (a) * rr, c.getCentreY() - std::cos (a) * rr }));
    }
}

// ======================= manopola =======================
Knob::Knob (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& l, juce::Colour c) : label (l), colour (c)
{
    param = s.getParameter (id);
    jassert (param != nullptr);
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (180);
    slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
    if (param != nullptr) slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
}

void Knob::resized() { slider.setBounds (getLocalBounds().removeFromTop (48).withSizeKeepingCentre (48, 48)); }

void Knob::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    r.removeFromTop (50);
    pixelText (g, label, r.removeFromTop (11), 7.0f, pal::cream, juce::Justification::centred);
    g.setFont (RetroFonts::vt (18.0f)); g.setColour (pal::aqua);
    g.drawText (param != nullptr ? param->getCurrentValueAsText() : juce::String(), r.removeFromTop (16), juce::Justification::centred, false);
}

// ======================= scelte a pixel =======================
PixelChoice::PixelChoice (juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::StringArray l, juce::Colour on)
    : labels (std::move (l)), onColour (on)
{
    param = s.getParameter (id);
    jassert (param != nullptr);
    att = std::make_unique<juce::ParameterAttachment> (*param, [this] (float val) { current = juce::roundToInt (val); repaint(); });
    att->sendInitialUpdate();
}

int PixelChoice::widthOf (int i) const { return cellW > 0 ? cellW : labels[i].length() * 7 + 14; }

int PixelChoice::preferredWidth() const
{
    int w = 0;
    for (int i = 0; i < labels.size(); ++i) w += widthOf (i);
    return w + (labels.size() - 1) * 3;
}

void PixelChoice::paint (juce::Graphics& g)
{
    int x = 0;
    for (int i = 0; i < labels.size(); ++i)
    {
        const int w = widthOf (i);
        juce::Rectangle<int> r (x, 0, w, getHeight());
        const bool on = labels.size() == 1 ? current == 1 : i == current;
        g.setColour (pal::edge); g.fillRect (r.translated (0, 2));
        g.setColour (on ? onColour : pal::panel);
        g.fillRect (r);
        g.setColour (on ? onColour.brighter (0.3f) : pal::rim.brighter (0.25f));
        g.drawRect (r, 2);
        pixelText (g, labels[i], r, 7.0f, on ? pal::bg : pal::tan, juce::Justification::centred);
        x += w + 3;
    }
}

void PixelChoice::mouseDown (const juce::MouseEvent& e)
{
    int x = 0;
    for (int i = 0; i < labels.size(); ++i)
    {
        const int w = widthOf (i);
        if (e.x >= x && e.x < x + w)
        {
            att->setValueAsCompleteGesture (labels.size() == 1 ? (current == 1 ? 0.0f : 1.0f) : (float) i);
            return;
        }
        x += w + 3;
    }
}

void PixelButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().reduced (1);
    auto face = r.withTrimmedBottom (4).translated (0, down ? 3 : 0);
    g.setColour (pal::edge); g.fillRect (r.withTrimmedTop (4));
    auto c = lit ? colour.brighter (0.2f) : (over ? colour.brighter (0.1f) : colour.darker (0.15f));
    g.setColour (c); g.fillRect (face);
    g.setColour (c.brighter (0.4f)); g.fillRect (face.withHeight (3));
    g.setColour (pal::edge); g.drawRect (face, 2);
    if (lit) { g.setColour (pal::cream); g.drawRect (face.reduced (3), 1); }
    pixelText (g, getButtonText(), face, fs, pal::bg, juce::Justification::centred);
}

void Section::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    g.setColour (pal::edge); g.fillRoundedRectangle (r.toFloat().translated (0, 3), 6.0f);
    g.setColour (pal::panel); g.fillRoundedRectangle (r.toFloat(), 6.0f);
    g.setColour (pal::rim); g.drawRoundedRectangle (r.toFloat().reduced (1.0f), 6.0f, 2.0f);
    if (title.isNotEmpty())
    {
        auto t = r.reduced (10, 6).removeFromTop (12);
        g.setColour (colour); g.fillRect (t.withWidth (6).withSizeKeepingCentre (6, 6).withX (t.getX()));
        pixelText (g, title, t.withTrimmedLeft (12), 8.0f, colour);
    }
}

// ======================= tipi di fill =======================
TypeGrid::TypeGrid (juce::AudioProcessorValueTreeState& s)
{
    att = std::make_unique<juce::ParameterAttachment> (*s.getParameter ("type"), [this] (float v) { current = juce::roundToInt (v); repaint(); });
    att->sendInitialUpdate();
}

juce::Rectangle<int> TypeGrid::cell (int i) const
{
    const int cols = 2, rowsN = 6, gap = 8;
    const int w = (getWidth() - gap) / cols, h = (getHeight() - gap * (rowsN - 1)) / rowsN;
    return { (i % cols) * (w + gap), (i / cols) * (h + gap), w, h };
}

void TypeGrid::paint (juce::Graphics& g)
{
    static const juce::Colour cols[NUM_FILL_TYPES] = { pal::yellow, pal::yellow, pal::orange, pal::orange, pal::green, pal::aqua,
                                                       pal::aqua, pal::yellow, pal::red, pal::aqua, pal::cream, pal::green };
    static const char* sub[NUM_FILL_TYPES] = { "rullo crescendo", "rullo di clap", "tom 909 a scendere", "tom a salire", "conga + tom",
                                               "charleston", "ride in salita", "ghost chicago", "ripetizioni", "risucchio", "vuoto + clap", "due tipi" };
    for (int i = 0; i < NUM_FILL_TYPES; ++i)
    {
        auto r = cell (i);
        const bool on = i == current;
        g.setColour (pal::edge); g.fillRect (r.translated (0, 3));
        g.setColour (on ? cols[i] : pal::screen); g.fillRect (r);
        g.setColour (on ? cols[i].brighter (0.4f) : cols[i].withAlpha (0.45f)); g.drawRect (r, 2);
        auto t = r.reduced (8, 5);
        pixelText (g, fillTypeName (i), t.removeFromTop (t.getHeight() / 2 + 2), 7.5f, on ? pal::bg : cols[i]);
        g.setFont (RetroFonts::vt (15.0f)); g.setColour (on ? pal::bg.withAlpha (0.8f) : pal::tan);
        g.drawText (sub[i], t, juce::Justification::centredLeft, false);
    }
}

void TypeGrid::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < NUM_FILL_TYPES; ++i)
        if (cell (i).contains (e.getPosition())) { att->setValueAsCompleteGesture ((float) i); return; }
}

// ======================= schermo =======================
FillScreen::FillScreen (DrPaffettiProcessor& p) : proc (p) { startTimerHz (30); setOpaque (true); }

void FillScreen::rebuild (const RenderedFill& rf)
{
    rows.clear();
    static const int order[] = { CRASH, RIDE, OH, CH, SHAKER, CLAP, SNARE, RIM, BONGO, CONGA_H, CONGA_L, TOM_H, TOM_M, TOM_L, KICK };
    for (int v : order)
        for (auto& e : rf.fill.events)
            if (e.voice == v && ! e.post) { rows.add (v); break; }
    // forma d'onda (picchi) del fill e di un pezzo di coda
    wave.clear();
    const int show = juce::jmin (rf.audio.getNumSamples(), rf.fillSamples);
    const int cols = 300;
    for (int i = 0; i < cols; ++i)
    {
        const int a = show * i / cols, b = juce::jmax (a + 1, show * (i + 1) / cols);
        float m = b <= rf.audio.getNumSamples() ? rf.audio.getMagnitude (a, b - a) : 0.0f;
        m = juce::jmin (1.0f, m / juce::jmax (0.05f, rf.peak)) * 0.95f;
        const float x = (float) i / (float) cols;
        if (i == 0) wave.startNewSubPath (x, 0.5f - 0.5f * m); else wave.lineTo (x, 0.5f - 0.5f * m);
    }
    for (int i = cols - 1; i >= 0; --i)
    {
        const int a = show * i / cols, b = juce::jmax (a + 1, show * (i + 1) / cols);
        float m = b <= rf.audio.getNumSamples() ? rf.audio.getMagnitude (a, b - a) : 0.0f;
        m = juce::jmin (1.0f, m / juce::jmax (0.05f, rf.peak)) * 0.95f;
        wave.lineTo ((float) i / (float) cols, 0.5f + 0.5f * m);
    }
    wave.closeSubPath();
}

void FillScreen::timerCallback()
{
    auto rf = proc.getCurrent();
    bool need = false;
    if (rf != nullptr && rf->serial != seenSerial) { seenSerial = rf->serial; rebuild (*rf); need = true; }
    const float t = proc.getDisplayTick();
    if (std::abs (t - lastTick) > 0.01f) { lastTick = t; need = true; }
    if (need) repaint();
}

void FillScreen::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    g.setColour (pal::edge); g.fillRect (r);
    auto scr = r.reduced (6);
    g.setColour (pal::screen); g.fillRect (scr);
    auto rf = proc.getCurrent();
    auto in = scr.reduced (12, 10);

    // riga informazioni
    auto top = in.removeFromTop (22);
    const auto& ap = proc.apvts;
    const int type = (int) ap.getRawParameterValue ("type")->load();
    const bool locked = ap.getRawParameterValue ("lock")->load() > 0.5f;
    pixelText (g, fillTypeName (type), top.removeFromLeft (190), 11.0f, pal::yellow);
    if (rf != nullptr)
    {
        const int beats = rf->fill.lengthTicks / TPB;
        juce::String info = (beats == 2 ? juce::String ("1/2 BAR") : beats == 4 ? juce::String ("1 BAR") : juce::String ("2 BAR"))
                            + "   " + juce::String (rf->bpm, 1) + " BPM   " + juce::String ((int) rf->fill.events.size()) + " COLPI";
        g.setFont (RetroFonts::vt (20.0f)); g.setColour (pal::cream);
        g.drawText (info, top.removeFromLeft (300), juce::Justification::centredLeft, false);
    }
    if (locked)
    {
        auto lr = top.removeFromRight (78).reduced (0, 2);
        g.setColour (pal::orange); g.fillRect (lr);
        pixelText (g, "LOCKED", lr, 7.0f, pal::bg, juce::Justification::centred);
    }
    if (rf == nullptr) { pixelText (g, "...", in, 10.0f, pal::tan, juce::Justification::centred); return; }
    {
        bool any = false;
        if (rf->sound.kit != nullptr) for (auto& sl : rf->sound.kit->slots) if (! sl.empty()) any = true;
        if (! any)
        {
            auto w = in.withSizeKeepingCentre (in.getWidth() - 40, 90);
            g.setColour (pal::red); g.fillRect (w);
            pixelText (g, "KIT NON TROVATI", w.removeFromTop (44), 12.0f, pal::cream, juce::Justification::centred);
            g.setFont (RetroFonts::vt (17.0f)); g.setColour (pal::cream);
            g.drawText ("Dettagli in: Libreria/Application Support/Black Loops/Dr Paffetti/registro.txt", w, juce::Justification::centred, false);
            return;
        }
    }

    in.removeFromTop (6);
    auto waveArea = in.removeFromBottom (54);
    in.removeFromBottom (8);
    labelArea = in.removeFromLeft (78);
    gridArea = in.withTrimmedRight (34);
    auto crashCol = in.removeFromRight (30);

    const int ticks = rf->fill.lengthTicks;
    const float tw = (float) gridArea.getWidth() / (float) ticks;
    const int nr = juce::jmax (1, rows.size());
    const float rh = juce::jmin (26.0f, (float) gridArea.getHeight() / (float) nr);
    const float gy0 = (float) gridArea.getY() + ((float) gridArea.getHeight() - rh * (float) nr) * 0.5f;

    // griglia: quarti e sedicesimi
    for (int t = 0; t <= ticks; t += 2)
    {
        const float x = (float) gridArea.getX() + (float) t * tw;
        g.setColour (t % TPB == 0 ? pal::rim.brighter (0.5f) : pal::rim.withAlpha (0.45f));
        g.fillRect (juce::Rectangle<float> (x, gy0, t % TPB == 0 ? 2.0f : 1.0f, rh * (float) nr));
    }
    for (int i = 0; i <= nr; ++i)
    {
        g.setColour (pal::rim.withAlpha (0.35f));
        g.fillRect (juce::Rectangle<float> ((float) gridArea.getX(), gy0 + rh * (float) i, (float) gridArea.getWidth(), 1.0f));
    }
    // zone effetto
    for (auto& op : rf->fill.fx)
    {
        const float x0 = (float) gridArea.getX() + (float) op.startTick * tw, x1 = (float) gridArea.getX() + (float) op.endTick * tw;
        auto zr = juce::Rectangle<float> (x0, gy0 - 2, x1 - x0, rh * (float) nr + 4);
        const auto zc = op.kind == FxOp::STUTTER ? pal::orange : pal::aqua;
        g.setColour (zc.withAlpha (0.14f)); g.fillRect (zr);
        g.setColour (zc.withAlpha (0.6f)); g.drawRect (zr, 1.0f);
        juce::String lbl = op.kind == FxOp::STUTTER ? "STUTTER 1/" + juce::String (32 / juce::jmax (1, op.sliceTicks)) : juce::String ("REVERSE");
        g.setFont (RetroFonts::vt (15.0f)); g.setColour (zc);
        g.drawText (lbl, zr.withHeight (14).translated (3, -14).toNearestInt(), juce::Justification::centredLeft, false);
    }
    // etichette (clic = ascolta il suono)
    for (int i = 0; i < nr && i < rows.size(); ++i)
    {
        auto lr = juce::Rectangle<float> ((float) labelArea.getX(), gy0 + rh * (float) i, (float) labelArea.getWidth() - 6.0f, rh).toNearestInt();
        g.setFont (RetroFonts::vt (juce::jmin (18.0f, rh * 0.85f))); g.setColour (groupColour (rows[i]));
        juce::String nm = voiceName (rows[i]);
        if (rf->sound.kit != nullptr && rf->sound.kit->kind != "user" && rf->sound.kit->slots[(size_t) rows[i]].label.isNotEmpty())
            nm = rf->sound.kit->slots[(size_t) rows[i]].label;
        g.drawText (nm, lr, juce::Justification::centredRight, false);
    }
    // colpi (con lo swing/humanize veri)
    const double spt = 60.0 / rf->bpm * rf->sampleRate / TPB;
    for (auto& te : rf->timed)
    {
        if (te.ev.post) continue;
        const int ri = rows.indexOf (te.ev.voice);
        if (ri < 0) continue;
        const float x = (float) gridArea.getX() + (float) (te.samplePos / spt) * tw;
        const float s = juce::jmax (4.0f, juce::jmin (tw * 1.7f, rh - 6.0f) * (0.45f + 0.55f * te.ev.vel));
        auto br = juce::Rectangle<float> (s, juce::jmax (4.0f, (rh - 6.0f) * (0.4f + 0.6f * te.ev.vel))).withCentre ({ x + tw * 0.5f, gy0 + rh * ((float) ri + 0.5f) });
        const auto c = groupColour (te.ev.voice);
        g.setColour (c.withAlpha (0.25f + 0.75f * te.ev.vel)); g.fillRect (br);
        g.setColour (c.brighter (0.5f).withAlpha (te.ev.vel)); g.fillRect (br.withHeight (2.0f));
    }
    // crash finali
    {
        int k = 0;
        for (auto& e : rf->fill.events)
            if (e.post)
            {
                auto cr = crashCol.withHeight (22).withY (crashCol.getCentreY() - 36 + k * 26);
                g.setColour ((e.voice == KICK ? pal::cream : pal::red).withAlpha (0.85f)); g.fillRect (cr);
                g.setFont (RetroFonts::vt (15.0f)); g.setColour (pal::bg);
                g.drawText (e.voice == CRASH ? "CR" : e.voice == KICK ? "KK" : "RV", cr, juce::Justification::centred, false);
                ++k;
            }
        g.setFont (RetroFonts::vt (15.0f)); g.setColour (pal::tan);
        g.drawText ("1", crashCol.withHeight (16).withY (gridArea.getBottom() - 14), juce::Justification::centred, false);
    }
    // cursore
    const float t = proc.getDisplayTick();
    if (t >= 0.0f)
    {
        const float x = (float) gridArea.getX() + t * tw;
        g.setColour (pal::yellow); g.fillRect (juce::Rectangle<float> (x, gy0 - 4, 2.0f, rh * (float) nr + 8));
    }
    // forma d'onda
    g.setColour (pal::rim.withAlpha (0.4f)); g.fillRect (waveArea);
    auto wa = waveArea.reduced (2).toFloat();
    g.setColour (pal::orange.withAlpha (0.9f));
    g.fillPath (wave, juce::AffineTransform::scale (wa.getWidth(), wa.getHeight()).translated (wa.getX(), wa.getY()));
    g.setFont (RetroFonts::vt (14.0f)); g.setColour (pal::tan);
    g.drawText ("AUDIO", waveArea.reduced (4, 2), juce::Justification::topLeft, false);
    // linee di scansione tipo CRT
    g.setColour (juce::Colours::black.withAlpha (0.12f));
    for (int y = scr.getY(); y < scr.getBottom(); y += 3) g.fillRect (scr.getX(), y, scr.getWidth(), 1);
}

void FillScreen::mouseDown (const juce::MouseEvent& e)
{
    // clic sul nome di una riga = ascolta quel suono
    if (! labelArea.contains (e.getPosition()) || rows.isEmpty()) return;
    const int nr = rows.size();
    const float rh = juce::jmin (26.0f, (float) gridArea.getHeight() / (float) nr);
    const float gy0 = (float) gridArea.getY() + ((float) gridArea.getHeight() - rh * (float) nr) * 0.5f;
    const int i = (int) (((float) e.y - gy0) / rh);
    if (i >= 0 && i < nr) proc.auditionVoice (rows[i]);
}

// ======================= trascinamento =======================
void DragTile::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().reduced (1);
    const auto c = isAudio ? pal::aqua : pal::green;
    g.setColour (pal::edge); g.fillRect (r.translated (0, 3));
    g.setColour (hover ? c.withAlpha (0.3f) : pal::screen); g.fillRect (r);
    // bordo tratteggiato = "prendimi e trascinami"
    g.setColour (c);
    for (int x = r.getX(); x < r.getRight(); x += 8) { g.fillRect (x, r.getY(), 4, 2); g.fillRect (x, r.getBottom() - 2, 4, 2); }
    for (int y = r.getY(); y < r.getBottom(); y += 8) { g.fillRect (r.getX(), y, 2, 4); g.fillRect (r.getRight() - 2, y, 2, 4); }
    auto in = r.reduced (10, 4);
    // icona
    auto ic = in.removeFromLeft (26).withSizeKeepingCentre (22, 22);
    g.setColour (c);
    if (isAudio)
    {
        const int hs[7] = { 6, 14, 20, 10, 18, 8, 4 };
        for (int i = 0; i < 7; ++i) g.fillRect (ic.getX() + i * 3, ic.getCentreY() - hs[i] / 2, 2, hs[i]);
    }
    else
    {
        for (int i = 0; i < 4; ++i) g.fillRect (ic.getX() + (i * 5) % 17, ic.getY() + 3 + i * 5, 7, 3);
    }
    in.removeFromLeft (6);
    pixelText (g, isAudio ? "DRAG AUDIO" : "DRAG MIDI", in.removeFromTop (in.getHeight() / 2 + 2), 8.0f, c);
    g.setFont (RetroFonts::vt (15.0f)); g.setColour (pal::tan);
    g.drawText (status.isNotEmpty() ? status : (isAudio ? juce::String ("WAV 24 bit nella traccia") : juce::String ("clip nella traccia")), in, juce::Justification::centredLeft, false);
}

void DragTile::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6) return;
    dragging = true;
    auto f = isAudio ? proc.writeAudioFile() : proc.writeMidiFile();
    if (f.existsAsFile())
    {
        status = "trascina...";
        repaint();
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this,
                                                                   [safe = juce::Component::SafePointer<DragTile> (this)]
                                                                   { if (safe != nullptr) { safe->status = "fatto!"; safe->repaint(); } });
    }
}

void DragTile::mouseUp (const juce::MouseEvent& e)
{
    if (! dragging && e.getDistanceFromDragStart() < 6)
    {
        // clic semplice: salva il file e lo mostra nel Finder
        auto f = isAudio ? proc.writeAudioFile() : proc.writeMidiFile();
        if (f.existsAsFile()) { f.revealToUser(); status = "salvato"; repaint(); }
    }
    dragging = false;
}

void Meter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    g.setColour (pal::edge); g.fillRect (r);
    const float lv = proc.getLevel();
    const int segs = 14;
    for (int i = 0; i < segs; ++i)
    {
        auto s = juce::Rectangle<int> (r.getX() + 3 + i * (r.getWidth() - 6) / segs, r.getY() + 3, (r.getWidth() - 6) / segs - 2, r.getHeight() - 6);
        const float th = std::pow (10.0f, (-36.0f + 36.0f * (float) (i + 1) / (float) segs) / 20.0f);
        auto c = i < 9 ? pal::green : i < 12 ? pal::yellow : pal::red;
        g.setColour (lv >= th ? c : c.withAlpha (0.15f));
        g.fillRect (s);
    }
}

// ======================= selettore kit =======================
KitSelector::KitSelector (DrPaffettiProcessor& p) : proc (p) { startTimerHz (4); }

void KitSelector::step (int d)
{
    auto* prm = proc.apvts.getParameter ("kit");
    const int n = KitLibrary::factoryNames().size();
    const int cur = (int) proc.apvts.getRawParameterValue ("kit")->load();
    prm->setValueNotifyingHost (prm->convertTo0to1 ((float) ((cur + d + n) % n)));
}

void KitSelector::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    g.setColour (pal::edge); g.fillRect (r.translated (0, 2));
    g.setColour (pal::screen); g.fillRect (r);
    g.setColour (pal::orange.withAlpha (0.8f)); g.drawRect (r, 2);
    const int cur = (int) proc.apvts.getRawParameterValue ("kit")->load();
    auto la = r.removeFromLeft (22), ra = r.removeFromRight (22);
    pixelText (g, "<", la, 9.0f, pal::orange, juce::Justification::centred);
    pixelText (g, ">", ra, 9.0f, pal::orange, juce::Justification::centred);
    const juce::String kind = cur == KitLibrary::USER_KIT_INDEX ? "I TUOI" : (cur < 3 ? "ACUSTICO" : "DRUM MACHINE");
    pixelText (g, KitLibrary::factoryNames()[cur], r.withTrimmedRight (60), 8.0f, pal::yellow, juce::Justification::centredLeft);
    g.setFont (RetroFonts::vt (15.0f)); g.setColour (pal::tan);
    g.drawText (kind, r, juce::Justification::centredRight, false);
}

void KitSelector::mouseDown (const juce::MouseEvent& e)
{
    if (e.x < 22) { step (-1); return; }
    if (e.x > getWidth() - 22) { step (1); return; }
    juce::PopupMenu m;
    const auto& names = KitLibrary::factoryNames();
    m.addSectionHeader ("KIT ACUSTICI");
    for (int i = 0; i < 3; ++i) m.addItem (i + 1, names[i]);
    m.addSectionHeader ("DRUM MACHINE REGISTRATE");
    for (int i = 3; i < KitLibrary::USER_KIT_INDEX; ++i) m.addItem (i + 1, names[i]);
    m.addSectionHeader ("I TUOI CAMPIONI");
    m.addItem (KitLibrary::USER_KIT_INDEX + 1, names[KitLibrary::USER_KIT_INDEX]);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r)
    {
        if (r <= 0) return;
        auto* prm = proc.apvts.getParameter ("kit");
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (r - 1)));
    });
}

// ======================= i tuoi campioni =======================
SamplesPanel::SamplesPanel (DrPaffettiProcessor& p) : proc (p)
{
    setOpaque (true);
    for (auto* b : { &addB, &kitB, &closeB }) addAndMakeVisible (b);
    addB.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Scegli una cartella con i tuoi one-shot", juce::File(), "");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
                              {
                                  auto d = fc.getResult();
                                  if (d.isDirectory()) proc.startScan (d);
                              });
    };
    kitB.onClick = [this] { if (proc.scanner.size() > 0) proc.newUserKit(); };
    closeB.onClick = [this] { if (onClose) onClose(); };
    startTimerHz (8);
}

void SamplesPanel::resized()
{
    auto top = getLocalBounds().reduced (12, 8).removeFromTop (30);
    closeB.setBounds (top.removeFromRight (80));
    top.removeFromRight (8);
    kitB.setBounds (top.removeFromRight (100));
    top.removeFromRight (8);
    addB.setBounds (top.removeFromRight (120));
    grid = getLocalBounds().reduced (12, 0).withTrimmedTop (92).withTrimmedBottom (10);
}

juce::Rectangle<int> SamplesPanel::cell (int slot) const
{
    const int cols = 3, rowsN = 5, gx = 8, gy = 5;
    const int w = (grid.getWidth() - gx * (cols - 1)) / cols, h = (grid.getHeight() - gy * (rowsN - 1)) / rowsN;
    return { grid.getX() + (slot % cols) * (w + gx), grid.getY() + (slot / cols) * (h + gy), w, h };
}

void SamplesPanel::timerCallback()
{
    const int d = proc.scanner.progressDone.load(), sz = proc.scanner.size();
    if (d != lastDone || sz != lastSize || proc.scanner.scanning.load()) { lastDone = d; lastSize = sz; repaint(); }
    else repaint (grid);
}

void SamplesPanel::paint (juce::Graphics& g)
{
    g.fillAll (pal::screen);
    auto r = getLocalBounds().reduced (12, 8);
    pixelText (g, "MY SAMPLES", r.removeFromTop (30).withTrimmedRight (330), 11.0f, pal::green);
    const int total = proc.scanner.size();
    const auto folders = proc.scanner.folders();
    juce::String info;
    if (proc.scanner.scanning.load())
        info = "Ascolto e riconosco i suoni...  " + juce::String (proc.scanner.progressDone.load()) + " / " + juce::String (proc.scanner.progressTotal.load());
    else if (total == 0)
        info = "Aggiungi una cartella di one-shot: riconosco da solo kick, snare, hat, tom...";
    else
    {
        info = juce::String (total) + " one-shot in " + juce::String (folders.size()) + (folders.size() == 1 ? " cartella" : " cartelle");
        if ((int) proc.apvts.getRawParameterValue ("kit")->load() != KitLibrary::USER_KIT_INDEX) info << "   (clic su un suono = usa MY KIT)";
    }
    g.setFont (RetroFonts::vt (19.0f)); g.setColour (pal::cream);
    g.drawText (info, r.removeFromTop (22), juce::Justification::centredLeft, false);
    if (proc.scanner.scanning.load() && proc.scanner.progressTotal.load() > 0)
    {
        auto bar = r.removeFromTop (6).withTrimmedRight (r.getWidth() / 3);
        g.setColour (pal::rim); g.fillRect (bar);
        g.setColour (pal::green);
        g.fillRect (bar.withWidth ((int) (bar.getWidth() * (float) proc.scanner.progressDone.load() / (float) proc.scanner.progressTotal.load())));
    }
    else r.removeFromTop (6);
    // quanti suoni per tipo
    auto cnt = proc.scanner.counts();
    juce::String line;
    for (int c = 0; c < SC_UNKNOWN; ++c) if (cnt[(size_t) c] > 0) line << catName (c) << " " << cnt[(size_t) c] << "   ";
    g.setFont (RetroFonts::vt (15.0f)); g.setColour (pal::tan);
    g.drawText (line, r.removeFromTop (20), juce::Justification::centredLeft, true);

    // gli slot del kit
    const auto uk = proc.getUserKit();
    const bool userOn = (int) proc.apvts.getRawParameterValue ("kit")->load() == KitLibrary::USER_KIT_INDEX;
    for (int v = 0; v < NUM_SLOTS; ++v)
    {
        auto c = cell (v);
        const auto& files = uk.files[(size_t) v];
        g.setColour (pal::rim.withAlpha (userOn ? 0.6f : 0.35f)); g.fillRect (c);
        g.setColour (groupColour (v).withAlpha (0.8f)); g.fillRect (c.withWidth (3));
        auto in = c.reduced (8, 3).withTrimmedLeft (2);
        auto arrows = in.removeFromRight (40);
        pixelText (g, voiceName (v), in.removeFromTop (in.getHeight() / 2), 6.5f, groupColour (v));
        g.setFont (RetroFonts::vt (15.0f)); g.setColour (files.isEmpty() ? pal::tan.withAlpha (0.5f) : pal::cream);
        juce::String nm = files.isEmpty() ? juce::String ("---") : juce::File (files[0]).getFileNameWithoutExtension();
        if (files.size() > 1) nm << "  x" << files.size();
        g.drawText (nm, in, juce::Justification::centredLeft, true);
        pixelText (g, "<", arrows.removeFromLeft (20), 8.0f, pal::orange, juce::Justification::centred);
        pixelText (g, ">", arrows, 8.0f, pal::orange, juce::Justification::centred);
    }
}

void SamplesPanel::mouseDown (const juce::MouseEvent& e)
{
    for (int v = 0; v < NUM_SLOTS; ++v)
    {
        auto c = cell (v);
        if (! c.contains (e.getPosition())) continue;
        auto* prm = proc.apvts.getParameter ("kit");
        if ((int) proc.apvts.getRawParameterValue ("kit")->load() != KitLibrary::USER_KIT_INDEX)
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) KitLibrary::USER_KIT_INDEX));
        const int ax = c.getRight() - 8 - 40;
        if (e.x >= ax && e.x < ax + 20) proc.stepUserSlot (v, -1);
        else if (e.x >= ax + 20) proc.stepUserSlot (v, 1);
        else
        {
            // ascolta il suono (appena il kit è pronto)
            juce::Timer::callAfterDelay (120, [safe = juce::Component::SafePointer<SamplesPanel> (this), v]
                                         { if (safe != nullptr) safe->proc.auditionVoice (v); });
            return;
        }
        juce::Timer::callAfterDelay (250, [safe = juce::Component::SafePointer<SamplesPanel> (this), v]
                                     { if (safe != nullptr) safe->proc.auditionVoice (v); });
        repaint();
        return;
    }
}

// ======================= pannello =======================
static void drawDoctor (juce::Graphics& g, int x0, int y0, int px)
{
    static const char* art[12] = {
        "..HHHHHHHH..",
        ".HHMMHHHHHH.",
        ".HMYYMHHHHH.",
        ".HHMMHHHHHH.",
        ".SSSSSSSSSS.",
        ".SEESSSSEES.",
        ".SSSSSSSSSS.",
        "..SSHHHHSS..",
        "..SSSHHSSS..",
        "...SSSSSS...",
        ".WWWWOOWWWW.",
        "WWWWOOOOWWWW" };
    for (int y = 0; y < 12; ++y)
        for (int x = 0; x < 12; ++x)
        {
            juce::Colour c;
            switch (art[y][x])
            {
                case 'H': c = juce::Colour (0xff5a3418); break;
                case 'M': c = pal::aqua; break;
                case 'Y': c = pal::cream; break;
                case 'S': c = juce::Colour (0xffe8b07a); break;
                case 'E': c = pal::bg; break;
                case 'W': c = pal::cream; break;
                case 'O': c = pal::orange; break;
                default: continue;
            }
            g.setColour (c); g.fillRect (x0 + x * px, y0 + y * px, px, px);
        }
}

MainPanel::MainPanel (DrPaffettiProcessor& p)
    : proc (p), typeGrid (p.apvts), screen (p),
      length (p.apvts, "length", { "1/2 BAR", "1 BAR", "2 BAR" }, pal::yellow),
      color (p.apvts, "color", { "CLEAN", "TAPE", "SP-12" }, pal::orange),
      key (p.apvts, "key", { "OFF", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, pal::aqua),
      scale (p.apvts, "scale", { "MIN", "MAJ" }, pal::aqua),
      autoFill (p.apvts, "auto", { "OFF", "4 BAR", "8 BAR", "16 BAR", "32 BAR" }, pal::green),
      crash1 (p.apvts, "crash1", { "CRASH ON 1" }, pal::red),
      revCrash (p.apvts, "revCrash", { "REV CRASH" }, pal::red),
      lock (p.apvts, "lock", { "LOCK" }, pal::orange),
      kitSel (p), samples (p),
      dragMidi (p, false), dragAudio (p, true), meter (p)
{
    setOpaque (true);
    for (auto* s : { &sType, &sScreen, &sShape, &sMix, &sMaster, &sKey, &sSn, &sTm, &sCy, &sKk }) addAndMakeVisible (s);
    addAndMakeVisible (typeGrid);
    addAndMakeVisible (screen);
    auto mk = [this] (const char* id, const char* label, juce::Colour c) { auto* k = knobs.add (new Knob (proc.apvts, id, label, c)); addAndMakeVisible (k); return k; };
    const char* shapeIds[6] = { "density", "variation", "build", "swing", "humanize", "fx" };
    const char* shapeL[6] = { "DENSITY", "VARIATION", "BUILD", "SWING", "HUMANIZE", "FX" };
    for (int i = 0; i < 6; ++i) shapeK[(size_t) i] = mk (shapeIds[i], shapeL[i], pal::orange);
    const char* mixIds[5] = { "snareAmt", "tomAmt", "percAmt", "cymAmt", "kickAmt" };
    const char* mixL[5] = { "SNARE", "TOMS", "PERC", "CYMBAL", "KICK" };
    const juce::Colour mixC[5] = { pal::yellow, pal::orange, pal::green, pal::aqua, pal::cream };
    for (int i = 0; i < 5; ++i) mixK[(size_t) i] = mk (mixIds[i], mixL[i], mixC[i]);
    const char* masIds[5] = { "drive", "room", "sweep", "groove", "volume" };
    const char* masL[5] = { "DRIVE", "ROOM", "SWEEP", "GROOVE", "VOLUME" };
    for (int i = 0; i < 5; ++i) masterK[(size_t) i] = mk (masIds[i], masL[i], pal::cream);
    const char* gp[4] = { "sn", "tm", "cy", "kk" };
    const juce::Colour gc[4] = { pal::yellow, pal::orange, pal::aqua, pal::cream };
    const char* sfx[4] = { "Tune", "Decay", "Punch", "Level" };
    const char* sl[4] = { "TUNE", "DECAY", "PUNCH", "LEVEL" };
    for (int g = 0; g < 4; ++g)
        for (int k = 0; k < 4; ++k)
            soundK[(size_t) (g * 4 + k)] = mk ((juce::String (gp[g]) + sfx[k]).toRawUTF8(), sl[k], gc[g]);

    for (auto* c : { &length, &color, &key, &scale, &autoFill, &crash1, &revCrash, &lock }) addAndMakeVisible (c);
    addAndMakeVisible (kitSel);
    addAndMakeVisible (samplesB);
    addChildComponent (samples);
    samplesB.onClick = [this] { samples.setVisible (! samples.isVisible()); samplesB.lit = samples.isVisible(); samplesB.repaint(); };
    samples.onClose = [this] { samples.setVisible (false); samplesB.lit = false; samplesB.repaint(); };
    key.setCellWidth (24);
    for (auto* b : { &newB, &playB, &randB }) addAndMakeVisible (b);
    newB.onClick = [this] { proc.newFill(); };
    randB.onClick = [this] { proc.randomizeAll(); };
    playB.onClick = [this] { proc.setPreview (! proc.isPreviewOn()); };
    newB.setTooltip ("Nuovo fill. Con LOCK acceso il ritmo resta, cambiano suoni e variazioni");
    addAndMakeVisible (dragMidi);
    addAndMakeVisible (dragAudio);
    addAndMakeVisible (meter);
    startTimerHz (10);
}

void MainPanel::timerCallback()
{
    playB.lit = proc.isPreviewOn();
    playB.setButtonText (proc.isPreviewOn() ? (proc.isHostPlaying() ? "WAIT" : "STOP") : "PLAY");
    playB.repaint();
    auto t = juce::String (proc.getHostBpm(), 1) + " BPM";
    if (t != bpmText) { bpmText = t; repaint (getLocalBounds().removeFromTop (60)); }
}

void MainPanel::paint (juce::Graphics& g)
{
    g.fillAll (pal::body);
    // trama leggera
    g.setColour (juce::Colours::black.withAlpha (0.06f));
    for (int y = 0; y < getHeight(); y += 4) g.fillRect (0, y, getWidth(), 1);
    // testata
    auto head = getLocalBounds().removeFromTop (60).reduced (16, 8);
    drawDoctor (g, head.getX(), head.getY() + 2, 4);
    auto t = head.withTrimmedLeft (62);
    pixelText (g, "DR. PAFFETTI", t.removeFromTop (26), 20.0f, pal::yellow);
    pixelText (g, juce::String ("FILL MACHINE  -  POWERED BY BLACK LOOPS  -  v") + DRP_VERSION, t, 7.0f, pal::tan);
    auto right = getLocalBounds().removeFromTop (60).reduced (16, 12).removeFromRight (330);
    g.setFont (RetroFonts::vt (24.0f)); g.setColour (pal::aqua);
    g.drawText (bpmText, right.removeFromLeft (130), juce::Justification::centredRight, false);
    pixelText (g, "C0 = FILL", right.withTrimmedLeft (14).removeFromLeft (100), 7.0f, pal::cream);
    // suggerimento in basso
    g.setFont (RetroFonts::vt (16.0f)); g.setColour (pal::tan);
    g.drawText ("Nota C0 (24) = suona il fill  |  note GM (C1 cassa, D1 rullante, D#1 clap, F#1 hat, C#2 crash...) = suoni singoli  |  clic sui nomi nello schermo = ascolta il suono",
                getLocalBounds().removeFromBottom (26).reduced (16, 0), juce::Justification::centredLeft, false);
}

void MainPanel::paintOverChildren (juce::Graphics& g)
{
    // etichette accanto a lunghezza e kit (sopra i pannelli)
    pixelText (g, "LENGTH", { length.getX() - 58, length.getY(), 56, 22 }, 7.0f, pal::cream);
    pixelText (g, "KIT", { kitSel.getX() - 58, kitSel.getY(), 56, 26 }, 7.0f, pal::cream);
    pixelText (g, "COLOR", { color.getX() - 58, color.getY(), 56, 22 }, 7.0f, pal::cream);
}

void MainPanel::resized()
{
    const int m = 14;
    // riga 1: tipi | schermo | forma
    sType.setBounds (m, 66, 262, 330);
    typeGrid.setBounds (sType.getBounds().reduced (12, 0).withTrimmedTop (30).withTrimmedBottom (12));
    sScreen.setBounds (288, 66, 612, 330);
    screen.setBounds (sScreen.getBounds().reduced (6));
    samples.setBounds (screen.getBounds());
    sShape.setBounds (912, 66, getWidth() - 912 - m, 330);
    {
        auto r = sShape.getBounds().reduced (10, 0).withTrimmedTop (28);
        const int kw = r.getWidth() / 3;
        for (int i = 0; i < 6; ++i)
            shapeK[(size_t) i]->setBounds (r.getX() + (i % 3) * kw + (kw - 70) / 2, r.getY() + (i / 3) * 86, 70, 80);
        auto lr = r.withTrimmedTop (180);
        length.setBounds (lr.getX() + 64, lr.getY() + 2, length.preferredWidth(), 22);
        kitSel.setBounds (lr.getX() + 64, lr.getY() + 32, lr.getWidth() - 70, 26);
        color.setBounds (lr.getX() + 64, lr.getY() + 66, color.preferredWidth(), 22);
        samplesB.setBounds (color.getRight() + 8, lr.getY() + 62, lr.getRight() - color.getRight() - 12, 30);
    }
    // riga 2: azioni
    const int ay = 404;
    newB.setBounds (m, ay, 200, 48);
    lock.setBounds (m + 210, ay + 10, lock.preferredWidth(), 28);
    playB.setBounds (m + 290, ay, 120, 48);
    randB.setBounds (m + 420, ay, 130, 48);
    dragMidi.setBounds (m + 570, ay, 250, 48);
    dragAudio.setBounds (m + 830, ay, getWidth() - (m + 830) - m - 110, 48);
    meter.setBounds (getWidth() - m - 100, ay + 12, 100, 24);
    // riga 3: fill mix | master | key + auto
    const int ry = 462, rh = 120;
    sMix.setBounds (m, ry, 480, rh);
    for (int i = 0; i < 5; ++i) mixK[(size_t) i]->setBounds (m + 10 + i * 68, ry + 30, 66, 82);
    crash1.setBounds (m + 356, ry + 44, crash1.preferredWidth(), 24);
    revCrash.setBounds (m + 356, ry + 76, revCrash.preferredWidth(), 24);
    sMaster.setBounds (m + 492, ry, 356, rh);
    for (int i = 0; i < 5; ++i) masterK[(size_t) i]->setBounds (m + 502 + i * 68, ry + 30, 66, 82);
    sKey.setBounds (m + 860, ry, getWidth() - (m + 860) - m, rh);
    key.setBounds (m + 872, ry + 32, key.preferredWidth(), 22);
    scale.setBounds (m + 872, ry + 60, scale.preferredWidth(), 22);
    autoFill.setBounds (m + 872, ry + 88, autoFill.preferredWidth(), 22);
    // riga 4: suoni
    const int sy = 590;
    const int sw = (getWidth() - 2 * m - 3 * 12) / 4;
    Section* secs[4] = { &sSn, &sTm, &sCy, &sKk };
    for (int gI = 0; gI < 4; ++gI)
    {
        const int x = m + gI * (sw + 12);
        secs[gI]->setBounds (x, sy, sw, 120);
        const int kw = (sw - 16) / 4;
        for (int k = 0; k < 4; ++k) soundK[(size_t) (gI * 4 + k)]->setBounds (x + 8 + k * kw + (kw - 66) / 2, sy + 30, 66, 82);
    }
}

// ======================= editor =======================
DrPaffettiEditor::DrPaffettiEditor (DrPaffettiProcessor& p) : juce::AudioProcessorEditor (p), panel (p)
{
    setLookAndFeel (&lnf);
    setOpaque (true);
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, MainPanel::W, MainPanel::H);
    constrainer.setFixedAspectRatio ((double) MainPanel::W / MainPanel::H);
    constrainer.setSizeLimits (MainPanel::W * 6 / 10, MainPanel::H * 6 / 10, MainPanel::W * 2, MainPanel::H * 2);
    setConstrainer (&constrainer);
    setResizable (true, true);
    setSize (MainPanel::W, MainPanel::H);
}

DrPaffettiEditor::~DrPaffettiEditor() { setLookAndFeel (nullptr); }

void DrPaffettiEditor::paint (juce::Graphics& g) { g.fillAll (pal::body); }

void DrPaffettiEditor::resized()
{
    const float s = (float) getWidth() / (float) MainPanel::W;
    panel.setTransform (juce::AffineTransform::scale (s));
}
