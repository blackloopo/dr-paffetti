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
    g.drawText (status.isNotEmpty() ? status : (isAudio ? juce::String ("WAV nella traccia") : juce::String ("clip nella traccia")), in, juce::Justification::centredLeft, false);
}

juce::File DragTile::makeFile()
{
    if (forPads) return isAudio ? proc.writePadAudio (proc.selectedPad.load()) : proc.writePadMidi (proc.selectedPad.load());
    return isAudio ? proc.writeAudioFile() : proc.writeMidiFile();
}

void DragTile::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6) return;
    dragging = true;
    auto f = makeFile();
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
        auto f = makeFile();
        if (f.existsAsFile()) { f.revealToUser(); status = "salvato"; repaint(); }
        else if (forPads && ! isAudio) { status = "MIDI solo per i fill suonati"; repaint(); }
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
      color (p.apvts, "color", { "CLEAN", "TAPE", "SP-12", "VINYL" }, pal::orange),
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
    const char* masIds[5] = { "drive", "comp", "room", "sweep", "volume" };
    const char* masL[5] = { "DRIVE", "COMP", "ROOM", "SWEEP", "VOLUME" };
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
        kitSel.setBounds (lr.getX() + 64, lr.getY() + 32, lr.getWidth() - 70 - 104, 26);
        samplesB.setBounds (kitSel.getRight() + 6, lr.getY() + 30, 98, 30);
        color.setBounds (lr.getX() + 64, lr.getY() + 66, color.preferredWidth(), 22);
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
DrPaffettiEditor::DrPaffettiEditor (DrPaffettiProcessor& p) : juce::AudioProcessorEditor (p), root (p)
{
    setLookAndFeel (&lnf);
    setOpaque (true);
    addAndMakeVisible (root);
    root.setBounds (0, 0, MainPanel::W, MainPanel::H);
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
    root.setTransform (juce::AffineTransform::scale (s));
}

// ======================= pagina FILL =======================
void drpText (juce::Graphics& g, const juce::String& t, juce::Rectangle<int> r, float size, juce::Colour c, juce::Justification j)
{
    pixelText (g, t, r, size, c, j);
}

static juce::Colour styleColour (const juce::String& st)
{
    if (st == "FUNK") return pal::yellow;
    if (st == "AFRO") return pal::orange;
    if (st == "LATIN") return pal::red;
    if (st == "SOUL") return pal::aqua;
    if (st == "NOLA") return pal::green;
    if (st == "HIP HOP") return pal::cream;
    if (st == "GOSPEL") return pal::tan;
    return pal::green;   // i tuoi fill
}

static juce::String lenText (double beats)
{
    if (beats <= 2.01) return "1/2 BAR";
    if (beats <= 4.01) return "1 BAR";
    if (beats <= 8.01) return "2 BAR";
    return juce::String (beats / 4.0, 1) + " BAR";
}

// ---------------------------------------------------------------- elenco dei fill
FillList::FillList (DrPaffettiProcessor& p) : proc (p)
{
    list.setModel (this);
    list.setRowHeight (24);
    list.setColour (juce::ListBox::backgroundColourId, pal::screen);
    list.setColour (juce::ListBox::outlineColourId, pal::edge);
    list.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, pal::orange.withAlpha (0.7f));
    addAndMakeVisible (list);
    addAndMakeVisible (toPadB);
    addAndMakeVisible (addB);
    toPadB.onClick = [this] { loadSelectedIntoPad(); };
    addB.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Scegli una cartella con i tuoi fill (e one-shot)", juce::File(), "");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc) { auto d = fc.getResult(); if (d.isDirectory()) proc.startScan (d); });
    };
    refresh();
    startTimerHz (2);
}

juce::Rectangle<int> FillList::styleCell (int i) const
{
    // 2 righe: ALL FUNK AFRO LATIN SOUL / NOLA HIP HOP GOSPEL MY FILLS
    const int perRow = 5, w = (getWidth() - 4 * 4) / perRow, h = 22;
    const int row = i < 5 ? 0 : 1, col = i < 5 ? i : i - 5;
    return { col * (w + 4), row * (h + 5), w, h };
}

juce::Rectangle<int> FillList::lenCell (int i) const
{
    const int w = 74, h = 22;
    return { i * (w + 4), 58, w, h };
}

