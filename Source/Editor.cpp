#include "Processor.h"

namespace regia
{
namespace
{
const auto graphite = juce::Colour(0xff171b1c);
const auto panel = juce::Colour(0xff202526);
const auto ink = juce::Colour(0xff101617);
const auto rule = juce::Colour(0xff3d4949);
const auto text = juce::Colour(0xffeff2ea);
const auto muted = juce::Colour(0xffaebdb9);
const auto teal = juce::Colour(0xff86e5ce);
const auto amber = juce::Colour(0xfff0c484);
using Rect = juce::Rectangle<int>;
using FRect = juce::Rectangle<float>;
using Point = juce::Point<float>;

juce::Font mono(float size)
{
    return juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), size, juce::Font::plain);
}

void heading(juce::Graphics& g, const juce::String& name, Rect bounds)
{
    g.setColour(muted);
    g.setFont(mono(12.0f));
    g.drawText(name, bounds, juce::Justification::centredLeft);
}

class ConsoleSkin final : public juce::LookAndFeel_V4
{
public:
    ConsoleSkin()
    {
        setColour(juce::Label::textColourId, text);
        setColour(juce::Slider::textBoxTextColourId, text);
        setColour(juce::Slider::textBoxBackgroundColourId, ink);
        setColour(juce::Slider::textBoxOutlineColourId, rule);
        setColour(juce::TextEditor::highlightColourId, teal.withAlpha(0.35f));
    }

    juce::Label* createSliderTextBox(juce::Slider& slider) override
    {
        auto* label = LookAndFeel_V4::createSliderTextBox(slider);
        label->setFont(mono(13.0f));
        label->setJustificationType(juce::Justification::centred);
        return label;
    }

    void drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h, float position,
                          float, float, juce::Slider::SliderStyle, juce::Slider& slider) override
    {
        const auto centre = static_cast<float>(y) + 0.5f * static_cast<float>(h);
        g.setColour(rule);
        g.drawHorizontalLine(juce::roundToInt(centre), static_cast<float>(x), static_cast<float>(x + w));
        g.setColour(teal.withAlpha(0.65f));
        g.drawLine(static_cast<float>(x), centre, position, centre, 2.0f);
        g.setColour(slider.isMouseOverOrDragging() || slider.hasKeyboardFocus(false) ? text : teal);
        g.fillRect(position - 2.0f, centre - 6.0f, 4.0f, 12.0f);
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour&,
                              bool hover, bool down) override
    {
        const auto body = button.getLocalBounds().toFloat().reduced(0.5f);
        const bool active = button.getToggleState();
        g.setColour(active ? teal.withAlpha(down ? 0.21f : 0.12f) : (hover ? rule : panel));
        g.fillRoundedRectangle(body, 3.0f);
        g.setColour(active || button.hasKeyboardFocus(false) ? teal : rule);
        g.drawRoundedRectangle(body, 3.0f, 1.0f);
        g.setColour(active ? teal : muted.withAlpha(0.48f));
        g.fillEllipse(12.0f, body.getCentreY() - 2.5f, 5.0f, 5.0f);
    }

    void drawButtonText(juce::Graphics& g, juce::TextButton& button, bool, bool) override
    {
        g.setColour(button.getToggleState() ? teal : text);
        g.setFont(mono(13.0f));
        g.drawFittedText(button.getButtonText(), button.getLocalBounds().withTrimmedLeft(24).withTrimmedRight(8),
                         juce::Justification::centredLeft, 1);
    }
};

class RoomView final : public juce::Component, private juce::Timer
{
public:
    explicit RoomView(Processor& p)
        : processor(p),
          distance(*p.parameters.getParameter(distanceId), [](float) {}),
          angle(*p.parameters.getParameter(angleId), [](float) {})
    {
        setName("Pianta della regia");
        startTimerHz(24);
    }

    ~RoomView() override { endDrag(); }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds();
        g.setColour(ink);
        g.fillRect(bounds);
        g.setColour(rule);
        g.drawRect(bounds);
        heading(g, "01 / PIANTA", bounds.reduced(15, 0).withHeight(36));

