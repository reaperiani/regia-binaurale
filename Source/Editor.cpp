#include "Processor.h"

namespace regia
{
namespace
{
const auto background = juce::Colour(0xff171d25);
const auto panel = juce::Colour(0xff222c37);
const auto text = juce::Colour(0xffedf4f8);
const auto muted = juce::Colour(0xffabbccc);
const auto accent = juce::Colour(0xff72dfcf);

class RoomView final : public juce::Component, private juce::Timer
{
public:
    explicit RoomView(const Processor& p) : processor(p) { startTimerHz(20); }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds();
        g.setColour(panel);
        g.fillRoundedRectangle(bounds.toFloat(), 9.0f);
        g.setColour(text);
        g.setFont(juce::FontOptions(15.0f).withStyle("Bold"));
        g.drawText("PIANTA DELLA REGIA", bounds.withTrimmedLeft(14).withHeight(34),
                   juce::Justification::centredLeft);

        const auto scene = processor.getScene();
        const auto drawing = bounds.withTrimmedTop(43).withTrimmedBottom(62).reduced(24, 0).toFloat();
        const auto scale = std::min(drawing.getWidth() / scene.width, drawing.getHeight() / scene.depth);
        const auto room = juce::Rectangle<float>(scene.width * scale, scene.depth * scale)
                              .withCentre(drawing.getCentre());
        const auto project = [&](float x, float y)
        {
            return room.getCentre() - juce::Point<float>(y * scale, x * scale);
        };
        const auto ears = project(scene.listenerX, scene.listenerY);
        const auto left = project(scene.listenerX + scene.forward, scene.listenerY + scene.sideways);
        const auto right = project(scene.listenerX + scene.forward, scene.listenerY - scene.sideways);

        g.setColour(background);
        g.fillRoundedRectangle(room, 3.0f);
        g.setColour(muted.withAlpha(0.55f));
        g.drawRoundedRectangle(room, 3.0f, 1.0f);
        for (auto speaker : { left, right })
            g.drawLine({ ears, speaker }, 1.5f);
        g.setColour(accent);
        g.fillEllipse(ears.x - 4.0f, ears.y - 4.0f, 8.0f, 8.0f);
        for (auto speaker : { left, right })
            g.fillRoundedRectangle(speaker.x - 9.0f, speaker.y - 9.0f, 18.0f, 18.0f, 3.0f);
        g.setColour(background);
        g.setFont(juce::FontOptions(12.0f).withStyle("Bold"));
        g.drawText("L", juce::Rectangle<float>(18, 18).withCentre(left), juce::Justification::centred);
        g.drawText("R", juce::Rectangle<float>(18, 18).withCentre(right), juce::Justification::centred);

        const auto distance = juce::Vector3D<float>(scene.forward, scene.sideways, scene.elevation).length();
        const auto caption = juce::String(distance, 2) + " m dalle orecchie";
        g.setColour(muted);
        g.drawText(caption, bounds.withTrimmedTop(bounds.getHeight() - 52).withHeight(21),
                   juce::Justification::centred);
        if (scene.constrained)
        {
            g.setColour(juce::Colour(0xffffca82));
            g.drawText("Posizione adattata allo spazio",
                       bounds.withTrimmedTop(bounds.getHeight() - 30).withHeight(19),
                       juce::Justification::centred);
        }
    }

private:
    void timerCallback() override
    {
        const auto s = processor.getScene();
        const std::array values { s.depth, s.width, s.forward, s.sideways, s.elevation, float(s.constrained) };
        if (values != lastScene)
        {
            lastScene = values;
            repaint();
        }
    }