void FillList::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (88);
    auto bottom = r.removeFromBottom (34);
    list.setBounds (r.withTrimmedBottom (6));
    toPadB.setBounds (bottom.removeFromLeft (150));
    addB.setBounds (bottom.removeFromRight (130));
}

void FillList::paint (juce::Graphics& g)
{
    const auto& styles = PlayedFillLibrary::styles();
    for (int i = 0; i < styles.size(); ++i)
    {
        auto c = styleCell (i);
        const bool on = i == style;
        const auto col = i == 0 ? pal::cream : styleColour (styles[i]);
        g.setColour (pal::edge); g.fillRect (c.translated (0, 2));
        g.setColour (on ? col : pal::panel); g.fillRect (c);
        g.setColour (on ? col.brighter (0.3f) : col.withAlpha (0.5f)); g.drawRect (c, 2);
        pixelText (g, styles[i], c, 6.5f, on ? pal::bg : col, juce::Justification::centred);
    }
    const char* lens[4] = { "TUTTI", "1/2 BAR", "1 BAR", "2 BAR" };
    for (int i = 0; i < 4; ++i)
    {
        auto c = lenCell (i);
        const bool on = i == len;
        g.setColour (pal::edge); g.fillRect (c.translated (0, 2));
        g.setColour (on ? pal::aqua : pal::panel); g.fillRect (c);
        g.setColour (on ? pal::aqua.brighter (0.3f) : pal::rim.brighter (0.3f)); g.drawRect (c, 2);
        pixelText (g, lens[i], c, 6.5f, on ? pal::bg : pal::tan, juce::Justification::centred);
    }
    g.setFont (RetroFonts::vt (16.0f)); g.setColour (pal::tan);
    g.drawText (juce::String (items.size()) + " fill", getLocalBounds().withTrimmedTop (58).withHeight (22).withTrimmedLeft (lenCell (3).getRight() + 8),
                juce::Justification::centredRight, false);
    if (style == PlayedFillLibrary::styles().size() - 1 && items.isEmpty())
    {
        g.setFont (RetroFonts::vt (18.0f)); g.setColour (pal::cream);
        g.drawFittedText (proc.scanner.scanning.load() ? juce::String ("Sto esaminando la cartella...")
                                                       : juce::String ("Nessun tuo fill ancora.\nADD FOLDER: scegli la cartella dei tuoi fill WAV.\nRiconosco i file con fill, roll, transition nel nome\n(o nella cartella) e li porto a tempo."),
                          list.getBounds().reduced (16), juce::Justification::centred, 5);
    }
}

void FillList::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < PlayedFillLibrary::styles().size(); ++i)
        if (styleCell (i).contains (e.getPosition())) { style = i; refresh(); repaint(); return; }
    for (int i = 0; i < 4; ++i)
        if (lenCell (i).contains (e.getPosition())) { len = i; refresh(); repaint(); return; }
}

void FillList::refresh()
{
    items.clear();
    const auto& styles = PlayedFillLibrary::styles();
    const bool mine = style == styles.size() - 1;
    auto lenOk = [this] (double beats)
    {
        if (len == 0) return true;
        if (len == 1) return beats <= 2.01;
        if (len == 2) return beats > 2.01 && beats <= 4.01;
        return beats > 4.01;
    };
    if (! mine)
        for (int i = 0; i < proc.played.size(); ++i)
        {
            auto* f = proc.played.get (i);
            if (style != 0 && f->style != styles[style]) continue;
            if (! lenOk (f->beats)) continue;
            items.add ({ 1, f->id, f->displayName(), lenText (f->beats), f->kind });
        }
    if (mine || style == 0)
        for (auto& af : proc.scanner.audioFills())
        {
            if (! lenOk (af.beats)) continue;
            items.add ({ 2, af.path, juce::File (af.path).getFileNameWithoutExtension(), lenText (af.beats), juce::String (juce::roundToInt (af.bpm)) + " BPM" });
        }
    list.updateContent();
    list.repaint();
}

void FillList::timerCallback()
{
    const int n = (int) proc.scanner.audioFills().size();
    if (n != lastUserCount) { lastUserCount = n; refresh(); repaint(); }
}

