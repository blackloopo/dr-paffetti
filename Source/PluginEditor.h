#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

namespace pal
{
    const juce::Colour bg       { 0xff1a0f08 };
    const juce::Colour body     { 0xff3a2312 };
    const juce::Colour panel    { 0xff2b1a0e };
    const juce::Colour edge     { 0xff120a05 };
    const juce::Colour rim      { 0xff4a2c15 };
    const juce::Colour yellow   { 0xffF6C445 };
    const juce::Colour orange   { 0xffF08A24 };
    const juce::Colour red      { 0xffD9531E };
    const juce::Colour aqua     { 0xff7fe0d6 };
    const juce::Colour green    { 0xff9CCC52 };
    const juce::Colour cream    { 0xfff3dfc0 };
    const juce::Colour tan      { 0xffc9a37a };
    const juce::Colour screen   { 0xff1f0e05 };
}

struct RetroFonts
{
    static juce::Font pixel (float h);
    static juce::Font vt (float h);
};

class RetroLNF : public juce::LookAndFeel_V4
{
public:
    RetroLNF();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
};

class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& s, const juce::String& paramId, const juce::String& label, juce::Colour c = pal::yellow);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;
private:
    juce::String label;
    juce::Colour colour;
    juce::RangedAudioParameter* param;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

// fila di pulsantini a pixel legata a un parametro (scelta, oppure on/off con una sola etichetta)
class PixelChoice : public juce::Component
{
public:
    PixelChoice (juce::AudioProcessorValueTreeState& s, const juce::String& paramId, juce::StringArray labels, juce::Colour on = pal::aqua);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int preferredWidth() const;
    void setCellWidth (int w) { cellW = w; }
private:
    int widthOf (int i) const;
    juce::StringArray labels; int current = 0, cellW = 0;
    juce::Colour onColour;
    std::unique_ptr<juce::ParameterAttachment> att;
    juce::RangedAudioParameter* param;
};

class PixelButton : public juce::Button
{
public:
    PixelButton (const juce::String& t, juce::Colour c, float fontSize = 9.0f) : juce::Button (t), colour (c), fs (fontSize) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
    bool lit = false;
private:
    juce::Colour colour; float fs;
};

class Section : public juce::Component
{
public:
    Section (const juce::String& t, juce::Colour c) : title (t), colour (c) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
    juce::String title; juce::Colour colour;
};

