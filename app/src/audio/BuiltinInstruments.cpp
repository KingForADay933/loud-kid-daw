// LKA Campus: the built-in processors. AGPLv3.
#include "BuiltinInstruments.h"
#include "BuiltinInserts.h"
#include "Bass808.h"
#include "Model.h"
#include "StarterKit.h"
#include "PluginProcessor.h"   // Talent Show (loud-kid-audio plugins/TalentShow/Source)

namespace campus
{
namespace
{
/** "A1" -> 0 ... "D16" -> 63, or -1. */
int padIndex (const juce::String& pad)
{
    if (pad.length() < 2) return -1;
    const int bank = juce::CharacterFunctions::toUpperCase (pad[0]) - 'A';
    const int n = pad.substring (1).getIntValue();
    if (bank < 0 || bank > 3 || n < 1 || n > 16) return -1;
    return bank * 16 + (n - 1);
}

using namespace talentshow;

class TalentShowInsert final : public engine::Processor
{
public:
    explicit TalentShowInsert (const engine::InsertInfo& info)
    {
        if (auto* params = info.params.getDynamicObject())
            for (auto& prop : params->getProperties())
                setParameter (prop.name.toString(), (double) prop.value);
        const auto pads = info.extra.getProperty ("pads", {});
        auto* obj = pads.getDynamicObject();
        if (obj == nullptr) return;
        for (auto& prop : obj->getProperties())
        {
            const int index = padIndex (prop.name.toString());
            if (index < 0) continue;
            const auto& p = prop.value;
            const auto file = kit::resolve (p.getProperty ("file", {}).toString());
            juce::String error;
            if (file == juce::File() || ! ts.loadPadFile (index, file, error))
            {
                DBG ("Talent Show pad " << prop.name.toString() << ": " << (error.isNotEmpty() ? error : juce::String ("no file")));
                continue;
            }
            ts.editPad (index, [&] (PadSettings& s)
            {
                s.gainDb = juce::jlimit (-48.0f, 12.0f, (float) (double) p.getProperty ("gainDb", 0.0));
                if ((bool) p.getProperty ("chromatic", false))
                {
                    s.chromatic = true;
                    s.rootNote = juce::jlimit (0, 127, (int) p.getProperty ("root", 60));
                    s.midiChannel = juce::jlimit (2, 16, (int) p.getProperty ("midiChannel", 2));
                    s.voices = p.getProperty ("voices", "mono").toString() == "poly" ? VoiceMode::poly : VoiceMode::mono;
                    s.pitchMode = PitchMode::turntable;   // Spec 7: how 808s are pitched
                }
            });
        }
    }

    void prepare (double sampleRate, int maxBlock) override
    {
        ts.setRateAndBufferSizeDetails (sampleRate, maxBlock);
        ts.prepareToPlay (sampleRate, maxBlock);
        buffer.setSize (juce::jmax (2, ts.getTotalNumOutputChannels()), maxBlock, false, true, false);
        preparedBlock = maxBlock;
        midi.ensureSize (8192);
    }

    void process (float* const* channels, int numChannels, int numSamples, const engine::ProcessContext& ctx) noexcept override
    {
        // The engine splits blocks at loop ends and punches, so sizes vary up to the prepared
        // maximum. Compare with that, not with the last block (a short block at the loop end
        // used to shrink this check and silence the kit from then on).
        if (numSamples <= 0 || numSamples > preparedBlock) return;
        buffer.setSize (buffer.getNumChannels(), numSamples, false, false, true);   // no allocation

        midi.clear();
        if (silenceNext.exchange (false))
            for (int ch = 1; ch <= 16; ++ch)
                midi.addEvent (juce::MidiMessage::allSoundOff (ch), 0);
        if (ctx.midi != nullptr)
            midi.addEvents (*ctx.midi, 0, numSamples, 0);

        ts.processBlock (buffer, midi);

        for (int c = 0; c < juce::jmin (2, numChannels); ++c)
            juce::FloatVectorOperations::add (channels[c], buffer.getReadPointer (c), numSamples);
    }

    void allNotesOff() noexcept override { silenceNext = true; }
    void setParameter (const juce::String& id, double value) override
    {
        if (auto* p = ts.getValueTreeState().getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
    }

    // Automation (Spec 18): Talent Show's two (master gain, velocity), once per block.
    std::vector<AutoParam> automatableParameters() const override { return automation.params(); }
    int automationIndex (const juce::String& id) const override { return automation.index (id); }
    autom::Range automationRange (int i) const override { return automation.range (i); }
    void setAutomatedValue (int i, double v) noexcept override { automation.set (i, v); }
    juce::String automationText (int i, double v) const override { return automation.text (i, v); }

private:
    TalentShowProcessor ts;
    ApvtsAutomation automation { ts };
    juce::AudioBuffer<float> buffer;
    juce::MidiBuffer midi;
    int preparedBlock = 0;
    std::atomic<bool> silenceNext { false };
};
} // namespace

engine::ProcessorFactory makeBuiltinFactory()
{
    return [] (const engine::InsertInfo& info) -> std::shared_ptr<engine::Processor>
    {
        if (info.type == InsertType::talentShow)
            return std::make_shared<TalentShowInsert> (info);
        if (info.type == InsertType::bass808)
            return std::make_shared<Bass808> (info.params);
        return makeBuiltinInsert (info);   // VStrip, Assembly, Honor Roll, Duck. VST3: Spec 11.
    };
}
} // namespace campus