    const Processor& processor;
    std::array<float, 6> lastScene {};
};

struct Row
{
    Row(juce::Component& parent, juce::AudioProcessorValueTreeState& parameters, const char* id,
        const char* name, const char* suffix, int decimals)
    {
        label.setText(juce::String::fromUTF8(name), juce::dontSendNotification);
        label.setColour(juce::Label::textColourId, text);
        slider.setName(label.getText());
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 78, 24);
        slider.setColour(juce::Slider::trackColourId, accent);
        slider.setColour(juce::Slider::thumbColourId, accent);
        slider.setColour(juce::Slider::textBoxTextColourId, text);
        slider.setColour(juce::Slider::textBoxOutlineColourId, muted.withAlpha(0.4f));
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(parameters, id, slider);
        slider.textFromValueFunction = [decimals, unit = juce::String::fromUTF8(suffix)](double value)
        {
            return juce::String(value, decimals) + " " + unit;
        };
        slider.valueFromTextFunction = [](const juce::String& value)
        {
            return value.replaceCharacter(',', '.').getDoubleValue();
        };
        slider.updateText();
        parent.addAndMakeVisible(label);
        parent.addAndMakeVisible(slider);
    }

    void setBounds(juce::Rectangle<int> bounds)
    {
        label.setBounds(bounds.removeFromLeft(106));
        slider.setBounds(bounds);
    }

    juce::Label label;
    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

class Editor final : public juce::AudioProcessorEditor
{
public:
    explicit Editor(Processor& p)
        : AudioProcessorEditor(p), room(p),
          distance(*this, p.parameters, distanceId, "Distanza", "m", 2),
          angle(*this, p.parameters, angleId, "Angolo/cassa", "\xc2\xb0", 1),
          height(*this, p.parameters, heightId, "Altezza relativa", "m", 3),
          depth(*this, p.parameters, depthId, "Profondita", "m", 2),
          width(*this, p.parameters, widthId, "Larghezza", "m", 2),
          roomHeight(*this, p.parameters, roomHeightId, "Altezza stanza", "m", 2),
          reflections(*this, p.parameters, reflectionId, "Riflessioni", "%", 0),
          trim(*this, p.parameters, trimId, "Trim binaurale", "dB", 1),
          originalAttachment(p.parameters, originalId, original)
    {
        addAndMakeVisible(room);
        int index = 0;
        for (auto* button : { &nearfield, &midfield, &main })
        {
            button->setColour(juce::TextButton::buttonColourId, panel);
            button->setColour(juce::TextButton::textColourOffId, text);
            button->onClick = [&p, index] { p.recallPosition(index); };
            addAndMakeVisible(*button);
            ++index;
        }
        original.setClickingTogglesState(true);
        original.setColour(juce::TextButton::buttonColourId, panel);
        original.setColour(juce::TextButton::buttonOnColourId, accent);
        original.setColour(juce::TextButton::textColourOffId, text);
        original.setColour(juce::TextButton::textColourOnId, background);
        addAndMakeVisible(original);
        setSize(710, 425);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(background);
        g.setColour(text);
        g.setFont(juce::FontOptions(25.0f).withStyle("Bold"));
        g.drawText("Regia Binaurale", 18, 12, 340, 32, juce::Justification::centredLeft);
        g.setColour(muted);
        g.setFont(juce::FontOptions(13.0f));
        g.drawText("IEM RoomEncoder  /  MagLS KU 100  /  Ambisonics 3", 19, 47, 430, 20,
                   juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(18).withTrimmedTop(60);
        room.setBounds(area.removeFromLeft(300));
        area.removeFromLeft(19);
        auto buttons = area.removeFromTop(30);
        for (auto* button : { &nearfield, &midfield, &main })
            button->setBounds(buttons.removeFromLeft(107).withTrimmedRight(6));
        area.removeFromTop(6);
        for (auto* row : { &distance, &angle, &height, &depth, &width, &roomHeight, &reflections, &trim })
            row->setBounds(area.removeFromTop(33));
        area.removeFromTop(8);
        original.setBounds(area.removeFromTop(28));
    }

private:
    RoomView room;
    Row distance, angle, height, depth, width, roomHeight, reflections, trim;
    juce::TextButton nearfield { "Nearfield" }, midfield { "Midfield" }, main { "Main" };
    juce::TextButton original { "A/B  |  Stereo originale" };
    juce::AudioProcessorValueTreeState::ButtonAttachment originalAttachment;
};
}

juce::AudioProcessorEditor* Processor::createEditor()
{
    return new Editor(*this);
}
}
