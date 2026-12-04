#include "Processor.h"
#include "BinauralIem.h"
#undef ProcessorClass
#include "RoomIem.h"
#undef ProcessorClass

namespace regia
{
namespace
{
constexpr int order = 3;
constexpr int channels = (order + 1) * (order + 1);
constexpr int maxProcessingBlock = 512;

struct Position { float distance, angle, height; };
constexpr Position positions[] { { 1.2f, 30.0f, 0.0f },
                                 { 2.21f, 43.3f, 1.485f },
                                 { 3.5f, 30.0f, 0.40f } };

juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto add = [&layout](const char* id, const char* name, float min, float max,
                         float step, float initial, const char* unit)
    {
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> { min, max, step },
            initial, juce::AudioParameterFloatAttributes().withLabel(juce::String::fromUTF8(unit))));
    };
    add(distanceId, "Distanza casse", 0.4f, 6.0f, 0.01f, positions[0].distance, "m");
    add(angleId, "Angolo per cassa", 10.0f, 75.0f, 0.1f, positions[0].angle, "\xc2\xb0");
    add(heightId, "Altezza relativa", -0.5f, 1.8f, 0.005f, positions[0].height, "m");
    add(depthId, "Profondita stanza", 3.0f, 14.0f, 0.01f, 11.16f, "m");
    add(widthId, "Larghezza stanza", 2.5f, 12.0f, 0.01f, 9.96f, "m");
    add(roomHeightId, "Altezza stanza", 2.0f, 5.0f, 0.01f, 4.95f, "m");
    add(reflectionId, "Riflessioni", 0.0f, 100.0f, 1.0f, 70.0f, "%");
    add(trimId, "Trim binaurale", -18.0f, 12.0f, 0.1f, 0.0f, "dB");
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { originalId, 1 }, "Stereo originale", false));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { eqId, 2 }, "EQ ascolto", false));
    return layout;
}

void setPositionParameter(juce::AudioProcessorValueTreeState& parameters, const char* id, float value)
{
    auto& parameter = *parameters.getParameter(id);
    parameter.beginChangeGesture();
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
    parameter.endChangeGesture();
}

struct ListeningEq
{
    using Iir = juce::dsp::IIR::Filter<float>;
    using Coefficients = juce::dsp::IIR::Coefficients<float>;

    void prepare(double rate)
    {
        const auto shelfFrequency = std::min(1759.0, 0.45 * rate);
        const auto bellFrequency = std::min(7826.4, 0.45 * rate);
        // ReaEQ's shelf bandwidth is not the bell's octave-to-Q mapping.
        // This fixed Q matches the measured +3 dB / 0.80 octave shelf.
        constexpr float shelfQ = 0.775760f;
        const auto omega = juce::MathConstants<double>::twoPi * bellFrequency / rate;
        const auto bellQ = 1.0 / (2.0 * std::sinh(std::log(2.0) * omega / std::sin(omega)));
        const auto shelfCoefficients = Coefficients::makeHighShelf(
            rate, static_cast<float>(shelfFrequency), shelfQ, juce::Decibels::decibelsToGain(3.0f));
        const auto bellCoefficients = Coefficients::makePeakFilter(
            rate, static_cast<float>(bellFrequency), static_cast<float>(bellQ), juce::Decibels::decibelsToGain(4.1f));
        for (auto& f : shelf)
            f.coefficients = shelfCoefficients;
        for (auto& f : bell)
            f.coefficients = bellCoefficients;
        reset();
    }

    void reset()
    {
        for (auto& f : shelf)
            f.reset();
        for (auto& f : bell)
            f.reset();
    }

    float process(int channel, float dry, float amount)
    {
        const auto filtered = bell[channel].processSample(shelf[channel].processSample(dry));
        return dry + amount * (filtered - dry);
    }

    std::array<Iir, 2> shelf, bell;
};
}

struct Processor::Engines
{
    struct Speaker
    {
        RoomEncoderAudioProcessor encoder;
        std::atomic<float>& x = control("sourceX");
        std::atomic<float>& y = control("sourceY");
        std::atomic<float>& z = control("sourceZ");
        std::atomic<float>& listenerX = control("listenerX");
        std::atomic<float>& listenerY = control("listenerY");
        std::atomic<float>& listenerZ = control("listenerZ");
        std::atomic<float>& depth = control("roomX");
        std::atomic<float>& width = control("roomY");
        std::atomic<float>& height = control("roomZ");
        std::atomic<float>& reflections = control("numRefl");
        std::atomic<float>& reflectionCoefficient = control("reflCoeff");