        const auto scene = processor.getScene();
        const auto plan = makePlan(scene);
        const auto room = plan.room;
        const auto ear = plan.ear;
        const auto left = plan.speaker(-1);
        const auto right = plan.speaker(1);
        g.setColour(panel);
        g.fillRect(room);
        g.setColour(rule.withAlpha(0.60f));
        for (auto x = room.getX() + plan.scale; x < room.getRight(); x += plan.scale)
            g.drawVerticalLine(juce::roundToInt(x), room.getY(), room.getBottom());
        for (auto y = room.getY() + plan.scale; y < room.getBottom(); y += plan.scale)
            g.drawHorizontalLine(juce::roundToInt(y), room.getX(), room.getRight());
        g.setColour(rule.brighter(0.25f));
        g.drawRect(room, 1.0f);

        juce::Path footprint;
        footprint.addTriangle(ear, left, right);
        g.setColour(teal.withAlpha(0.09f));
        g.fillPath(footprint);
        g.setColour(teal.withAlpha(0.58f));
        g.strokePath(footprint, juce::PathStrokeType(1.0f));
        g.drawVerticalLine(juce::roundToInt(ear.x), room.getY(), room.getBottom());
        paintSpeaker(g, left, "L", grabbed == -1 || hovered == -1);
        paintSpeaker(g, right, "R", grabbed == 1 || hovered == 1);
        g.setColour(text);
        g.drawEllipse(FRect(10.0f, 10.0f).withCentre(ear), 1.2f);
        g.fillEllipse(FRect(3.0f, 3.0f).withCentre(ear));

        paintSide(g, scene, FRect(static_cast<float>(getWidth() - 126), 42.0f, 109.0f, 89.0f));
        const auto info = bounds.reduced(15, 0).withTrimmedTop(getHeight() - 57);
        const auto metres = std::hypot(std::hypot(scene.forward, scene.sideways), scene.elevation);
        const auto degrees = juce::radiansToDegrees(std::atan2(scene.sideways, scene.forward));
        g.setColour(text);
        g.setFont(mono(14.0f));
        g.drawText(juce::String(metres, 2) + juce::String::fromUTF8(" m    /    \xc2\xb1")
                       + juce::String(degrees, 1)
                       + juce::String::fromUTF8("\xc2\xb0"),
                   info.withHeight(24), juce::Justification::centredLeft);
        g.setColour(scene.constrained ? amber : muted);
        g.setFont(mono(11.0f));
        g.drawText(scene.constrained ? "POSIZIONE LIMITATA DALLA STANZA" : "TRASCINA L O R  /  COPPIA SIMMETRICA",
                   info.withTrimmedTop(25).withHeight(20), juce::Justification::centredLeft);
    }

    void mouseMove(const juce::MouseEvent& e) override { updateHover(e.position); }
    void mouseExit(const juce::MouseEvent&) override { updateHover({ -100.0f, -100.0f }); }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!e.mods.isLeftButtonDown())
            return;
        const auto plan = makePlan(processor.getScene());
        grabbed = hit(plan, e.position);
        if (grabbed != 0)
        {
            grabOffset = e.position - plan.speaker(grabbed);
            distance.beginGesture();
            angle.beginGesture();
            repaint();
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (grabbed == 0)
            return;
        const auto scene = processor.getScene();
        const auto plan = makePlan(scene);
        const auto delta = e.position - grabOffset - plan.ear;
        const auto forward = std::max(0.01f, -delta.y / plan.scale);
        const auto sideways = std::max(0.0f, delta.x * static_cast<float>(grabbed) / plan.scale);
        distance.setValueAsPartOfGesture(std::hypot(std::hypot(forward, sideways), scene.elevation));
        angle.setValueAsPartOfGesture(juce::radiansToDegrees(std::atan2(sideways, forward)));
        repaint();
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        endDrag();
        updateHover(e.position);
        repaint();
    }

