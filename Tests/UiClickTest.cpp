// Prova dei clic: elenco dei fill -> pad, ascolto
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <iostream>
#include <thread>
struct PH : juce::AudioPlayHead { juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (122); p.setIsPlaying (false); return p; } };
static void pump (int n) { for (int i = 0; i < n; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (40); }
template <class T> static T* findChild (juce::Component* c) { for (auto* ch : c->getChildren()) { if (auto* t = dynamic_cast<T*> (ch)) return t; if (auto* t = findChild<T> (ch)) return t; } return nullptr; }
int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    DrPaffettiProcessor proc; PH ph; proc.setPlayHead (&ph);
    proc.setPlayConfigDetails (0, 2, 48000, 512); proc.prepareToPlay (48000, 512);
    // audio continuo come in Ableton: un blocco ogni ~10 ms in un thread a parte
    std::atomic<bool> run { true }; std::atomic<float> peak { 0.0f };
    std::thread audio ([&] { juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
        while (run) { b.clear(); proc.processBlock (b, m); peak = juce::jmax (peak.load(), b.getMagnitude (0, 512)); std::this_thread::sleep_for (std::chrono::milliseconds (10)); } });
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setSize (MainPanel::W, MainPanel::H); pump (5);
    auto* fl = findChild<FillList> (ed.get());
    auto* lb = findChild<juce::ListBox> (fl);
    std::cout << "righe nell'elenco: " << lb->getListBoxModel()->getNumRows() << "\n";
    auto name = [&] (int p) { auto b = proc.getPads(); return b ? b->names[(size_t) p] : juce::String ("?"); };
    std::cout << "pad 1 prima: " << name (0) << "\n";
    proc.selectedPad.store (0);
    // clic su una riga (come col mouse)
    lb->selectRow (40);
    auto rowComp = lb->getComponentForRowNumber (40);
    std::cout << "riga 40 visibile: " << (rowComp != nullptr) << "\n";
    lb->scrollToEnsureRowIsOnscreen (40); pump (2);
    rowComp = lb->getComponentForRowNumber (40);
    if (rowComp != nullptr)
    {
        auto pos = rowComp->getLocalBounds().getCentre().toFloat();
        juce::MouseEvent me (juce::Desktop::getInstance().getMainMouseSource(), pos, {}, 1.0f, 0, 0, 0, 0, rowComp, rowComp, juce::Time::getCurrentTime(), pos, juce::Time::getCurrentTime(), 1, false);
        rowComp->mouseDown (me); rowComp->mouseUp (me);
    }
    peak = 0; pump (40);
    std::cout << "ascolto dopo il clic: picco " << peak.load() << "  riga selezionata " << lb->getSelectedRow() << "  fill in ascolto: " << proc.getPad (AUDITION_PAD).ref << "\n";
    // una manopola: TIGHT a 0 deve ristampare i pad
    auto before = proc.getPads();
    if (auto* t = proc.apvts.getParameter ("tight")) t->setValueNotifyingHost (0.0f);
    pump (40);
    std::cout << "dopo TIGHT a 0 i pad sono stati ristampati: " << (proc.getPads() != before ? "SI" : "NO") << "\n";
    // > PAD
    for (auto* c : fl->getChildren()) if (auto* b = dynamic_cast<PixelButton*> (c); b && b->getButtonText() == "> PAD") b->triggerClick();
    pump (20);
    std::cout << "pad 1 dopo > PAD: " << name (0) << "  sorgente " << proc.getPad (0).ref << "\n";
    run = false; audio.join();
    return 0;
}
