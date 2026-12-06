#pragma once
// "Stampa" un fill in audio: swing, humanize, stutter / reverse, crash, sweep, uscita.
#include "FillGenerator.h"
#include <memory>

namespace drp
{
struct RenderSettings
{
    SoundSettings sound;
    MasterSettings master;
    float swing = 0.0f;       // 0..1  (50% .. 75%)
    float humanize = 0.2f;    // 0..1
    float sweep = 0.0f;       // filtro passa-alto che sale durante il fill
    float groove = 0.5f;      // volume del groove di ascolto
    double bpm = 124.0, sampleRate = 48000.0;
    bool makePreview = true;  // loop di ascolto del generatore
};

struct TimedEvent
{
    double samplePos;         // dall'inizio del fill
    FillEvent ev;
};

struct RenderedFill
{
    juce::AudioBuffer<float> audio;     // fill + coda
    juce::AudioBuffer<float> preview;   // groove + fill in loop (per il tasto PLAY)
    int fillSamples = 0;
    int previewFillStart = 0;           // dove parte il fill dentro il loop di ascolto
    double bpm = 124.0, sampleRate = 48000.0;
    Fill fill;
    std::vector<TimedEvent> timed;      // posizioni reali (con swing e humanize), per MIDI e schermo
    int revCrashSamples = 0;
    SoundSettings sound;                // contiene anche il kit (resta vivo finché serve)
    MasterSettings master;
    float peak = 0.0f;
    uint32_t serial = 0;
};

class Renderer
{
public:
    static double samplesPerTick (const RenderSettings& s) { return 60.0 / s.bpm * s.sampleRate / TPB; }

    // tempo in campioni di un tick con lo swing (i sedicesimi dispari vengono ritardati)
    static double swungTicks (int tick, float swing)
    {
        const int in8 = ((tick % 4) + 4) % 4;
        const double base = (double) (tick - in8);
        const double s2 = 4.0 * (0.5 + 0.25 * (double) swing);   // posizione del sedicesimo in levare (2 = dritto)
        const double x = (double) in8;
        const double m = x <= 2.0 ? x * (s2 / 2.0) : s2 + (x - 2.0) * ((4.0 - s2) / 2.0);
        return base + m;
    }

    static std::vector<TimedEvent> timeEvents (const Fill& f, const RenderSettings& s, uint32_t seed)
    {
        Rng r; r.seed (seed * 1664525u + 1013904223u);
        const double spt = samplesPerTick (s);
        std::vector<TimedEvent> out;
        for (auto e : f.events)
        {
            double pos = e.post ? (double) e.tick * spt : swungTicks (e.tick, s.swing) * spt;
            if (e.beat >= 0.0f) pos = (double) e.beat * TPB * spt;          // suonato da un batterista: così com'è
            pos += e.offsetMs * 0.001 * s.sampleRate;
            if (! e.post && e.tick > 0 && e.beat < 0.0f)
            {
                pos += r.bipolar() * s.humanize * 0.007 * s.sampleRate;
                e.vel = juce::jlimit (0.05f, 1.0f, e.vel * (1.0f + r.bipolar() * s.humanize * 0.25f));
            }
            out.push_back ({ juce::jmax (0.0, pos), e });
        }
        std::stable_sort (out.begin(), out.end(), [] (const TimedEvent& a, const TimedEvent& b) { return a.samplePos < b.samplePos; });
        return out;
    }