void FillList::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= items.size()) return;
    const auto& it = items.getReference (row);
    auto r = juce::Rectangle<int> (0, 0, w, h);
    g.setColour (selected ? pal::orange.withAlpha (0.35f) : (row % 2 ? pal::rim.withAlpha (0.18f) : juce::Colours::transparentBlack));
    g.fillRect (r);
    const auto col = it.type == 2 ? pal::green : styleColour (it.name.upToFirstOccurrenceOf (" ", false, false) == "HIP" ? juce::String ("HIP HOP") : it.name.upToFirstOccurrenceOf (" ", false, false));
    g.setColour (col); g.fillRect (r.removeFromLeft (4).reduced (0, 3));
    r.removeFromLeft (6);
    g.setFont (RetroFonts::vt (18.0f));
    g.setColour (pal::cream);
    g.drawText (it.name, r.removeFromLeft (w - 170), juce::Justification::centredLeft, true);
    g.setColour (pal::aqua);
    g.drawText (it.len, r.removeFromLeft (70), juce::Justification::centredLeft, false);
    g.setColour (pal::tan);
    g.drawText (it.kind, r, juce::Justification::centredLeft, false);
}

void FillList::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    // clic sulla riga già scelta: si riascolta (se il clic ha appena cambiato riga, l'ascolto è già partito)
    if (justSelected) { justSelected = false; return; }
    if (row < 0 || row >= items.size()) return;
    proc.auditionSource ({ items[row].type, items[row].ref });
}

void FillList::selectedRowsChanged (int row)
{
    // nuova riga (col mouse o con le frecce): si ascolta subito
    if (row < 0 || row >= items.size()) return;
    lastAuditioned = row;
    justSelected = juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown() || juce::Desktop::getInstance().getMainMouseSource().isDragging()
                   || juce::Desktop::getInstance().getMainMouseSource().getCurrentModifiers().isAnyMouseButtonDown();
    proc.auditionSource ({ items[row].type, items[row].ref });
}

void FillList::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    list.selectRow (row);
    loadSelectedIntoPad();
}

void FillList::loadSelectedIntoPad()
{
    const int row = list.getSelectedRow();
    if (row < 0 || row >= items.size()) return;
    const int pad = proc.selectedPad.load();
    proc.setPad (pad, { items[row].type, items[row].ref });
    // si passa al pad dopo, così si riempiono in fila
    proc.selectedPad.store ((pad + 1) % NUM_PADS);
    if (onPadsChanged) onPadsChanged();
}

// ---------------------------------------------------------------- pad
static juce::String padNoteName (int pad)
{
    static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (n[pad % 12]) + "-1";
}

PadGrid::PadGrid (DrPaffettiProcessor& p) : proc (p) { startTimerHz (20); }

juce::Rectangle<int> PadGrid::cell (int i) const
{
    const int cols = 4, rowsN = 3, gap = 10;
    const int w = (getWidth() - gap * (cols - 1)) / cols, h = (getHeight() - gap * (rowsN - 1)) / rowsN;
    return { (i % cols) * (w + gap), (i / cols) * (h + gap), w, h };
}

int PadGrid::padAt (juce::Point<int> pt) const
{
    for (int i = 0; i < NUM_PADS; ++i) if (cell (i).contains (pt)) return i;
    return -1;
}

