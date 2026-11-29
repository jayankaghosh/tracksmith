#pragma once

#include "Stage.h"
#include "karaoke/Lyrics.h"

namespace ts
{
/** Find lyrics: search by name and pick the right version, or have the singer listened to. */
class LyricsFinder : public juce::Component
{
public:
    std::function<void (const juce::String& query)> onSearch;
    std::function<void (const LyricsResult&)> onPick;
    std::function<void (const juce::String& language)> onListen;
    std::function<void()> onPaste, onClose;

    LyricsFinder (const juce::String& query, bool canListen)
    {
        setLookAndFeel (&look);
        query_.setText (query, false);
        query_.setFont (fonts::ui (14.5f));
        query_.setIndents (16, 10);
        query_.setColour (juce::TextEditor::textColourId, colours::text);
        query_.onReturnKey = [this] { search(); };
        stage::style (searchButton, "primary", "lyrics");
        stage::style (listenButton, "glass", "wave");
        stage::style (pasteButton, "glass", "lyrics");
        stage::style (closeButton, "glass");
        searchButton.onClick = [this] { search(); };
        pasteButton.onClick = [this] { if (onPaste) onPaste(); };
        closeButton.onClick = [this] { if (onClose) onClose(); };
        listenButton.onClick = [this] { if (onListen) onListen (codes[language.getSelectedItemIndex()]); };
        listenButton.setEnabled (canListen);
        listenNote = canListen ? juce::String ("Writes down what the singer sings: for songs whose lyrics aren't online.")
                               : juce::String ("Install Lyrics by listening in Setup to have the singer's words written down.");

        for (int i = 0; i < names.size(); ++i)
            language.addItem (names[i], i + 1);
        language.setSelectedItemIndex (0, juce::dontSendNotification);
        language.setTooltip ("The song's language (choosing it helps a lot for Bengali, Hindi and others)");

        for (auto* c : std::initializer_list<juce::Component*> { &query_, &searchButton, &listenButton, &language, &pasteButton, &closeButton })
            addAndMakeVisible (c);

        setSize (640, 560);
    }

    ~LyricsFinder() override { setLookAndFeel (nullptr); }

    void setResults (std::vector<LyricsResult> r, const juce::String& note)
    {
        results = std::move (r);
        message = note;
        searching = false;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        stage::paintBackdrop (g, getLocalBounds());
        g.setColour (colours::text);
        g.setFont (fonts::ui (20.0f, fonts::Weight::bold));
        g.drawText ("Find lyrics", getLocalBounds().reduced (24, 20).removeFromTop (28), juce::Justification::centredLeft);

        auto list = listArea();
        stage::paintGlass (g, list.toFloat(), 14.0f);

        if (searching || results.empty())
        {
            g.setColour (colours::dim);
            g.setFont (fonts::ui (14.0f));
            g.drawFittedText (searching ? juce::String ("Searching...") : message, list.reduced (20), juce::Justification::centred, 3);
        }

        for (size_t i = 0; i < juce::jmin ((size_t) visibleRows, results.size()); ++i)
        {
            auto row = rowArea ((int) i);
            auto& r = results[i];

            if ((int) i == hover)
            {
                g.setColour (juce::Colours::white.withAlpha (0.08f));
                g.fillRoundedRectangle (row.toFloat(), 10.0f);
            }

            auto text = row.reduced (14, 6);
            g.setColour (colours::text);
            g.setFont (fonts::ui (14.0f, fonts::Weight::semibold));
            g.drawText (r.title, text.removeFromTop (text.getHeight() / 2).withTrimmedRight (90), juce::Justification::bottomLeft, true);
            g.setColour (colours::dim);
            g.setFont (fonts::ui (12.5f));
            auto seconds = (int) r.duration;
            g.drawText (r.artist + "   " + juce::String (seconds / 60) + ":" + juce::String (seconds % 60).paddedLeft ('0', 2),
                        text, juce::Justification::topLeft, true);

            auto tag = row.reduced (12, 0).removeFromRight (76).withSizeKeepingCentre (76, 22).toFloat();
            g.setColour ((r.synced.isNotEmpty() ? colours::ok : colours::amber).withAlpha (0.18f));
            g.fillRoundedRectangle (tag, 11.0f);
            g.setColour (r.synced.isNotEmpty() ? colours::ok : colours::amber);
            g.setFont (fonts::ui (11.5f, fonts::Weight::semibold));
            g.drawText (r.synced.isNotEmpty() ? "Synced" : "Words only", tag, juce::Justification::centred);
        }

        auto bottom = getLocalBounds().reduced (24, 20).removeFromBottom (82);
        g.setColour (colours::dim);
        g.setFont (fonts::ui (12.5f));
        g.drawFittedText (listenNote, bottom.removeFromBottom (32), juce::Justification::centredLeft, 2);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (24, 20);
        closeButton.setBounds (r.removeFromTop (28).removeFromRight (90).withHeight (30));
        r.removeFromTop (14);
        auto row = r.removeFromTop (42);
        searchButton.setBounds (row.removeFromRight (120));
        row.removeFromRight (10);
        query_.setBounds (row);

        auto bottom = r.removeFromBottom (82).removeFromTop (42);
        pasteButton.setBounds (bottom.removeFromRight (150));
        bottom.removeFromRight (10);
        listenButton.setBounds (bottom.removeFromRight (200));
        bottom.removeFromRight (10);
        language.setBounds (bottom.removeFromRight (150));
    }

    void mouseMove (const juce::MouseEvent& e) override { setHover (rowAt (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override   { setHover (-1); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (auto i = rowAt (e.getPosition()); i >= 0 && onPick)
            onPick (results[(size_t) i]);
    }

    void search()
    {
        searching = true;
        results.clear();
        repaint();
        if (onSearch) onSearch (query_.getText().trim());
    }

private:
    juce::Rectangle<int> listArea() const { return getLocalBounds().reduced (24, 20).withTrimmedTop (98).withTrimmedBottom (98); }
    juce::Rectangle<int> rowArea (int i) const { return listArea().reduced (8).withHeight (rowHeight).translated (0, i * rowHeight); }
    int rowAt (juce::Point<int> p) const
    {
        for (int i = 0; i < juce::jmin (visibleRows, (int) results.size()); ++i)
            if (rowArea (i).contains (p)) return i;
        return -1;
    }
    void setHover (int i) { if (i != hover) { hover = i; setMouseCursor (i >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); repaint(); } }

    static constexpr int rowHeight = 54, visibleRows = 6;
    const juce::StringArray names { "Language: detect", "English", "Bengali", "Hindi", "Tamil", "Telugu", "Marathi", "Punjabi", "Urdu",
                                    "Spanish", "French", "Portuguese", "Japanese", "Korean" };
    const juce::StringArray codes { "", "en", "bn", "hi", "ta", "te", "mr", "pa", "ur", "es", "fr", "pt", "ja", "ko" };
    stage::StageLook look;
    juce::TextEditor query_;
    juce::TextButton searchButton { "Search" }, listenButton { "Listen to the singer" }, pasteButton { "Paste lyrics" }, closeButton { "Close" };
    juce::ComboBox language;
    std::vector<LyricsResult> results;
    juce::String message { "Search by the song's name and singer, then pick the right version." }, listenNote;
    bool searching = false;
    int hover = -1;
};
}