    static std::unique_ptr<RenderedFill> render (const Fill& f, const RenderSettings& s, uint32_t humanSeed)
    {
        auto rf = std::make_unique<RenderedFill>();
        rf->fill = f; rf->bpm = s.bpm; rf->sampleRate = s.sampleRate;
        const double sr = s.sampleRate, spt = samplesPerTick (s);
        rf->fillSamples = (int) std::round (f.lengthTicks * spt);
        const int tail = (int) (sr * 3.4);
        const int total = rf->fillSamples + tail;
        rf->timed = timeEvents (f, s, humanSeed);

        DrumEngine eng; eng.prepare (sr); eng.setSound (s.sound);
        rf->revCrashSamples = eng.reverseCrashLength();
        rf->sound = s.sound; rf->master = s.master;

        // zone REVERSE: i colpi lì dentro si stampano a parte e poi si girano
        auto inReverse = [&f] (const FillEvent& e) -> int
        {
            if (e.post) return -1;
            for (int i = 0; i < (int) f.fx.size(); ++i)
                if (f.fx[(size_t) i].kind == FxOp::REVERSE && e.tick >= f.fx[(size_t) i].startTick && e.tick < f.fx[(size_t) i].endTick) return i;
            return -1;
        };

        juce::AudioBuffer<float> A (2, total); A.clear();
        std::vector<TimedEvent> main, post;
        std::vector<std::vector<TimedEvent>> rev (f.fx.size());
        for (auto& te : rf->timed)
        {
            if (te.ev.post) post.push_back (te);
            else if (int ri = inReverse (te.ev); ri >= 0) rev[(size_t) ri].push_back (te);
            else main.push_back (te);
        }
        renderEvents (eng, main, A, 0);

        // ---- stutter ----
        for (auto& op : f.fx)
        {
            if (op.kind != FxOp::STUTTER) continue;
            juce::AudioBuffer<float> src (A);
            const int s0 = (int) std::round (op.startTick * spt), s1 = juce::jmin (total, (int) std::round (op.endTick * spt));
            const int srcStart = (int) std::round ((op.sourceTick >= 0 ? op.sourceTick : op.startTick) * spt);
            const int slice = juce::jmax (32, (int) std::round (op.sliceTicks * spt));
            const int fade = juce::jmin (slice / 4, (int) (sr * 0.0015));
            for (int x = s0; x < s1; ++x)
            {
                const int j = (x - s0) % slice;
                double rate = 1.0;
                if (op.pitchUp) rate = std::pow (2.0, (7.0 / 12.0) * (double) x / (double) juce::jmax (1, rf->fillSamples));
                const double rp = srcStart + j * rate;
                const int i0 = (int) rp; const float fr = (float) (rp - i0);
                float g = 1.0f;
                if (j < fade) g = (float) j / (float) fade;
                else if (j > slice - fade) g = (float) (slice - j) / (float) fade;
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float a = i0 < total ? src.getSample (ch, i0) : 0.0f, b = i0 + 1 < total ? src.getSample (ch, i0 + 1) : 0.0f;
                    A.setSample (ch, x, (a + (b - a) * fr) * g);
                }
            }
            // dopo lo stutter, quello che c'era si riprende senza scatti
            const int fo = juce::jmin (total - s1, (int) (sr * 0.004));
            for (int k = 0; k < fo; ++k)
                for (int ch = 0; ch < 2; ++ch) A.setSample (ch, s1 + k, A.getSample (ch, s1 + k) * (float) k / (float) fo);
        }

        // ---- reverse ----
        for (size_t i = 0; i < f.fx.size(); ++i)
        {
            const auto& op = f.fx[i];
            if (op.kind != FxOp::REVERSE || rev[i].empty()) continue;
            const int s0 = (int) std::round (op.startTick * spt), s1 = (int) std::round (op.endTick * spt);
            const int blen = s1 + (int) (sr * 1.2);
            juce::AudioBuffer<float> B (2, blen); B.clear();
            DrumEngine e2; e2.prepare (sr); e2.setSound (s.sound);
            renderEvents (e2, rev[i], B, 0);
            const int firstX = juce::jmax (0, s0 + s1 - (blen - 1));
            const int fadeIn = (int) (sr * 0.04);
            for (int x = firstX; x < s1; ++x)
            {
                const int src = s0 + s1 - x;
                if (src < 0 || src >= blen) continue;
                float g = juce::jmin (1.0f, (float) (x - firstX) / (float) fadeIn);
                const int toEnd = s1 - x;
                if (toEnd < 96) g *= (float) toEnd / 96.0f;       // finisce pulito sul colpo
                for (int ch = 0; ch < 2; ++ch) A.addSample (ch, x, B.getSample (ch, src) * g);
            }
        }