        Speaker()
        {
            encoder.setPlayConfigDetails(1, channels, 44100.0, maxProcessingBlock);
            control("directPathZeroDelay") = 0.0f;
            control("directPathUnityGain") = 0.0f;
            control("lowShelfFreq") = 166.0f;
            control("lowShelfGain") = -5.5f;
            control("highShelfFreq") = 3661.0f;
            control("highShelfGain") = -2.4f;
            control("wallAttenuationFront") = -10.85f;
            control("wallAttenuationBack") = 0.0f;
            control("wallAttenuationLeft") = -2.60f;
            control("wallAttenuationRight") = -2.53f;
            control("wallAttenuationCeiling") = -11.97f;
            control("wallAttenuationFloor") = -13.53f;
        }

        void setScene(const Scene& scene, float sign, float amount)
        {
            x = scene.listenerX + scene.forward;
            y = scene.listenerY + sign * scene.sideways;
            z = scene.listenerZ + scene.elevation;
            listenerX = scene.listenerX;
            listenerY = scene.listenerY;
            listenerZ = scene.listenerZ;
            depth = scene.depth;
            width = scene.width;
            height = scene.roomHeight;
            reflections = amount > 0.0f ? 75.0f : 0.0f;
            reflectionCoefficient = juce::jmap(amount, 0.0f, 100.0f, -12.8f, 0.0f);
        }

    private:
        std::atomic<float>& control(const char* id)
        {
            // These are private DSP controls. The parent owns automation and state.
            return *encoder.parameters.getRawParameterValue(id);
        }
    };

    Speaker left, right;
    BinauralDecoderAudioProcessor decoder;
    ListeningEq listeningEq;
    juce::AudioBuffer<float> field, rightField;
    juce::MidiBuffer noMidi;
    int blockSize = 0;

    void setScene(const Scene& scene, float reflections)
    {
        left.setScene(scene, 1.0f, reflections);
        right.setScene(scene, -1.0f, reflections);
    }

    void prepare(double rate, int hostBlockSize)
    {
        blockSize = juce::jlimit(1, maxProcessingBlock, hostBlockSize);
        field.setSize(channels, blockSize);
        rightField.setSize(channels, blockSize);
        for (auto* speaker : { &left, &right })
        {
            speaker->encoder.setRateAndBufferSizeDetails(rate, blockSize);
            speaker->encoder.prepareToPlay(rate, blockSize);
        }
        decoder.setPlayConfigDetails(channels, 2, rate, blockSize);
        decoder.prepareToPlay(rate, blockSize);
        listeningEq.prepare(rate);
        // Let RoomEncoder initialise its gain ramps before the first audible block.
        juce::AudioBuffer<float> silence(2, blockSize);
        silence.clear();
        render(silence, 0, blockSize);
    }

    void render(const juce::AudioBuffer<float>& input, int offset, int count)
    {
        juce::AudioBuffer<float> leftBlock(field.getArrayOfWritePointers(), channels, count);
        juce::AudioBuffer<float> rightBlock(rightField.getArrayOfWritePointers(), channels, count);
        leftBlock.copyFrom(0, 0, input, 0, offset, count);
        rightBlock.copyFrom(0, 0, input, 1, offset, count);
        left.encoder.processBlock(leftBlock, noMidi);
        right.encoder.processBlock(rightBlock, noMidi);
        for (int channel = 0; channel < channels; ++channel)
            leftBlock.addFrom(channel, 0, rightBlock, channel, 0, count);
        decoder.processBlock(leftBlock, noMidi);
    }
};

