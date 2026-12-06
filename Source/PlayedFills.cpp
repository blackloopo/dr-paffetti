#include "PlayedFills.h"
#include <cmath>

namespace drp
{
juce::String PlayedFill::displayName() const
{
    auto num = id.fromLastOccurrenceOf ("-", false, false);
    juce::String s = style + " " + num;
    if (sub.isNotEmpty() && sub.toLowerCase() != style.toLowerCase().removeCharacters (" ")) s << "  " << sub.toLowerCase();
    return s;
}

const juce::StringArray& PlayedFillLibrary::styles()
{
    static juce::StringArray s { "ALL", "FUNK", "AFRO", "LATIN", "SOUL", "NOLA", "HIP HOP", "GOSPEL", "MY FILLS" };
    return s;
}

void PlayedFillLibrary::loadFromJson (const juce::var& root)
{
    fills.clear();
    if (auto* arr = root.getProperty ("fills", {}).getArray())
        for (auto& f : *arr)
        {
            PlayedFill p;
            p.id = f.getProperty ("id", {}).toString(); p.style = f.getProperty ("style", {}).toString();
            p.sub = f.getProperty ("sub", {}).toString(); p.kind = f.getProperty ("kind", {}).toString();
            p.drummer = f.getProperty ("drummer", {}).toString();
            p.bpm = (int) f.getProperty ("bpm", 120); p.beats = (int) f.getProperty ("beats", 4);
            if (auto* ev = f.getProperty ("ev", {}).getArray())
                for (auto& e : *ev) p.ev.push_back ({ (float) (double) e[0], (int) e[1], (float) (double) e[2] });
            if (! p.ev.empty()) fills.push_back (std::move (p));
        }
}

int PlayedFillLibrary::indexOf (const juce::String& id) const
{
    for (int i = 0; i < size(); ++i) if (fills[(size_t) i].id == id) return i;
    return -1;
}

Fill PlayedFillLibrary::toFill (const PlayedFill& pf, float tight, bool crashOn1, bool kickOn1)
{
    Fill f;
    f.lengthTicks = pf.beats * TPB;
    // griglia del fill: terzine o sedicesimi, e quanto swing ha il batterista sui sedicesimi in levare
    double err16 = 0, err12 = 0, sw = 0; int nsw = 0;
    for (auto& e : pf.ev)
    {
        const double b = e.beat;
        err16 += std::abs (b - std::round (b * 4) / 4);
        err12 += std::abs (b - std::round (b * 3) / 3);
        const int k = (int) std::round (b * 4);
        if (k % 2 != 0) { sw += b * 4 - k; ++nsw; }
    }
    const bool triplets = err12 < err16 * 0.75;
    const double swing = nsw > 2 ? juce::jlimit (0.0, 0.33, sw / nsw) : 0.0;
    auto grid = [&] (double b) -> double
    {
        if (triplets) return std::round (b * 3) / 3;
        const double shift = (std::fmod (std::floor (b * 4), 2.0) == 1.0) ? swing / 4 : 0.0;
        const int k = (int) std::round ((b - shift) * 4);
        return k / 4.0 + ((k % 2 != 0) ? swing / 4 : 0.0);
    };
    for (auto& e : pf.ev)
    {
        FillEvent fe;
        fe.beat = (float) juce::jmax (0.0, (double) e.beat + (grid (e.beat) - e.beat) * (double) tight);
        fe.voice = e.voice; fe.vel = e.vel;
        fe.tick = juce::jlimit (0, f.lengthTicks - 1, (int) std::round (fe.beat * TPB));
        f.events.push_back (fe);
    }
    if (crashOn1)
    {
        FillEvent c; c.tick = f.lengthTicks; c.voice = CRASH; c.vel = 0.72f; c.post = true; f.events.push_back (c);
        if (kickOn1) { FillEvent k = c; k.voice = KICK; k.vel = 0.85f; f.events.push_back (k); }
    }
    return f;
}
} // namespace drp