        // ---- sweep: passa-alto che sale durante il fill ----
        if (s.sweep > 0.001f)
        {
            Biquad hl, hr;
            const int endS = juce::jmin (total, rf->fillSamples + (int) (sr * 0.03));
            for (int x = 0; x < endS; x += 32)
            {
                float prog = juce::jlimit (0.0f, 1.0f, (float) x / (float) rf->fillSamples);
                float fc = 20.0f * std::pow ((20.0f + s.sweep * 900.0f) / 20.0f, prog * prog);
                if (x > rf->fillSamples) fc = 20.0f;
                hl.set (1, sr, fc, 0.75); hr.set (1, sr, fc, 0.75);
                const int n = juce::jmin (32, endS - x);
                auto* L = A.getWritePointer (0, x); auto* R = A.getWritePointer (1, x);
                for (int k = 0; k < n; ++k) { L[k] = hl.process (L[k]); R[k] = hr.process (R[k]); }
            }
        }

        // ---- crash sull'uno e crash al contrario ----
        {
            DrumEngine e3; e3.prepare (sr); e3.setSound (s.sound);
            juce::AudioBuffer<float> C (2, total); C.clear();
            std::vector<TimedEvent> normal;
            for (auto te : post)
            {
                if (te.ev.voice == REVCRASH)
                {
                    // il crash al contrario deve finire esattamente sul colpo
                    const double start = te.samplePos - rf->revCrashSamples;
                    if (start >= 0) { te.samplePos = start; normal.push_back (te); }
                    else
                    {
                        if (auto* v = e3.trigger (REVCRASH, te.ev.vel)) v->skip ((int) -start);
                    }
                }
                else normal.push_back (te);
            }
            std::stable_sort (normal.begin(), normal.end(), [] (auto& a, auto& b) { return a.samplePos < b.samplePos; });
            renderEvents (e3, normal, C, 0);
            for (int ch = 0; ch < 2; ++ch) A.addFrom (ch, 0, C, ch, 0, total);
        }

        // ---- uscita ----
        MasterChain mc; mc.prepare (sr, 512);
        MasterSettings m = s.master; m.volume = 1.0f;
        for (int x = 0; x < total; x += 512) mc.process (A, x, juce::jmin (512, total - x), m);

        // margine e limitatore morbido: tom + cassa + crash insieme non devono andare oltre -1 dB
        A.applyGain (0.8f);
        softLimit (A);

        // taglia la coda silenziosa
        int end = total;
        while (end > rf->fillSamples + 256 && A.getMagnitude (end - 256, 256) < 0.0003f) end -= 256;
        rf->audio.setSize (2, end);
        for (int ch = 0; ch < 2; ++ch) rf->audio.copyFrom (ch, 0, A, ch, 0, end);
        for (int k = 0; k < 256 && k < end; ++k)
            for (int ch = 0; ch < 2; ++ch) rf->audio.setSample (ch, end - 1 - k, rf->audio.getSample (ch, end - 1 - k) * (float) k / 256.0f);
        rf->peak = rf->audio.getMagnitude (0, end);

        if (s.makePreview) renderPreview (*rf, s, f);
        return rf;
    }

public:
    static void softLimit (juce::AudioBuffer<float>& b, float th = 0.7f, float ceil = 0.89f)
    {
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            auto* d = b.getWritePointer (ch);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const float a = std::abs (d[i]);
                if (a > th) d[i] = std::copysign (th + (ceil - th) * std::tanh ((a - th) / (ceil - th)), d[i]);
            }
        }
    }
