#include "Transliterate.h"

namespace ts
{
namespace
{
    // Bengali (U+0980) and Devanagari (U+0900) put the same letters at the same offsets in their blocks.
    enum class Script { none, bengali, devanagari };

    Script scriptOf (juce::juce_wchar c)
    {
        if (c >= 0x0980 && c <= 0x09FF) return Script::bengali;
        if (c >= 0x0900 && c <= 0x097F) return Script::devanagari;
        return Script::none;
    }

    const char* consonant (int offset, Script s)
    {
        auto bn = s == Script::bengali;

        switch (offset)
        {
            case 0x15: return "k";   case 0x16: return "kh";  case 0x17: return "g";   case 0x18: return "gh";  case 0x19: return "ng";
            case 0x1A: return "ch";  case 0x1B: return "chh"; case 0x1C: return "j";   case 0x1D: return "jh";  case 0x1E: return "n";
            case 0x1F: return "t";   case 0x20: return "th";  case 0x21: return "d";   case 0x22: return "dh";  case 0x23: return "n";
            case 0x24: return "t";   case 0x25: return "th";  case 0x26: return "d";   case 0x27: return "dh";  case 0x28: return "n";
            case 0x29: return "n";
            case 0x2A: return "p";   case 0x2B: return "ph";  case 0x2C: return "b";   case 0x2D: return "bh";  case 0x2E: return "m";
            case 0x2F: return bn ? "j" : "y";
            case 0x30: return "r";   case 0x31: return "r";   case 0x32: return "l";   case 0x33: return "l";   case 0x34: return "l";
            case 0x35: return bn ? "b" : "v";
            case 0x36: return "sh";  case 0x37: return "sh";  case 0x38: return "s";   case 0x39: return "h";
            case 0x58: return "q";   case 0x59: return "kh";  case 0x5A: return "gh";  case 0x5B: return "z";
            case 0x5C: return "r";   case 0x5D: return "rh";  case 0x5E: return "f";   case 0x5F: return "y";
            default:   return nullptr;
        }
    }

    const char* vowelSign (int offset, Script s)
    {
        auto bn = s == Script::bengali;

        switch (offset)
        {
            case 0x3E: return "a";  case 0x3F: return "i";  case 0x40: return "i";  case 0x41: return "u";  case 0x42: return "u";
            case 0x43: return "ri"; case 0x44: return "ri"; case 0x45: return "e";  case 0x46: return "e";  case 0x47: return "e";
            case 0x48: return bn ? "oi" : "ai";
            case 0x49: return "o";  case 0x4A: return "o";  case 0x4B: return "o";
            case 0x4C: return bn ? "ou" : "au";
            case 0x57: return "ou";   // Bengali au length mark
            default:   return nullptr;
        }
    }

    const char* independentVowel (int offset, Script s)
    {
        auto bn = s == Script::bengali;

        switch (offset)
        {
            case 0x05: return bn ? "o" : "a";
            case 0x06: return "a";  case 0x07: return "i";  case 0x08: return "i";  case 0x09: return "u";  case 0x0A: return "u";
            case 0x0B: return "ri"; case 0x0C: return "li"; case 0x0D: return "e";  case 0x0E: return "e";  case 0x0F: return "e";
            case 0x10: return bn ? "oi" : "ai";
            case 0x11: return "o";  case 0x12: return "o";  case 0x13: return "o";
            case 0x14: return bn ? "ou" : "au";
            default:   return nullptr;
        }
    }

    // A syllable: its consonants, its vowel (explicit, the inherent one, or none after a virama), and
    // what follows it (nasal marks).
    struct Syllable
    {
        juce::StringArray consonants;
        juce::String vowel, after;
        bool inherent = false;
    };

