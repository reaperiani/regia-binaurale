#include "../Source/Processor.h"
#include <iostream>

namespace
{
void set(regia::Processor& processor, const char* id, float value)
{
    auto& parameter = *processor.parameters.getParameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
}

std::array<double, 2> impulse(regia::Processor& processor, int input)
{
    std::array<double, 2> energy {};
    juce::MidiBuffer midi;
    for (int frame = 0; frame < 36; ++frame)
    {
        // Include both short callbacks and a block larger than the prepare hint.
        juce::AudioBuffer<float> buffer(2, frame % 2 == 0 ? 13 : 729);
        buffer.clear();
        if (frame == 0)
            buffer.setSample(input, 0, 0.1f);
        processor.processBlock(buffer, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int n = 0; n < buffer.getNumSamples(); ++n)
            {
                const double sample = buffer.getSample(ch, n);
                energy[ch] += sample * sample;
            }
    }
    return energy;
}

bool checkRate(regia::Processor& processor, double rate)
{
    set(processor, regia::reflectionId, 0.0f);
    processor.prepareToPlay(rate, 128);
    const auto left = impulse(processor, 0);
    processor.prepareToPlay(rate, 128);
    const auto right = impulse(processor, 1);
    std::cout << rate << " Hz: L (" << left[0] << ", " << left[1] << "), R ("
              << right[0] << ", " << right[1] << ")\n";
    if (!(left[0] > left[1] && left[1] > 1e-8
          && right[1] > right[0] && right[0] > 1e-8
          && std::abs(left[0] - right[1]) < 1e-5 && std::abs(left[1] - right[0]) < 1e-5))
        return false;

    set(processor, regia::reflectionId, 70.0f);
    processor.prepareToPlay(rate, 128);
    const auto withRoom = impulse(processor, 0);
    const auto difference = std::abs(withRoom[0] - left[0]) + std::abs(withRoom[1] - left[1]);
    std::cout << "  reflection energy difference: " << difference << "\n";
    return std::isfinite(difference) && difference > 1e-8;
}

double response(regia::Processor& processor, double frequency)
{
    constexpr double rate = 48000.0;
    processor.prepareToPlay(rate, 128);
    juce::AudioBuffer<float> buffer(2, 128);
    juce::MidiBuffer midi;
    std::complex<double> amplitude {};
    for (int offset = 0; offset < 4096; offset += buffer.getNumSamples())
    {
        buffer.clear();
        if (offset == 0)
            buffer.setSample(0, 0, 0.1f);
        processor.processBlock(buffer, midi);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const auto phase = -juce::MathConstants<double>::twoPi * frequency * (offset + i) / rate;
            amplitude += static_cast<double>(buffer.getSample(0, i)) * std::polar(1.0, phase);
        }
    }
    return std::abs(amplitude);
}
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;
    regia::Processor processor;
    for (auto rate : { 44100.0, 48000.0, 96000.0 })
        if (!checkRate(processor, rate))
            return 1;

    set(processor, regia::reflectionId, 0.0f);
    const auto atPeakWithoutEq = response(processor, 7826.4);
    const auto atBassWithoutEq = response(processor, 100.0);
    const auto atMidWithoutEq = response(processor, 3500.0);
    set(processor, regia::eqId, 1.0f);
    const auto peakBoost = juce::Decibels::gainToDecibels(response(processor, 7826.4) / atPeakWithoutEq);
    const auto bassBoost = juce::Decibels::gainToDecibels(response(processor, 100.0) / atBassWithoutEq);
    const auto midBoost = juce::Decibels::gainToDecibels(response(processor, 3500.0) / atMidWithoutEq);
    if (!(std::abs(peakBoost - 7.116) < 0.025 && std::abs(bassBoost) < 0.025
          && std::abs(midBoost - 4.845) < 0.025))
        return 2;

    set(processor, regia::widthId, 5.25f);
    set(processor, regia::originalId, 1.0f);
    processor.recallPosition(1);
    juce::MemoryBlock state;
    processor.getStateInformation(state);
    regia::Processor restored;
    restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    const auto scene = restored.getScene();
    if (std::abs(scene.width - 5.25f) > 0.001f || std::abs(scene.elevation - 1.485f) > 0.001f
        || restored.getPositionPreset() != 1 || restored.parameters.getRawParameterValue(regia::eqId)->load() != 1.0f)
        return 3;

    restored.prepareToPlay(48000.0, 512);
    const auto dry = impulse(restored, 1);
    return dry[0] == 0.0 && std::abs(dry[1] - 0.01) < 1e-8 ? 0 : 4;
}
