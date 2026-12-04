#pragma once

#include <JuceHeader.h>

namespace regia
{
struct Scene
{
    float depth, width, roomHeight;
    float forward, sideways, elevation, listenerX, listenerY, listenerZ;
    bool constrained;
};

inline constexpr const char* distanceId = "distance";
inline constexpr const char* angleId = "angle";
inline constexpr const char* heightId = "height";
inline constexpr const char* depthId = "roomDepth";
inline constexpr const char* widthId = "roomWidth";
inline constexpr const char* roomHeightId = "roomHeight";
inline constexpr const char* reflectionId = "reflections";
inline constexpr const char* trimId = "trim";
inline constexpr const char* originalId = "original";
inline constexpr const char* eqId = "listenEQ";

class Processor final : public juce::AudioProcessor
{
public:
    Processor();
    ~Processor() override;

    void prepareToPlay(double, int) override;
    void releaseResources() override;
    void reset() override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.6; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    juce::AudioProcessorValueTreeState parameters;
    Scene getScene() const;
    void recallPosition(int index);
    int getPositionPreset() const;

private:
    struct Engines;
    std::unique_ptr<Engines> engines;

    std::atomic<float>& distance;
    std::atomic<float>& angle;
    std::atomic<float>& height;
    std::atomic<float>& depth;
    std::atomic<float>& width;
    std::atomic<float>& roomHeight;
    std::atomic<float>& reflection;
    std::atomic<float>& trim;
    std::atomic<float>& original;
    std::atomic<float>& eq;

    juce::SmoothedValue<float> wetMix, wetGain, eqMix;
    bool prepared = false;
    std::atomic<bool> clearTails { false };
};
}