private:
    struct Plan
    {
        FRect room;
        Point ear;
        float scale, forward, sideways;
        Point speaker(int side) const { return ear + Point(sideways * static_cast<float>(side), -forward); }
    };

    Plan makePlan(const Scene& scene) const
    {
        const auto drawing = getLocalBounds().reduced(17, 0).withTrimmedTop(41)
                                 .withTrimmedBottom(63).withTrimmedRight(115).toFloat();
        const auto scale = std::min(drawing.getWidth() / scene.width, drawing.getHeight() / scene.depth);
        const auto room = FRect(scene.width * scale, scene.depth * scale).withCentre(drawing.getCentre());
        const auto ear = room.getCentre() - Point(scene.listenerY * scale, scene.listenerX * scale);
        return { room, ear, scale, scene.forward * scale, scene.sideways * scale };
    }

    static int hit(const Plan& plan, Point cursor)
    {
        const auto left = cursor.getDistanceFrom(plan.speaker(-1));
        const auto right = cursor.getDistanceFrom(plan.speaker(1));
        return std::min(left, right) > 15.0f ? 0 : (left <= right ? -1 : 1);
    }

    void updateHover(Point cursor)
    {
        const auto next = hit(makePlan(processor.getScene()), cursor);
        if (next != hovered)
        {
            hovered = next;
            setMouseCursor(hovered ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void endDrag()
    {
        if (grabbed != 0)
        {
            angle.endGesture();
            distance.endGesture();
            grabbed = 0;
        }
    }

    static void paintSpeaker(juce::Graphics& g, Point p, const char* channel, bool active)
    {
        const auto body = FRect(18.0f, 23.0f).withCentre(p);
        g.setColour(active ? text : ink);
        g.fillRoundedRectangle(body, 2.0f);
        g.setColour(teal);
        g.drawRoundedRectangle(body, 2.0f, 1.2f);
        g.drawEllipse(body.getCentreX() - 3.5f, body.getY() + 10.5f, 7.0f, 7.0f, 1.0f);
        g.fillEllipse(body.getCentreX() - 1.0f, body.getY() + 4.5f, 2.0f, 2.0f);
        g.setColour(text);
        g.setFont(mono(12.0f));
        g.drawText(channel, body.translated(0.0f, -22.0f), juce::Justification::centred);
    }

    static void paintSide(juce::Graphics& g, const Scene& scene, FRect box)
    {
        heading(g, "LATERALE", box.toNearestInt().withHeight(18));
        const auto drawing = box.withTrimmedTop(25.0f).withTrimmedBottom(20.0f);
        const auto heightToY = [&](float z)
        {
            return drawing.getCentreY() - z / scene.roomHeight * drawing.getHeight();
        };
        const Point ear(drawing.getX() + 15.0f, heightToY(scene.listenerZ));
        const Point speaker(drawing.getRight() - 15.0f, heightToY(scene.listenerZ + scene.elevation));
        g.setColour(rule);
        g.drawRect(drawing, 1.0f);
        g.drawHorizontalLine(juce::roundToInt(ear.y), drawing.getX(), drawing.getRight());
        g.setColour(teal);
        g.drawLine({ ear, speaker }, 1.0f);
        g.fillRect(FRect(7.0f, 9.0f).withCentre(speaker));
        g.setColour(text);
        g.fillEllipse(FRect(5.0f, 5.0f).withCentre(ear));
        g.setFont(mono(12.0f));
        g.drawText((scene.elevation >= 0.0f ? "+" : "") + juce::String(scene.elevation, 3) + " m",
                   box.withTrimmedTop(box.getHeight() - 18.0f), juce::Justification::centredLeft);
    }

    void timerCallback() override
    {
        const auto s = processor.getScene();
        const std::array values { s.depth, s.width, s.roomHeight, s.forward, s.sideways,
                                  s.elevation, float(s.constrained) };
        if (values != lastScene)
        {
            lastScene = values;
            repaint();
        }
    }

    Processor& processor;
    juce::ParameterAttachment distance, angle;
    std::array<float, 7> lastScene {};
    Point grabOffset;
    int grabbed = 0, hovered = 0;
};

struct Row
{
    Row(juce::Component& parent, juce::AudioProcessorValueTreeState& parameters, const char* id,
        const char* name, const char* suffix, int decimals)
    {
        label.setText(juce::String::fromUTF8(name), juce::dontSendNotification);
        label.setFont(juce::FontOptions(14.0f));
        slider.setName(label.getText());
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 84, 25);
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

    void setBounds(Rect bounds)
    {
        label.setBounds(bounds.removeFromLeft(111));
        slider.setBounds(bounds);
    }

    juce::Label label;
    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

class Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor(Processor& p)
        : AudioProcessorEditor(p), processor(p), room(p),
          distance(*this, p.parameters, distanceId, "Distanza", "m", 2),
          angle(*this, p.parameters, angleId, "Angolo/cassa", "\xc2\xb0", 1),
          height(*this, p.parameters, heightId, "Altezza relativa", "m", 3),
          depth(*this, p.parameters, depthId, "Profondit\xc3\xa0", "m", 2),
          width(*this, p.parameters, widthId, "Larghezza", "m", 2),
          roomHeight(*this, p.parameters, roomHeightId, "Altezza stanza", "m", 2),
          reflections(*this, p.parameters, reflectionId, "Riflessioni", "%", 0),
          trim(*this, p.parameters, trimId, "Trim binaurale", "dB", 1),
          originalAttachment(p.parameters, originalId, original),
          eqAttachment(p.parameters, eqId, eq)
    {
        setLookAndFeel(&skin);
        addAndMakeVisible(room);
        int index = 0;
        for (auto* button : presetButtons())
        {
            button->onClick = [this, index] { processor.recallPosition(index); refresh(); };
            addAndMakeVisible(*button);
            ++index;
        }
        original.setClickingTogglesState(true);
        eq.setClickingTogglesState(true);
        eq.setTooltip("Equalizzazione fissa del solo ascolto binaurale");
        addAndMakeVisible(original);
        addAndMakeVisible(eq);
        refresh();
        startTimerHz(20);
        setResizable(true, true);
        setResizeLimits(800, 478, 1250, 770);
        setSize(880, 504);
    }

    ~Editor() override { setLookAndFeel(nullptr); }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(graphite);
        g.setColour(teal);
        g.fillRect(22, 18, 19, 3);
        heading(g, "REAPERIANI  /  MONITOR CONTROL", { 51, 10, 390, 20 });
        g.setColour(text);
        g.setFont(juce::FontOptions(30.0f).withStyle("Bold"));
        g.drawText("Regia Binaurale", 21, 32, 400, 40, juce::Justification::centredLeft);
        g.setColour(muted);
        g.setFont(mono(12.0f));
        g.drawText("IEM  +  KU 100    /    AMBISONICS 03", getWidth() - 340, 37, 318, 26,
                   juce::Justification::centredRight);

        g.setColour(panel);
        g.fillRect(controls);
        g.fillRect(monitor);
        g.setColour(rule);
        g.drawRect(controls);
        g.drawRect(monitor);
        heading(g, "02 / CASSE", speakerTitle);
        heading(g, "03 / STANZA", roomTitle);
        heading(g, "04 / ASCOLTO", monitorTitle);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(21, 16).withTrimmedTop(64);
        monitor = area.removeFromBottom(64);
        area.removeFromBottom(10);
        controls = area.removeFromRight(317);
        area.removeFromRight(10);
        room.setBounds(area);

        auto controlsBody = controls.reduced(11, 6);
        speakerTitle = controlsBody.removeFromTop(23);
        auto presets = controlsBody.removeFromTop(31);
        const auto buttonWidth = presets.getWidth() / 3;
        for (auto* button : presetButtons())
            button->setBounds(presets.removeFromLeft(buttonWidth).withTrimmedRight(3));
        controlsBody.removeFromTop(4);
        for (auto* row : { &distance, &angle, &height })
            row->setBounds(controlsBody.removeFromTop(29));
        controlsBody.removeFromTop(4);
        roomTitle = controlsBody.removeFromTop(21);
        for (auto* row : { &depth, &width, &roomHeight, &reflections })
            row->setBounds(controlsBody.removeFromTop(29));

        auto listening = monitor.reduced(12, 12);
        monitorTitle = listening.removeFromLeft(106);
        original.setBounds(listening.removeFromLeft(168).withTrimmedRight(8));
        eq.setBounds(listening.removeFromLeft(112).withTrimmedRight(8));
        listening.removeFromLeft(6);
        trim.setBounds(listening.withSizeKeepingCentre(std::min(355, listening.getWidth()), 30));
    }

private:
    std::array<juce::TextButton*, 3> presetButtons() { return { &nearfield, &midfield, &main }; }

    void timerCallback() override { refresh(); }

    void refresh()
    {
        const auto selected = processor.getPositionPreset();
        int index = 0;
        for (auto* button : presetButtons())
            button->setToggleState(selected == index++, juce::dontSendNotification);
        original.setButtonText(original.getToggleState() ? "A/B  ORIGINALE" : "A/B  BINAURALE");
        eq.setButtonText(eq.getToggleState() ? "EQ ON" : "EQ OFF");
    }

    ConsoleSkin skin;
    Processor& processor;
    RoomView room;
    Row distance, angle, height, depth, width, roomHeight, reflections, trim;
    juce::TextButton nearfield { "Nearfield" }, midfield { "Midfield" }, main { "Main" };
    juce::TextButton original { "A/B  BINAURALE" }, eq { "EQ OFF" };
    juce::AudioProcessorValueTreeState::ButtonAttachment originalAttachment, eqAttachment;
    Rect controls, monitor, speakerTitle, roomTitle, monitorTitle;
};
}

juce::AudioProcessorEditor* Processor::createEditor()
{
    return new Editor(*this);
}
}
