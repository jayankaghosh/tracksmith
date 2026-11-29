#pragma once

#include "Stage.h"

namespace ts::stage
{
/** A question shown over a window in the stage look: the window dims, and a glass card asks it,
    with an optional text box and a primary button. Escape cancels; Return answers yes when the box
    is a single line. */
class Sheet : public juce::Component
{
public:
    /** Called once: true with the text box's contents for the primary button, false for Cancel. */
    std::function<void (bool ok, const juce::String& text)> onResult;

    Sheet (const juce::String& iconName, const juce::String& title, const juce::String& message,
           const juce::String& primary, const juce::String& primaryIcon)
        : iconName_ (iconName), title_ (title), message_ (message)
    {
        setLookAndFeel (&look);
        setWantsKeyboardFocus (true);
        style (okButton, "primary", primaryIcon);
        style (cancelButton, "glass");
        okButton.setButtonText (primary);
        okButton.onClick = [this] { finish (true); };
        cancelButton.onClick = [this] { finish (false); };
        addAndMakeVisible (okButton);
        addAndMakeVisible (cancelButton);
    }

    ~Sheet() override { setLookAndFeel (nullptr); }

    /** A text box, filled with text; several lines when multiLine. */
    void addEditor (const juce::String& text, const juce::String& hint, bool multiLine)
    {
        editor.setMultiLine (multiLine, true);
        editor.setReturnKeyStartsNewLine (multiLine);
        editor.setFont (fonts::ui (14.5f));
        editor.setIndents (16, multiLine ? 12 : 11);
        editor.setColour (juce::TextEditor::textColourId, colours::text);
        editor.setTextToShowWhenEmpty (hint, colours::dim);
        editor.setText (text, false);
        editor.onReturnKey = [this] { finish (true); };
        editor.onEscapeKey = [this] { finish (false); };
        editorHeight = multiLine ? 230 : 44;
        addAndMakeVisible (editor);
    }

    juce::String text() const { return editor.getText(); }

    void parentHierarchyChanged() override
    {
        if (auto* p = getParentComponent())
        {
            setBounds (p->getLocalBounds());
            if (editorHeight > 0) editor.grabKeyboardFocus();
            else grabKeyboardFocus();
        }
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey) { finish (false); return true; }
        if (k == juce::KeyPress::returnKey) { finish (true); return true; }
        return true;   // the window behind waits until this is answered
    }

    void mouseDown (const juce::MouseEvent&) override {}   // clicks outside the card do nothing

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.55f));

        auto c = card().toFloat();
        juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 40, { 0, 12 }).drawForRectangle (g, c.toNearestInt());
        g.setColour (juce::Colour (0xff1b1240));
        g.fillRoundedRectangle (c, 22.0f);
        paintGlass (g, c, 22.0f);

        auto r = c.reduced (32.0f, 28.0f);
        auto badge = r.removeFromTop (48.0f).removeFromLeft (48.0f);
        g.setGradientFill (brandGradient (badge));
        g.fillRoundedRectangle (badge, 14.0f);
        drawIcon (g, iconName_, badge.reduced (13.0f), juce::Colours::white);
        r.removeFromTop (16.0f);

        g.setColour (colours::text);
        g.setFont (fonts::ui (22.0f, fonts::Weight::bold));
        g.drawText (title_, r.removeFromTop (30.0f), juce::Justification::centredLeft);
        r.removeFromTop (8.0f);

        layout().draw (g, r.removeFromTop (messageHeight()));
    }

    void resized() override
    {
        auto r = card().reduced (32, 28);
        auto buttons = r.removeFromBottom (44);
        okButton.setBounds (buttons.removeFromRight (juce::jmax (140, okButton.getBestWidthForHeight (44) + 40)));
        buttons.removeFromRight (12);
        cancelButton.setBounds (buttons.removeFromRight (120));

        if (editorHeight > 0)
        {
            r.removeFromBottom (24);
            editor.setBounds (r.removeFromBottom (editorHeight));
        }
    }

private:
    static constexpr int cardWidth = 540;

    juce::TextLayout layout() const
    {
        juce::AttributedString s;
        s.append (message_, fonts::ui (14.5f), colours::dim);
        s.setLineSpacing (5.0f);
        juce::TextLayout t;
        t.createLayout (s, (float) cardWidth - 64.0f);
        return t;
    }

    float messageHeight() const { return message_.isEmpty() ? 0.0f : std::ceil (layout().getHeight()); }

    juce::Rectangle<int> card() const
    {
        auto h = 28 + 48 + 16 + 30 + 8 + (int) messageHeight() + (editorHeight > 0 ? 18 + editorHeight : 0) + 26 + 44 + 28;
        return getLocalBounds().withSizeKeepingCentre (juce::jmin (cardWidth, getWidth() - 32), h);
    }

    void finish (bool ok)
    {
        if (done) return;
        done = true;
        auto text = editor.getText();
        if (onResult) onResult (ok, text);   // may delete this sheet
    }

    StageLook look;
    juce::String iconName_, title_, message_;
    juce::TextEditor editor;
    int editorHeight = 0;
    juce::TextButton okButton, cancelButton { "Cancel" };
    bool done = false;
};
}