void PadGrid::paint (juce::Graphics& g)
{
    auto bank = proc.getPads();
    const int sel = proc.selectedPad.load(), playing = proc.getPlayingPad();
    for (int i = 0; i < NUM_PADS; ++i)
    {
        auto c = cell (i);
        const auto src = proc.getPad (i);
        const bool has = src.type != 0;
        juce::String name = bank != nullptr ? bank->names[(size_t) i] : juce::String();
        juce::String st = name.upToFirstOccurrenceOf (" ", false, false);
        if (st == "HIP") st = "HIP HOP";
        const auto col = ! has ? pal::rim : (src.type == 2 ? pal::green : styleColour (st));
        g.setColour (pal::edge); g.fillRoundedRectangle (c.toFloat().translated (0, 4), 6.0f);
        g.setColour (has ? col.withAlpha (i == playing ? 0.9f : 0.28f) : pal::screen);
        g.fillRoundedRectangle (c.toFloat(), 6.0f);
        g.setColour (i == sel ? pal::cream : col.withAlpha (0.8f));
        g.drawRoundedRectangle (c.toFloat().reduced (1.5f), 6.0f, i == sel ? 3.0f : 2.0f);
        auto in = c.reduced (10, 8);
        auto top = in.removeFromTop (16);
        pixelText (g, juce::String (i + 1), top, 9.0f, i == playing ? pal::bg : col, juce::Justification::centredLeft);
        g.setFont (RetroFonts::vt (16.0f)); g.setColour (i == playing ? pal::bg : pal::tan);
        g.drawText (padNoteName (i), top, juce::Justification::centredRight, false);
        if (has && name.isNotEmpty())
        {
            g.setFont (RetroFonts::vt (18.0f)); g.setColour (i == playing ? pal::bg : pal::cream);
            g.drawFittedText (name, in.removeFromTop (40), juce::Justification::topLeft, 2, 0.9f);
            if (auto& prf = bank->pads[(size_t) i]; prf != nullptr)
            {
                g.setColour (i == playing ? pal::bg : pal::aqua);
                g.drawText (lenText ((double) prf->fill.lengthTicks / TPB), in.removeFromBottom (18), juce::Justification::centredLeft, false);
            }
        }
        else if (! has)
        {
            g.setFont (RetroFonts::vt (16.0f)); g.setColour (pal::tan.withAlpha (0.6f));
            g.drawText ("vuoto", in, juce::Justification::centred, false);
        }
        if (i == playing)
        {
            auto bar = c.reduced (8).removeFromBottom (4);
            g.setColour (pal::bg.withAlpha (0.4f)); g.fillRect (bar);
            g.setColour (pal::bg); g.fillRect (bar.withWidth ((int) (bar.getWidth() * proc.getPadProgress())));
        }
    }
}

void PadGrid::mouseDown (const juce::MouseEvent& e)
{
    downPad = padAt (e.getPosition());
    dragging = false;
    if (downPad < 0) return;
    if (e.mods.isPopupMenu())
    {
        proc.selectedPad.store (downPad);
        juce::PopupMenu m;
        m.addItem (1, "Svuota il pad");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this, pad = downPad] (int r) { if (r == 1) proc.setPad (pad, {}); });
        return;
    }
    proc.selectedPad.store (downPad);
    proc.playPad (downPad);
}

void PadGrid::mouseDrag (const juce::MouseEvent& e)
{
    // trascinando un pad fuori dal plugin: il fill come WAV nella traccia di Ableton
    if (dragging || downPad < 0 || e.getDistanceFromDragStart() < 8) return;
    dragging = true;
    auto f = proc.writePadAudio (downPad);
    if (f.existsAsFile()) juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

void PadGrid::mouseUp (const juce::MouseEvent&) { dragging = false; }

// ---------------------------------------------------------------- vista del pad scelto
void PadView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    g.setColour (pal::edge); g.fillRect (r);
    auto scr = r.reduced (5);
    g.setColour (pal::screen); g.fillRect (scr);
    auto in = scr.reduced (12, 8);
    const int pad = proc.selectedPad.load();
    auto bank = proc.getPads();
    auto top = in.removeFromTop (20);
    pixelText (g, "PAD " + juce::String (pad + 1) + "  (" + padNoteName (pad) + ")", top.removeFromLeft (180), 9.0f, pal::yellow);
    if (bank == nullptr || bank->pads[(size_t) pad] == nullptr)
    {
        g.setFont (RetroFonts::vt (18.0f)); g.setColour (pal::tan);
        g.drawText ("Pad vuoto: scegli un fill a sinistra e premi > PAD (o doppio clic)", in, juce::Justification::centred, false);
        return;
    }
    const auto& prf = *bank->pads[(size_t) pad];
    g.setFont (RetroFonts::vt (19.0f)); g.setColour (pal::cream);
    g.drawText (bank->names[(size_t) pad] + "   " + lenText ((double) prf.fill.lengthTicks / TPB) + "   " + juce::String (prf.bpm, 1) + " BPM"
                + (prf.timed.empty() ? juce::String ("   (tuo WAV, messo a tempo)") : juce::String ("   (" + juce::String ((int) prf.timed.size()) + " colpi)")),
                top, juce::Justification::centredLeft, false);
    in.removeFromTop (4);
    // forma d'onda del fill (e un po' di coda)
    const int show = juce::jmin (prf.audio.getNumSamples(), (int) (prf.fillSamples * 1.15));
    const float peak = juce::jmax (0.05f, prf.peak);
    const int cols = juce::jmax (1, in.getWidth() / 2);
    auto wa = in.toFloat();
    const float fillW = wa.getWidth() * (float) prf.fillSamples / (float) juce::jmax (1, show);
    g.setColour (pal::rim.withAlpha (0.3f)); g.fillRect (wa.withWidth (fillW));
    for (int b = 0; b <= prf.fill.lengthTicks / TPB; ++b)
    {
        const float x = wa.getX() + fillW * (float) b / (float) juce::jmax (1, prf.fill.lengthTicks / TPB);
        g.setColour (pal::rim.brighter (0.4f)); g.fillRect (x, wa.getY(), 1.0f, wa.getHeight());
    }
    for (int i = 0; i < cols; ++i)
    {
        const int a = show * i / cols, bb = juce::jmax (a + 1, show * (i + 1) / cols);
        const float m = juce::jmin (1.0f, prf.audio.getMagnitude (a, juce::jmin (bb - a, prf.audio.getNumSamples() - a)) / peak);
        const float x = wa.getX() + wa.getWidth() * (float) i / (float) cols;
        g.setColour ((x - wa.getX()) < fillW ? pal::orange : pal::tan.withAlpha (0.5f));
        g.fillRect (x, wa.getCentreY() - m * wa.getHeight() * 0.48f, 1.5f, m * wa.getHeight() * 0.96f);
    }
    if (proc.getPlayingPad() == pad)
    {
        const float x = wa.getX() + fillW * proc.getPadProgress();
        g.setColour (pal::yellow); g.fillRect (x, wa.getY(), 2.0f, wa.getHeight());
    }
}

