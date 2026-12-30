#include <juce_audio_utils/juce_audio_utils.h>
using namespace juce;

class StutterVox : public AudioProcessor
{
public:
    StutterVox()
        : AudioProcessor(BusesProperties().withInput("In", AudioChannelSet::stereo())
                                          .withOutput("Out", AudioChannelSet::stereo())),
          state(*this, nullptr, "P", layout()) {}

    static AudioProcessorValueTreeState::ParameterLayout layout()
    {
        AudioProcessorValueTreeState::ParameterLayout l;
        l.add(std::make_unique<AudioParameterBool>(ParameterID{"on",1}, "Stutter", false));
        l.add(std::make_unique<AudioParameterChoice>(ParameterID{"rate",1}, "Rate",
              StringArray{"1/4","1/8","1/16","1/32","1/64"}, 2));
        l.add(std::make_unique<AudioParameterFloat>(ParameterID{"gate",1}, "Gate", 0.1f, 1.0f, 0.9f));
        l.add(std::make_unique<AudioParameterInt>(ParameterID{"pitch",1}, "Pitch step", -12, 12, 0));
        l.add(std::make_unique<AudioParameterBool>(ParameterID{"rev",1}, "Reverse", false));
        l.add(std::make_unique<AudioParameterFloat>(ParameterID{"smooth",1}, "Smooth ms", 0.5f, 20.0f, 3.0f));
        l.add(std::make_unique<AudioParameterFloat>(ParameterID{"mix",1}, "Mix", 0.0f, 1.0f, 1.0f));
        return l;
    }

    void prepareToPlay(double sr, int) override
    {
        rate = sr;
        loop.setSize(2, (int) (sr * 4.0));
        loop.clear();
        pos = repeat = length = 0;
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& b) const override
    {
        auto out = b.getMainOutputChannelSet();
        return out == b.getMainInputChannelSet()
            && (out == AudioChannelSet::mono() || out == AudioChannelSet::stereo());
    }

    void processBlock(AudioBuffer<float>& buf, MidiBuffer&) override
    {
        ScopedNoDenormals noDenormals;
        auto value = [this](const char* id) { return state.getRawParameterValue(id)->load(); };

        double bpm = 120.0;
        if (auto* head = getPlayHead())
            if (auto p = head->getPosition())
                bpm = p->getBpm().orFallback(120.0);

        const double beats[] = { 1.0, 0.5, 0.25, 0.125, 0.0625 };
        const int len = jlimit(64, loop.getNumSamples(),
                               (int) (beats[(int) value("rate")] * 60.0 / jmax(20.0, bpm) * rate));

        if (value("on") < 0.5f) { length = 0; return; }
        if (len != length) { length = len; pos = repeat = 0; }

        const float gate = value("gate"), mix = value("mix");
        const bool reverse = value("rev") > 0.5f;
        const int step = (int) value("pitch");
        const int fade = jlimit(1, length / 2, (int) (value("smooth") * 0.001 * rate));
        const int channels = jmin(2, buf.getNumChannels());

        for (int i = 0; i < buf.getNumSamples(); ++i)
        {
            const double ratio = std::pow(2.0, jlimit(-24, 24, step * repeat) / 12.0);
            double read = std::fmod(pos * ratio, (double) length);
            if (reverse) read = length - 1 - read;

            const int a = (int) read, b = (a + 1) % length;
            const float frac = (float) (read - a);
            const int open = jmax(1, (int) (length * gate));
            const float env = pos < open ? jmin(1.0f, pos / (float) fade, (open - pos) / (float) fade) : 0.0f;

            for (int ch = 0; ch < channels; ++ch)
            {
                const float in = buf.getSample(ch, i);
                if (repeat == 0) { loop.setSample(ch, pos, in); continue; } // yozib olish
                const float s = loop.getSample(ch, a) * (1.0f - frac) + loop.getSample(ch, b) * frac;
                buf.setSample(ch, i, in * (1.0f - mix) + s * env * mix);
            }

            if (++pos >= length) { pos = 0; ++repeat; }
        }
    }

    AudioProcessorEditor* createEditor() override { return new GenericAudioProcessorEditor(*this); }
    bool hasEditor() const override { return true; }
    const String getName() const override { return "StutterVox"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int, const String&) override {}
    void getStateInformation(MemoryBlock& d) override
    {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary(*xml, d);
    }
    void setStateInformation(const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary(data, size)) state.replaceState(ValueTree::fromXml(*xml));
    }

private:
    AudioProcessorValueTreeState state;
    AudioBuffer<float> loop;
    double rate = 44100.0;
    int pos = 0, repeat = 0, length = 0;
};

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new StutterVox(); }