    juce::String spellWord (const std::vector<Syllable>& word, Script s)
    {
        std::vector<bool> keep (word.size(), true);

        // Which inherent vowels are sung, right to left: dropped at the end of a word after a single
        // consonant, and between a vowel and a consonant that keeps its vowel ("ekta", "jibon").
        for (int i = (int) word.size() - 1; i >= 0; --i)
        {
            auto& w = word[(size_t) i];

            if (! w.inherent)
                continue;

            auto last = i == (int) word.size() - 1;
            auto single = w.consonants.size() == 1;

            if (last)
            {
                keep[(size_t) i] = ! (single && word.size() > 1);
                continue;
            }

            auto& next = word[(size_t) i + 1];

            if (next.consonants.isEmpty())
            {
                keep[(size_t) i] = false;   // before a vowel letter ("ajo")
                continue;
            }

            auto nextSung = ! next.inherent || keep[(size_t) i + 1];
            auto prevSung = i > 0 && (! word[(size_t) i - 1].inherent || ! word[(size_t) i - 1].vowel.isEmpty());
            keep[(size_t) i] = ! (single && i > 0 && prevSung && nextSung && word[(size_t) i - 1].after.isEmpty());
        }

        juce::String out;

        for (size_t i = 0; i < word.size(); ++i)
        {
            auto& w = word[i];
            out << w.consonants.joinIntoString ({});
            if (! w.inherent) out << w.vowel;
            else if (keep[i]) out << (s == Script::bengali ? "o" : "a");
            out << w.after;
        }

        return out;
    }
}

bool hasIndicLetters (const juce::String& text)
{
    for (auto p = text.getCharPointer(); ! p.isEmpty(); ++p)
        if (scriptOf (*p) != Script::none)
            return true;

    return false;
}

juce::String inEnglishLetters (const juce::String& line)
{
    if (! hasIndicLetters (line))
        return line;

    juce::String out;
    std::vector<Syllable> word;
    auto script = Script::none;
    bool afterVirama = false;

    auto flush = [&]
    {
        if (! word.empty()) out << spellWord (word, script);
        word.clear();
        afterVirama = false;
    };

    for (auto p = line.getCharPointer(); ! p.isEmpty(); ++p)
    {
        auto c = *p;
        auto s = scriptOf (c);

        if (s == Script::none)
        {
            flush();
            out << juce::String::charToString (c);
            continue;
        }

        script = s;
        auto offset = (int) (c - (s == Script::bengali ? 0x0980 : 0x0900));

        // Bengali's own letters: khanda ta, and the dotted ra, rha and ya.
        if (s == Script::bengali && offset == 0x4E) offset = 0x24;

        if (auto* cons = consonant (offset, s))
        {
            juce::String letter (cons);

            if (afterVirama && ! word.empty())
            {
                // Joined to the consonant before it: ya and va after a consonant are glides.
                auto& prev = word.back();
                if (offset == 0x2F) letter = "y";
                else if (offset == 0x35 || (s == Script::bengali && offset == 0x2C)) letter = "w";

                auto pair = prev.consonants.joinIntoString ({}) + letter;
                if (pair == "kssh" || pair == "ksh") { prev.consonants.set (prev.consonants.size() - 1, s == Script::bengali ? "kkh" : "ksh"); }
                else if (pair == "jn")              { prev.consonants.set (prev.consonants.size() - 1, "gy"); }
                else                                prev.consonants.add (letter);

                prev.inherent = true;
                prev.vowel = {};
                afterVirama = false;
                continue;
            }

            Syllable syl;
            syl.consonants.add (letter);
            syl.inherent = true;
            word.push_back (syl);
            afterVirama = false;
            continue;
        }

        afterVirama = false;

        if (auto* sign = vowelSign (offset, s); sign != nullptr && ! word.empty())
        {
            word.back().inherent = false;
            word.back().vowel = sign;
            continue;
        }

        if (auto* v = independentVowel (offset, s))
        {
            Syllable syl;
            syl.vowel = v;
            word.push_back (syl);
            continue;
        }

        switch (offset)
        {
            case 0x4D:   // virama: no vowel after this consonant
                if (! word.empty()) { word.back().inherent = false; word.back().vowel = {}; afterVirama = true; }
                break;
            case 0x01: if (! word.empty()) word.back().after << "n"; break;                                   // chandrabindu
            case 0x02: if (! word.empty()) word.back().after << (s == Script::bengali ? "ng" : "n"); break;    // anusvara
            case 0x03: if (! word.empty()) word.back().after << "h"; break;                                   // visarga
            case 0x3C:   // nukta: the dotted letters (Bengali ya, ra, rha; Hindi z, f, q, ra, rha)
                if (! word.empty() && ! word.back().consonants.isEmpty())
                {
                    auto& cs = word.back().consonants;
                    auto last = cs[cs.size() - 1];
                    auto dotted = last == "j" ? juce::String (s == Script::bengali ? "y" : "z")
                                : last == "d" ? juce::String ("r") : last == "dh" ? juce::String ("rh")
                                : last == "ph" ? juce::String ("f") : last == "k" ? juce::String ("q") : last;
                    cs.set (cs.size() - 1, dotted);
                }
                break;
            case 0x64: flush(); out << ","; break;   // danda
            case 0x65: flush(); out << "."; break;   // double danda
            default:
                if (offset >= 0x66 && offset <= 0x6F) { flush(); out << juce::String (offset - 0x66); }
                break;   // nukta and other marks: nothing to spell
        }
    }

    flush();
    return out.isEmpty() ? out : out.substring (0, 1).toUpperCase() + out.substring (1);
}
}