// ---------------------------------------------------------------- pagina
FillPage::FillPage (DrPaffettiProcessor& p)
    : proc (p), fillList (p), pads (p), view (p), kitSel (p),
      color (p.apvts, "color", { "CLEAN", "TAPE", "SP-12", "VINYL" }, pal::orange),
      padAuto (p.apvts, "padAuto", { "OFF", "4", "8", "16", "32" }, pal::green),
      padOrder (p.apvts, "padOrder", { "IN FILA", "A CASO" }, pal::green),
      padCrash (p.apvts, "padCrash", { "CRASH + CASSA SULL'UNO" }, pal::red),
      dragAudio (p, true, true), dragMidi (p, false, true), meter (p)
{
    setOpaque (true);
    for (auto* s : { &sBrowser, &sPads, &sSound, &sView }) addAndMakeVisible (s);
    addAndMakeVisible (fillList); addAndMakeVisible (pads); addAndMakeVisible (view); addAndMakeVisible (kitSel);
    for (auto* c : { &color, &padAuto, &padOrder, &padCrash }) addAndMakeVisible (c);
    padAuto.setCellWidth (40);
    const char* ids[6] = { "tight", "drive", "comp", "room", "volume", "cyLevel" };
    const char* ls[6] = { "TIGHT", "DRIVE", "COMP", "ROOM", "VOLUME", "PIATTI" };
    const juce::Colour cs[6] = { pal::yellow, pal::orange, pal::orange, pal::aqua, pal::cream, pal::aqua };
    for (int i = 0; i < 6; ++i) { auto* k = knobs.add (new Knob (p.apvts, ids[i], ls[i], cs[i])); addAndMakeVisible (k); }
    addAndMakeVisible (dragAudio); addAndMakeVisible (dragMidi); addAndMakeVisible (clearB); addAndMakeVisible (meter);
    clearB.onClick = [this] { proc.setPad (proc.selectedPad.load(), {}); };
    startTimerHz (4);
}

void FillPage::timerCallback()
{
    auto t = juce::String (proc.getHostBpm(), 1) + " BPM";
    if (t != bpmText) { bpmText = t; repaint (getLocalBounds().removeFromTop (60)); }
}

void FillPage::paint (juce::Graphics& g)
{
    g.fillAll (pal::body);
    g.setColour (juce::Colours::black.withAlpha (0.06f));
    for (int y = 0; y < getHeight(); y += 4) g.fillRect (0, y, getWidth(), 1);
    auto head = getLocalBounds().removeFromTop (60).reduced (16, 8);
    drawDoctor (g, head.getX(), head.getY() + 2, 4);
    auto t = head.withTrimmedLeft (62);
    pixelText (g, "DR. PAFFETTI", t.removeFromTop (26), 20.0f, pal::yellow);
    pixelText (g, juce::String ("FILL MACHINE  -  BLACK LOOPS  -  v") + DRP_VERSION, t, 7.0f, pal::tan);
    auto right = getLocalBounds().removeFromTop (60).reduced (16, 12).removeFromRight (240);
    g.setFont (RetroFonts::vt (24.0f)); g.setColour (pal::aqua);
    g.drawText (bpmText, right.removeFromLeft (120), juce::Justification::centredRight, false);
    g.setFont (RetroFonts::vt (16.0f)); g.setColour (pal::tan);
    g.drawText ("Clic su un fill = lo ascolti  |  doppio clic o > PAD = sul pad scelto  |  note C-1...B-1 = pad 1-12  |  trascina un pad nella traccia = WAV",
                getLocalBounds().removeFromBottom (24).reduced (16, 0), juce::Justification::centredLeft, false);
}

