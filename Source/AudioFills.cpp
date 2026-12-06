#include "AudioFills.h"

namespace drp
{
void AudioFills::estimateTempo (const juce::String& fileName, double durationSec, double& bpm, double& beats)
{
    bpm = 0;
    // un numero tra 70 e 180 nel nome (meglio se vicino a "bpm")
    juce::String num;
    auto lower = fileName.toLowerCase();
    for (int i = 0; i <= lower.length(); ++i)
    {
        const juce::juce_wchar c = i < lower.length() ? lower[i] : (juce::juce_wchar) ' ';
        if (juce::CharacterFunctions::isDigit (c)) { num += c; continue; }
        if (num.isNotEmpty())
        {
            const int v = num.getIntValue();
            const bool nearBpm = lower.substring (i, i + 4).trim().startsWith ("bpm") || lower.substring (juce::jmax (0, i - num.length() - 4), i - num.length()).contains ("bpm");
            if (v >= 70 && v <= 180 && (nearBpm || bpm == 0)) bpm = v;
            num.clear();
        }
    }
    if (bpm > 0)
    {
        beats = juce::jmax (1.0, std::round (durationSec * bpm / 60.0 * 2.0) / 2.0);   // a mezzo battito
        // un fill sta di solito in 2, 4 o 8 battiti: se ci siamo vicini si arrotonda
        for (double b : { 2.0, 4.0, 8.0, 16.0 }) if (std::abs (beats - b) <= 0.5) beats = b;
        return;
    }
    // dalla durata: 2, 4, 8 o 16 battiti, il tempo più vicino a 122 tra 85 e 150
    double best = 0, bestBeats = 4, bestDist = 1e9;
    for (double b : { 2.0, 4.0, 8.0, 16.0 })
    {
        const double t = b * 60.0 / juce::jmax (0.1, durationSec);
        if (t < 85 || t > 150) continue;
        if (std::abs (t - 122) < bestDist) { bestDist = std::abs (t - 122); best = t; bestBeats = b; }
    }
    if (best == 0) { bestBeats = 4; best = 4 * 60.0 / juce::jmax (0.1, durationSec); }
    bpm = best; beats = bestBeats;
}

std::vector<int> AudioFills::detectOnsets (const Sample& s)
{
    // inviluppo della parte acuta a finestre da 5 ms, un colpo = salita netta
    const int n = s.data.getNumSamples(), hop = juce::jmax (1, (int) (s.sampleRate * 0.005));
    std::vector<float> env;
    float prevX = 0, y = 0;
    const float a = std::exp (-2.0f * juce::MathConstants<float>::pi * 300.0f / (float) s.sampleRate);
    float acc = 0; int cnt = 0;
    for (int i = 0; i < n; ++i)
    {
        float x = 0; for (int c = 0; c < s.data.getNumChannels(); ++c) x += s.data.getSample (c, i);
        y = a * (y + x - prevX); prevX = x;
        acc += y * y;
        if (++cnt == hop) { env.push_back (std::sqrt (acc / hop)); acc = 0; cnt = 0; }
    }
    float mx = 0; for (auto e : env) mx = juce::jmax (mx, e);
    std::vector<int> on { 0 };
    int last = -100;
    for (size_t i = 1; i < env.size(); ++i)
    {
        const float prev = env[i - 1] + mx * 0.01f;
        if (env[i] > prev * 1.8f && env[i] > mx * 0.08f && (int) i - last > 12)   // almeno 60 ms tra due colpi
        {
            const int pos = juce::jmax (0, (int) (i - 1) * hop);
            if (pos > (int) (s.sampleRate * 0.02)) on.push_back (pos);
            last = (int) i;
        }
    }
    return on;
}

std::shared_ptr<AudioFill> AudioFills::load (KitLibrary& lib, const juce::String& path)
{
    juce::File file (path);
    std::unique_ptr<juce::AudioFormatReader> r (lib.formats.createReaderFor (file));
    if (r == nullptr) return nullptr;
    auto f = std::make_shared<AudioFill>();
    f->path = path; f->name = file.getFileNameWithoutExtension();
    const double dur = (double) r->lengthInSamples / r->sampleRate;
    estimateTempo (f->name, dur, f->srcBpm, f->beats);
    r.reset();
    auto s = std::make_shared<Sample>();
    {
        std::unique_ptr<juce::AudioFormatReader> rr (lib.formats.createReaderFor (file));
        const int ch = juce::jlimit (1, 2, (int) rr->numChannels);
        const int len = (int) juce::jmin (rr->lengthInSamples, (juce::int64) (24.0 * rr->sampleRate));
        s->sampleRate = rr->sampleRate; s->name = f->name;
        s->data.setSize (ch, len);
        rr->read (&s->data, 0, len, 0, true, ch > 1);
        const float pk = s->data.getMagnitude (0, len);
        if (pk > 1e-5f) s->data.applyGain (0.7f / pk);
    }
    f->sample = s;
    f->onsets = detectOnsets (*s);
    return f;
}

void AudioFills::render (const AudioFill& f, double targetBpm, double sampleRate, juce::AudioBuffer<float>& out, int& fillSamples)
{
    const auto& src = f.sample->data;
    const double srcSr = f.sample->sampleRate;
    const int srcLen = src.getNumSamples();
    const double scale = f.srcBpm / juce::jmax (40.0, targetBpm);       // >1 = il progetto è più lento
    const double toOut = sampleRate / srcSr;
    fillSamples = (int) std::round (f.beats * 60.0 / targetBpm * sampleRate);
    const int tail = (int) (sampleRate * 1.5);
    const int total = juce::jmax (fillSamples + tail, (int) (srcLen * toOut * juce::jmax (1.0, scale)) + 64);
    out.setSize (2, total); out.clear();
    const int fade = (int) (sampleRate * 0.004);
    auto& on = f.onsets;
    for (size_t i = 0; i < on.size(); ++i)
    {
        const int s0 = on[i], s1 = i + 1 < on.size() ? on[i + 1] : srcLen;
        const double dst0 = s0 * toOut * scale;
        const double dst1 = i + 1 < on.size() ? s1 * toOut * scale : total;
        // ogni fetta suona alla velocità originale; se il posto è più corto si sfuma, se è più lungo resta la sua coda
        const int avail = (int) (dst1 - dst0);
        // mai oltre il colpo dopo (altrimenti si sentirebbe due volte)
        const int natural = (int) ((s1 - s0) * toOut) + (i + 1 < on.size() ? fade : 0);
        const int len = juce::jmin (natural, avail + fade, total - (int) dst0);
        for (int k = 0; k < len; ++k)
        {
            const double sp = s0 + k / toOut;
            const int i0 = (int) sp; if (i0 + 1 >= srcLen) break;
            const float fr = (float) (sp - i0);
            float g = 1.0f;
            if (k < 24) g = (float) k / 24.0f;
            if (k > avail - fade) g *= juce::jmax (0.0f, (float) (avail + fade - k) / (float) (2 * fade));
            for (int c = 0; c < 2; ++c)
            {
                const int sc = juce::jmin (c, src.getNumChannels() - 1);
                const float v = src.getSample (sc, i0) + (src.getSample (sc, i0 + 1) - src.getSample (sc, i0)) * fr;
                out.addSample (c, (int) dst0 + k, v * g);
            }
        }
    }
    // taglia il silenzio in fondo
    int end = total;
    while (end > fillSamples + 256 && out.getMagnitude (end - 256, 256) < 0.0003f) end -= 256;
    out.setSize (2, end, true, true);
}
} // namespace drp