private:
    static void renderEvents (DrumEngine& eng, const std::vector<TimedEvent>& evs, juce::AudioBuffer<float>& out, int offset)
    {
        const int total = out.getNumSamples();
        auto* L = out.getWritePointer (0); auto* R = out.getWritePointer (1);
        int pos = 0; size_t i = 0;
        while (pos < total)
        {
            int next = total;
            if (i < evs.size()) next = juce::jlimit (pos, total, (int) std::round (evs[i].samplePos) + offset);
            if (next > pos) { eng.render (L + pos, R + pos, next - pos); pos = next; }
            while (i < evs.size() && (int) std::round (evs[i].samplePos) + offset <= pos)
            {
                eng.trigger (evs[i].ev.voice, evs[i].ev.vel, evs[i].ev.semis);
                ++i;
            }
            if (i >= evs.size() && next == total) break;
        }
    }

    // loop di ascolto: groove house (cassa dritta, charleston in levare, clap sul 2 e 4) e il fill alla fine
    static void renderPreview (RenderedFill& rf, const RenderSettings& s, const Fill& f)
    {
        const double sr = s.sampleRate, spb = 60.0 / s.bpm * sr;
        const int fillBeats = f.lengthTicks / TPB;
        const int loopBeats = fillBeats <= 4 ? 8 : 16;
        const int loopLen = (int) std::round (loopBeats * spb);
        const int fillStartBeat = loopBeats - fillBeats;
        rf.previewFillStart = (int) std::round (fillStartBeat * spb);
        juce::AudioBuffer<float> P (2, loopLen + (int) (sr * 2)); P.clear();
        if (s.groove > 0.001f)
        {
            SoundSettings ss = s.sound;
            DrumEngine e; e.prepare (sr); e.setSound (ss);
            std::vector<TimedEvent> g;
            const float gl = 0.7f;
            auto at = [&] (double beat, int v, float vel) { FillEvent fe; fe.voice = v; fe.vel = vel * s.groove * gl; g.push_back ({ beat * spb, fe }); };
            for (int b = 0; b < loopBeats; ++b)
            {
                at (b, KICK, 0.95f);
                const bool inFill = b >= fillStartBeat;
                if (! inFill)
                {
                    at (b + 0.5, OH, 0.5f);
                    at (b + Renderer::swungTicks (2, s.swing) / TPB, CH, 0.3f);
                    at (b + Renderer::swungTicks (6, s.swing) / TPB, CH, 0.3f);
                    // backbeat: rullante con i kit acustici, clap con le drum machine
                    const bool acoustic = s.sound.kit != nullptr && s.sound.kit->isAcoustic();
                    if (b % 2 == 1) at (b, acoustic ? SNARE : CLAP, acoustic ? 0.8f : 0.75f);
                }
            }
            std::stable_sort (g.begin(), g.end(), [] (auto& a, auto& b) { return a.samplePos < b.samplePos; });
            renderEvents (e, g, P, 0);
            MasterChain mc; mc.prepare (sr, 512);
            MasterSettings m = s.master; m.volume = 1.0f;
            for (int x = 0; x < P.getNumSamples(); x += 512) mc.process (P, x, juce::jmin (512, P.getNumSamples() - x), m);
        }
        // coda del groove che sfora: torna all'inizio del loop
        rf.preview.setSize (2, loopLen); rf.preview.clear();
        for (int ch = 0; ch < 2; ++ch)
        {
            rf.preview.copyFrom (ch, 0, P, ch, 0, loopLen);
            const int extra = P.getNumSamples() - loopLen;
            rf.preview.addFrom (ch, 0, P, ch, loopLen, juce::jmin (extra, loopLen));
            // il fill (e la sua coda, che cade sull'uno del giro dopo)
            for (int x = 0; x < rf.audio.getNumSamples(); ++x)
            {
                int dst = (rf.previewFillStart + x) % loopLen;
                rf.preview.addSample (ch, dst, rf.audio.getSample (ch, x));
            }
        }
        softLimit (rf.preview);
    }
};
} // namespace drp