void FillPage::paintOverChildren (juce::Graphics& g)
{
    pixelText (g, "KIT", { kitSel.getX(), kitSel.getY() - 16, 120, 14 }, 6.5f, pal::cream);
    pixelText (g, "COLORE", { color.getX(), color.getY() - 16, 120, 14 }, 6.5f, pal::cream);
    pixelText (g, "AUTO OGNI ... BATTUTE", { padAuto.getX(), padAuto.getY() - 16, 240, 14 }, 6.5f, pal::cream);
}

void FillPage::resized()
{
    const int m = 14, top = 66, hMain = 470;
    sBrowser.setBounds (m, top, 440, hMain);
    fillList.setBounds (sBrowser.getBounds().reduced (12, 0).withTrimmedTop (30).withTrimmedBottom (10));
    sPads.setBounds (m + 452, top, 500, hMain);
    {
        auto r = sPads.getBounds().reduced (12, 0).withTrimmedTop (30).withTrimmedBottom (10);
        auto bottom = r.removeFromBottom (48);
        pads.setBounds (r.withTrimmedBottom (8));
        dragAudio.setBounds (bottom.removeFromLeft (180));
        bottom.removeFromLeft (8);
        dragMidi.setBounds (bottom.removeFromLeft (170));
        bottom.removeFromLeft (8);
        clearB.setBounds (bottom.reduced (0, 6));
    }
    sSound.setBounds (m + 964, top, getWidth() - (m + 964) - m, hMain);
    {
        auto r = sSound.getBounds().reduced (12, 0).withTrimmedTop (48);
        kitSel.setBounds (r.removeFromTop (26));
        r.removeFromTop (24);
        color.setBounds (r.getX(), r.getY(), color.preferredWidth(), 22);
        r.removeFromTop (34);
        const int kw = r.getWidth() / 3;
        for (int i = 0; i < 6; ++i) knobs[i]->setBounds (r.getX() + (i % 3) * kw + (kw - 70) / 2, r.getY() + (i / 3) * 84, 70, 80);
        r.removeFromTop (176);
        padCrash.setBounds (r.getX(), r.getY(), padCrash.preferredWidth(), 22);
        r.removeFromTop (48);
        padAuto.setBounds (r.getX(), r.getY(), padAuto.preferredWidth(), 22);
        r.removeFromTop (28);
        padOrder.setBounds (r.getX(), r.getY(), padOrder.preferredWidth(), 22);
        meter.setBounds (r.getX(), sSound.getBottom() - 34, r.getWidth(), 20);
    }
    sView.setBounds (m, top + hMain + 10, getWidth() - 2 * m, getHeight() - (top + hMain + 10) - 30);
    view.setBounds (sView.getBounds().reduced (4));
}

// ---------------------------------------------------------------- radice con le due pagine
RootPanel::RootPanel (DrPaffettiProcessor& p) : fillPage (p), genPage (p)
{
    addAndMakeVisible (fillPage);
    addChildComponent (genPage);
    addAndMakeVisible (tabFill);
    addAndMakeVisible (tabGen);
    tabFill.onClick = [this] { show (0); };
    tabGen.onClick = [this] { show (1); };
    show (0);
}

void RootPanel::show (int page)
{
    fillPage.setVisible (page == 0);
    genPage.setVisible (page == 1);
    tabFill.lit = page == 0; tabGen.lit = page == 1;
    tabFill.repaint(); tabGen.repaint();
}

void RootPanel::resized()
{
    fillPage.setBounds (getLocalBounds());
    genPage.setBounds (getLocalBounds());
    tabFill.setBounds (560, 12, 160, 36);
    tabGen.setBounds (730, 12, 160, 36);
}
