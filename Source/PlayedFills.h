#pragma once
// Fill suonati da batteristi veri (Groove MIDI Dataset, Google LLC, CC BY 4.0), solo stili adatti alla house.
#include "FillGenerator.h"
#include <juce_core/juce_core.h>

namespace drp
{
struct PlayedFill
{
    juce::String id, style, sub, kind, drummer;
    int bpm = 120, beats = 4;
    struct Ev { float beat; int voice; float vel; };
    std::vector<Ev> ev;
    juce::String displayName() const;   // es. "FUNK 012  shuffle"
};

class PlayedFillLibrary
{
public:
    void loadFromJson (const juce::var& root);
    int size() const { return (int) fills.size(); }
    const PlayedFill* get (int i) const { return i >= 0 && i < size() ? &fills[(size_t) i] : nullptr; }
    int indexOf (const juce::String& id) const;
    static const juce::StringArray& styles();   // filtri del browser

    // fill pronto da suonare: TIGHT avvicina i colpi alla griglia (sedicesimi con lo swing del batterista, o terzine)
    static Fill toFill (const PlayedFill& pf, float tight, bool crashOn1, bool kickOn1);

private:
    std::vector<PlayedFill> fills;
};
} // namespace drp
