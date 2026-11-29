#include "TestHelpers.h"
#include "karaoke/Transliterate.h"

namespace ts
{
/** Lyrics in Bengali or Hindi script, shown in English letters the way people type them. */
struct TransliterateTests : juce::UnitTest
{
    TransliterateTests() : juce::UnitTest ("Transliterate", "Tracksmith") {}

    void check (const char* utf8, const juce::String& expected)
    {
        expectEquals (inEnglishLetters (juce::String::fromUTF8 (utf8)), expected);
    }

    void runTest() override
    {
        beginTest ("Bengali lines read as they're sung");
        {
            check ("সে চক্রব্যূহে আজও", "Se chokrobyuhe ajo");
            check ("একটা চক্রব্যূহ", "Ekta chokrobyuh");
            check ("বন্দী হয়ে আছি", "Bondi hoye achhi");
            check ("সে চোরাবালি আজও", "Se chorabali ajo");
            check ("আমি তোমাকে ভালোবাসি", "Ami tomake bhalobasi");
            check ("জীবন মন আমার", "Jibon mon amar");
            check ("চাঁদ", "Chand");
            check ("যদি", "Jodi");
        }

        beginTest ("Hindi lines too");
        {
            check ("तुम ही हो", "Tum hi ho");
            check ("कभी कभी", "Kabhi kabhi");
            check ("महल", "Mahal");
        }

        beginTest ("anything else is left as it is");
        {
            check ("Don't cry tonight", "Don't cry tonight");
            check ("ভালো, love!", "Bhalo, love!");
            expect (! hasIndicLetters ("Don't cry"));
            expect (hasIndicLetters (juce::String::fromUTF8 ("আমি")));
        }
    }
};

static TransliterateTests transliterateTests;
}