Processor::Processor()
    : AudioProcessor(BusesProperties().withInput("Stereo In", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Binaural Out", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "RegiaBinauraleState", makeLayout()),
      engines(std::make_unique<Engines>()),
      distance(*parameters.getRawParameterValue(distanceId)),
      angle(*parameters.getRawParameterValue(angleId)),
      height(*parameters.getRawParameterValue(heightId)),
      depth(*parameters.getRawParameterValue(depthId)),
      width(*parameters.getRawParameterValue(widthId)),
      roomHeight(*parameters.getRawParameterValue(roomHeightId)),
      reflection(*parameters.getRawParameterValue(reflectionId)),
      trim(*parameters.getRawParameterValue(trimId)),
      original(*parameters.getRawParameterValue(originalId)),
      eq(*parameters.getRawParameterValue(eqId))
{
}

Processor::~Processor() = default;

bool Processor::isBusesLayoutSupported(const BusesLayout& layout) const
{
    return layout.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

Scene Processor::getScene() const
{
    Scene scene {};
    scene.depth = depth.load();
    scene.width = width.load();
    scene.roomHeight = roomHeight.load();
    constexpr float earHeight = 1.49f;
    scene.listenerX = -0.388f;
    scene.listenerY = 0.119f;
    scene.listenerZ = earHeight - scene.roomHeight * 0.5f;

    const auto requestedElevation = height.load();
    scene.elevation = std::min(requestedElevation, scene.roomHeight - earHeight - 0.10f);
    const auto radius = distance.load();
    const auto heading = juce::degreesToRadians(angle.load());
    // At very short distances, keep the requested elevation physically possible.
    scene.elevation = juce::jlimit(-0.9f * radius, 0.9f * radius, scene.elevation);
    const auto horizontal = std::sqrt(radius * radius - scene.elevation * scene.elevation);
    scene.forward = horizontal * std::cos(heading);
    scene.sideways = horizontal * std::sin(heading);
    const auto scale = std::min({ 1.0f,
                                 (0.5f * scene.depth - 0.10f - scene.listenerX) / scene.forward,
                                 (0.5f * scene.width - 0.10f - std::abs(scene.listenerY))
                                     / scene.sideways });
    scene.forward *= scale;
    scene.sideways *= scale;
    scene.constrained = scale < 1.0f || scene.elevation != requestedElevation;
    return scene;
}

void Processor::recallPosition(int index)
{
    if (!juce::isPositiveAndBelow(index, static_cast<int>(std::size(positions))))
        return;
    const auto& position = positions[index];
    setPositionParameter(parameters, distanceId, position.distance);
    setPositionParameter(parameters, angleId, position.angle);
    setPositionParameter(parameters, heightId, position.height);
}

int Processor::getPositionPreset() const
{
    const auto radius = distance.load();
    const auto heading = angle.load();
    const auto elevation = height.load();
    for (int i = 0; i < static_cast<int>(std::size(positions)); ++i)
    {
        const auto& position = positions[i];
        if (std::abs(radius - position.distance) < 0.001f
            && std::abs(heading - position.angle) < 0.01f
            && std::abs(elevation - position.height) < 0.001f)
            return i;
    }
    return -1;
}

void Processor::prepareToPlay(double rate, int maxBlockSize)
{
    engines->setScene(getScene(), reflection.load());
    engines->prepare(rate, maxBlockSize);
    wetMix.reset(rate, 0.025);
    wetGain.reset(rate, 0.025);
    eqMix.reset(rate, 0.025);
    wetMix.setCurrentAndTargetValue(original.load() > 0.5f ? 0.0f : 1.0f);
    wetGain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(trim.load()));
    eqMix.setCurrentAndTargetValue(eq.load());
    clearTails = false;
    prepared = true;
}

void Processor::releaseResources()
{
    prepared = false;
}

void Processor::reset()
{
    clearTails = true;
}

void Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    if (!prepared || buffer.getNumChannels() < 2)
        return;

    juce::ScopedNoDenormals noDenormals;
    if (clearTails.exchange(false))
    {
        engines->left.encoder.reset();
        engines->right.encoder.reset();
        engines->decoder.reset();
        engines->listeningEq.reset();
    }
    engines->setScene(getScene(), reflection.load());
    wetMix.setTargetValue(original.load() > 0.5f ? 0.0f : 1.0f);
    wetGain.setTargetValue(juce::Decibels::decibelsToGain(trim.load()));
    eqMix.setTargetValue(eq.load());

    for (int offset = 0; offset < buffer.getNumSamples();)
    {
        const auto count = std::min(engines->blockSize, buffer.getNumSamples() - offset);
        engines->render(buffer, offset, count);
        auto* left = buffer.getWritePointer(0, offset);
        auto* right = buffer.getWritePointer(1, offset);
        const auto* decodedLeft = engines->field.getReadPointer(0);
        const auto* decodedRight = engines->field.getReadPointer(1);
        for (int i = 0; i < count; ++i)
        {
            const auto mix = wetMix.getNextValue();
            const auto gain = wetGain.getNextValue() * mix;
            const auto eqAmount = eqMix.getNextValue();
            left[i] = left[i] * (1.0f - mix) + engines->listeningEq.process(0, decodedLeft[i], eqAmount) * gain;
            right[i] = right[i] * (1.0f - mix) + engines->listeningEq.process(1, decodedRight[i], eqAmount) * gain;
        }
        offset += count;
    }
}

void Processor::getStateInformation(juce::MemoryBlock& destination)
{
    if (auto xml = parameters.copyState().createXml())
        copyXmlToBinary(*xml, destination);
}

void Processor::setStateInformation(const void* data, int bytes)
{
    if (auto xml = getXmlFromBinary(data, bytes); xml && xml->hasTagName(parameters.state.getType()))
    {
        auto state = juce::ValueTree::fromXml(*xml);
        if (!state.getChildWithProperty("id", eqId).isValid())
        {
            juce::ValueTree eqState("PARAM");
            eqState.setProperty("id", eqId, nullptr);
            eqState.setProperty("value", 0.0f, nullptr);
            state.appendChild(eqState, nullptr);
        }
        parameters.replaceState(state);
    }
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new regia::Processor();
}