// i 12 tipi di fill
class TypeGrid : public juce::Component
{
public:
    explicit TypeGrid (juce::AudioProcessorValueTreeState&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    juce::Rectangle<int> cell (int i) const;
    int current = 0;
    std::unique_ptr<juce::ParameterAttachment> att;
};

// schermo: il fill disegnato sulla griglia + forma d'onda + cursore
class FillScreen : public juce::Component, private juce::Timer
{
public:
    explicit FillScreen (DrPaffettiProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    void timerCallback() override;
    DrPaffettiProcessor& proc;
    uint32_t seenSerial = 0;
    float lastTick = -2.0f;
    juce::Array<int> rows;
    juce::Rectangle<int> gridArea, labelArea;
    juce::Path wave;
    void rebuild (const drp::RenderedFill&);
};

// tessera da trascinare in Ableton (MIDI o audio)
class DragTile : public juce::Component
{
public:
    DragTile (DrPaffettiProcessor& p, bool audio, bool pads = false) : proc (p), isAudio (audio), forPads (pads) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
private:
    DrPaffettiProcessor& proc;
    bool isAudio, forPads, hover = false, dragging = false;
    juce::String status;
    juce::File makeFile();
};

class Meter : public juce::Component, private juce::Timer
{
public:
    explicit Meter (DrPaffettiProcessor& p) : proc (p) { startTimerHz (30); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { repaint(); }
    DrPaffettiProcessor& proc;
};

// selettore del kit: < NOME > (clic sul nome = elenco)
class KitSelector : public juce::Component, private juce::Timer
{
public:
    explicit KitSelector (DrPaffettiProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    void timerCallback() override { repaint(); }
    void step (int d);
    DrPaffettiProcessor& proc;
};

// pannello dei tuoi campioni (si apre sopra lo schermo)
class SamplesPanel : public juce::Component, private juce::Timer
{
public:
    explicit SamplesPanel (DrPaffettiProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void()> onClose;
private:
    void timerCallback() override;
    juce::Rectangle<int> cell (int slot) const;
    DrPaffettiProcessor& proc;
    PixelButton addB { "ADD FOLDER", pal::green, 8.0f }, kitB { "NEW KIT", pal::yellow, 8.0f }, closeB { "CLOSE", pal::orange, 8.0f };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> grid;
    int lastDone = -1, lastSize = -1;
};

class MainPanel : public juce::Component, private juce::Timer
{
public:
    explicit MainPanel (DrPaffettiProcessor&);
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    static constexpr int W = 1260, H = 744;
private:
    void timerCallback() override;
    DrPaffettiProcessor& proc;
    Section sType { "FILL TYPE", pal::yellow }, sScreen { "", pal::yellow }, sShape { "SHAPE", pal::orange }, sMix { "FILL MIX", pal::yellow },
            sMaster { "MASTER", pal::cream }, sKey { "KEY + AUTO", pal::aqua }, sSn { "SNARE / CLAP", pal::yellow },
            sTm { "TOMS / PERC", pal::orange }, sCy { "CYMBALS", pal::aqua }, sKk { "KICK", pal::cream };
    TypeGrid typeGrid;
    FillScreen screen;
    juce::OwnedArray<Knob> knobs;
    std::array<Knob*, 6> shapeK {}; std::array<Knob*, 5> mixK {}; std::array<Knob*, 5> masterK {}; std::array<Knob*, 16> soundK {};
    PixelChoice length, color, key, scale, autoFill, crash1, revCrash, lock;
    KitSelector kitSel;
    PixelButton samplesB { "MY SAMPLES", pal::green, 7.0f };
    SamplesPanel samples;
    PixelButton newB { "NEW FILL", pal::yellow, 12.0f }, playB { "PLAY", pal::green, 10.0f }, randB { "RANDOM", pal::orange, 10.0f };
    DragTile dragMidi, dragAudio;
    Meter meter;
    juce::String bpmText;
};

// ======================= pagina FILL (fill pronti e pad) =======================
void drpText (juce::Graphics&, const juce::String&, juce::Rectangle<int>, float size, juce::Colour, juce::Justification = juce::Justification::centredLeft);

struct FillItem { int type = 1; juce::String ref, name, len, kind; };

class FillList : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    explicit FillList (DrPaffettiProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh();
    void loadSelectedIntoPad();
    std::function<void()> onPadsChanged;
private:
    int getNumRows() override { return items.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int lastRowSelected) override;
    void timerCallback() override;
    juce::Rectangle<int> styleCell (int i) const;
    juce::Rectangle<int> lenCell (int i) const;
    DrPaffettiProcessor& proc;
    juce::ListBox list;
    juce::Array<FillItem> items;
    int style = 0, len = 0, lastUserCount = -1, lastAuditioned = -1;
    bool justSelected = false;
    PixelButton toPadB { "> PAD", pal::yellow, 8.0f }, addB { "ADD FOLDER", pal::green, 7.0f };
    std::unique_ptr<juce::FileChooser> chooser;
};

class PadGrid : public juce::Component, private juce::Timer
{
public:
    explicit PadGrid (DrPaffettiProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    void timerCallback() override { repaint(); }
    juce::Rectangle<int> cell (int i) const;
    int padAt (juce::Point<int>) const;
    DrPaffettiProcessor& proc;
    bool dragging = false; int downPad = -1;
};

class PadView : public juce::Component, private juce::Timer
{
public:
    explicit PadView (DrPaffettiProcessor& p) : proc (p) { startTimerHz (30); setOpaque (true); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { repaint(); }
    DrPaffettiProcessor& proc;
};

class FillPage : public juce::Component, private juce::Timer
{
public:
    explicit FillPage (DrPaffettiProcessor&);
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    DrPaffettiProcessor& proc;
    Section sBrowser { "FILL PRONTI", pal::yellow }, sPads { "PADS  -  note C-1 ... B-1", pal::orange }, sSound { "SUONO", pal::aqua }, sView { "", pal::yellow };
    FillList fillList;
    PadGrid pads;
    PadView view;
    KitSelector kitSel;
    PixelChoice color, padAuto, padOrder, padCrash;
    juce::OwnedArray<Knob> knobs;
    DragTile dragAudio, dragMidi;
    PixelButton clearB { "CLEAR PAD", pal::red, 7.0f };
    Meter meter;
    juce::String bpmText;
};

class RootPanel : public juce::Component
{
public:
    explicit RootPanel (DrPaffettiProcessor&);
    void resized() override;
    MainPanel& gen() { return genPage; }
private:
    void show (int page);
    FillPage fillPage;
    MainPanel genPage;
    PixelButton tabFill { "FILL PRONTI", pal::yellow, 8.0f }, tabGen { "GENERATORE", pal::orange, 8.0f };
};

class DrPaffettiEditor : public juce::AudioProcessorEditor
{
public:
    explicit DrPaffettiEditor (DrPaffettiProcessor&);
    ~DrPaffettiEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    MainPanel& getPanel() { return root.gen(); }
    RootPanel& getRoot() { return root; }
private:
    RetroLNF lnf;
    RootPanel root;
    juce::ComponentBoundsConstrainer constrainer;
};
