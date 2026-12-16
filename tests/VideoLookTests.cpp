#include "TestHelpers.h"
#include "video/VideoLook.h"

namespace ts
{
struct VideoLookTests : juce::UnitTest
{
    VideoLookTests() : juce::UnitTest ("VideoLook", "Tracksmith") {}

    static constexpr float step = 1.0f / 255.0f;

    void expectRgb (const float* got, std::initializer_list<float> want, float tolerance, const juce::String& what)
    {
        auto* w = want.begin();
        expect (std::abs (got[0] - w[0]) <= tolerance && std::abs (got[1] - w[1]) <= tolerance && std::abs (got[2] - w[2]) <= tolerance,
                what + ": got " + juce::String (got[0], 4) + " " + juce::String (got[1], 4) + " " + juce::String (got[2], 4)
                    + ", want " + juce::String (w[0], 4) + " " + juce::String (w[1], 4) + " " + juce::String (w[2], 4));
    }

    std::array<float, 3> grade (const LookParams& p, float r, float g, float b)
    {
        float in[3] { r, g, b };
        std::array<float, 3> out {};
        gradePixel (p, in, out.data());
        return out;
    }

    void runTest() override
    {
        auto studio = paramsFor (presetSettings ("Studio"));

        beginTest ("Natural leaves greys and a skin tone as they are");
        {
            auto natural = paramsFor (presetSettings ("Natural"));

            for (auto c : { std::array<float, 3> { 0, 0, 0 }, { 0.5f, 0.5f, 0.5f }, { 1, 1, 1 }, { 0.234f, 0.125f, 0.074f } })
                expectRgb (grade (natural, c[0], c[1], c[2]).data(), { c[0], c[1], c[2] }, step, "natural");
        }

        beginTest ("Studio grades as the approved script does");
        {
            // Expected values: the approved reference script's grade() (option A constants).
            expectRgb (grade (studio, 0.5f, 0.5f, 0.5f).data(), { 0.467957f, 0.469319f, 0.470157f }, step, "grey");
            expectRgb (grade (studio, 0.605f, 0.472f, 0.349f).data(), { 0.556075f, 0.445682f, 0.34319f }, step, "wall");
            expectRgb (grade (studio, 0.234f, 0.125f, 0.074f).data(), { 0.15907f, 0.101724f, 0.086154f }, step, "face");
            expectRgb (grade (studio, 0, 0, 0).data(), { 0, 0.004f, 0.03f }, step, "black");
            expectRgb (grade (studio, 1, 1, 1).data(), { 0.931658f, 0.911292f, 0.886829f }, step, "white");
        }

        beginTest ("Studio is the approved option A values");
        {
            expectEquals (studio.exposure, 1.0f);
            expectEquals (studio.highlights, 0.25f);
            expectEquals (studio.shadows, 0.02f);
            expectEquals (studio.contrast, 1.15f);
            expectEquals (studio.saturation, 0.90f);
            expectEquals (studio.splitTone, 1.0f);
            expectEquals (studio.vignette, 0.30f);
            expectEquals (studio.vignetteSize, 0.55f);
        }

        beginTest ("every preset name round-trips, Studio is the default");
        {
            expectEquals (presetNames().joinIntoString (","), juce::String ("Natural,Studio,Moody,Warm"));

            for (auto& name : presetNames())
                expectEquals (presetSettings (name).preset, name);

            expectEquals (LookSettings().preset, juce::String ("Studio"));
            auto moody = paramsFor (presetSettings ("Moody"));
            expectEquals (moody.exposure, 0.88f);
            expectEquals (moody.contrast, 1.30f);
            expectEquals (moody.vignette, 0.45f);
            expectEquals (paramsFor (presetSettings ("Warm")).warmth, 0.5f);
        }

        beginTest ("sliders move the preset's values by the set amounts");
        {
            LookSettings s;
            s.brightness = 1; s.contrast = -1; s.highlights = 1; s.shadows = -1; s.saturation = -1; s.vignette = 1;
            auto p = paramsFor (s);
            expectWithinAbsoluteError (p.exposure, 1.35f, 1e-5f);
            expectWithinAbsoluteError (p.contrast, 0.80f, 1e-5f);
            expectWithinAbsoluteError (p.highlights, 0.50f, 1e-5f);
            expectWithinAbsoluteError (p.shadows, -0.02f, 1e-5f);
            expectWithinAbsoluteError (p.saturation, 0.45f, 1e-5f);
            expectWithinAbsoluteError (p.vignette, 0.80f, 1e-5f);
            s.vignette = -1; s.shadows = 1;
            expectEquals (paramsFor (s).vignette, 0.0f);
            expectWithinAbsoluteError (paramsFor (s).shadows, 0.08f, 1e-5f);
        }

        beginTest ("warmth raises red against blue");
        {
            LookSettings s;
            s.warmth = 1;
            auto warm = grade (paramsFor (s), 0.5f, 0.5f, 0.5f), plain = grade (studio, 0.5f, 0.5f, 0.5f);
            expect (warm[0] / warm[2] > plain[0] / plain[2] * 1.1f);
        }

        beginTest ("tint +1 moves towards magenta (green down against red and blue); 0 changes nothing");
        {
            LookSettings s;
            expectEquals (paramsFor (s).tint, 0.0f);
            auto plain = grade (studio, 0.5f, 0.5f, 0.5f);
            auto same = grade (paramsFor (s), 0.5f, 0.5f, 0.5f);
            expectRgb (same.data(), { plain[0], plain[1], plain[2] }, 0, "tint 0");

            s.tint = 1;
            expectEquals (paramsFor (s).tint, 1.0f);
            auto magenta = grade (paramsFor (s), 0.5f, 0.5f, 0.5f);
            expectWithinAbsoluteError (magenta[1], plain[1] * 0.94f, 1e-4f);
            expectWithinAbsoluteError (magenta[0], plain[0] * 1.03f, 1e-4f);
            expectWithinAbsoluteError (magenta[2], plain[2] * 1.03f, 1e-4f);

            s.tint = -1;
            auto green = grade (paramsFor (s), 0.5f, 0.5f, 0.5f);
            expect (green[1] / green[0] > plain[1] / plain[0] * 1.05f);
        }

        auto dir = juce::File::createTempFile ("look");
        dir.createDirectory();

        beginTest ("writeCube writes a 33^3 table, red changing fastest");
        {
            auto f = dir.getChildFile ("look.cube");
            expect (writeCube (studio, f));
            expect (! writeCube (studio, dir.getChildFile ("missing folder/look.cube")), "a failed write says so");
            juce::StringArray lines;
            lines.addLines (f.loadFileAsString());
            lines.removeEmptyStrings();
            expectEquals (lines[0], juce::String ("LUT_3D_SIZE 33"));
            expectEquals (lines.size() - 1, 35937);

            auto rgbAt = [&] (int line) { auto t = juce::StringArray::fromTokens (lines[line], " ", ""); return std::array<float, 3> { t[0].getFloatValue(), t[1].getFloatValue(), t[2].getFloatValue() }; };
            auto row = [&] (int r, int g, int b) { return 1 + r + 33 * g + 33 * 33 * b; };
            expectRgb (rgbAt (row (0, 0, 0)).data(), { 0, 0.004f, 0.03f }, 1e-4f, "first");
            expectRgb (rgbAt (row (16, 16, 16)).data(), { 0.467957f, 0.469319f, 0.470157f }, 1e-4f, "middle grey");
            expect (rgbAt (row (32, 0, 0))[0] > rgbAt (row (0, 0, 32))[0], "red changes fastest");
            expect (rgbAt (row (0, 0, 32))[2] > rgbAt (row (32, 0, 0))[2], "blue changes slowest");
        }

        beginTest ("the HLG cube puts reference white where the script does");
        {
            auto f = dir.getChildFile ("hlg.cube");
            expect (writeHlgCube (f));
            juce::StringArray lines;
            lines.addLines (f.loadFileAsString());
            lines.removeEmptyStrings();
            expectEquals (lines[0], juce::String ("LUT_3D_SIZE 65"));
            expectEquals (lines.size() - 1, 65 * 65 * 65);
            // HLG 0.75 is grid point 48; the script's hlg_to_sdr gives 247/255 for it.
            auto t = juce::StringArray::fromTokens (lines[1 + 48 + 65 * 48 + 65 * 65 * 48], " ", "");

            for (int c = 0; c < 3; ++c)
                expectWithinAbsoluteError (t[c].getFloatValue() * 255.0f, 247.0f, 3.0f);

            expectEquals (lines[1], juce::String ("0.00000 0.00000 0.00000"));
        }

        dir.deleteRecursively();

        // One frame as the script frames it: 1920x1080 source, 1080x1920 out, face size 200 at (900, 500),
        // which gives the crop below (top held at the bottom edge of the source).
        constexpr int ow = 1080, oh = 1920;
        CropRect crop { 618.75f, 80.0f, 562.5f, 1000.0f };
        FacePath path;
        path.cx = { 900.0f };
        path.cy = { 500.0f };
        path.size = 200;

        beginTest ("the vignette is the script's mask, cut where the script cuts it");
        {
            auto mask = vignetteMask (ow, oh, studio);
            expectEquals (mask.getWidth(), 2 * ow);
            expectEquals (mask.getHeight(), 2 * oh);
            // Values from the approved reference script's Framer(1920, 1080, 1080, 1920, 200).mask
            expectEquals ((int) mask.getPixelAt (ow, oh).getRed(), 255);
            expectEquals ((int) mask.getPixelAt (0, 0).getRed(), 180);
            expectEquals ((int) mask.getPixelAt (100, 200).getRed(), 182);

            auto cut = vignetteCut (crop, path, 0, ow, oh);
            expectEquals (cut.x, ow - 540);
            expectEquals (cut.y, oh - 902);
        }

        beginTest ("the preview is gradePixel of the vignetted frame, and matches the script");
        {
            juce::Image frame (juce::Image::RGB, ow, oh, false);
            frame.clear (frame.getBounds(), juce::Colour ((juce::uint8) 154, (juce::uint8) 120, (juce::uint8) 89));
            LookPreview preview;
            preview.set (studio);
            preview.apply (frame, vignetteCut (crop, path, 0, ow, oh));

            // Script: Framer.frame of the flat frame, then grade(); vignetted value and graded result * 255.
            struct Spot { int x, y; float vr, vg, vb; float r, g, b; };

            for (auto s : { Spot { 540, 960, 153, 120, 89, 140.684f, 113.321f, 87.515f },
                            Spot { 0, 0, 127, 99, 73, 117.257f, 94.754f, 73.954f },
                            Spot { 1079, 1919, 124, 97, 72, 114.576f, 92.984f, 73.11f } })
            {
                auto px = frame.getPixelAt (s.x, s.y);
                float got[3] { px.getRed() / 255.0f, px.getGreen() / 255.0f, px.getBlue() / 255.0f };
                auto mine = grade (studio, s.vr / 255.0f, s.vg / 255.0f, s.vb / 255.0f);
                auto at = juce::String (s.x) + "," + juce::String (s.y);
                expectRgb (got, { mine[0], mine[1], mine[2] }, step, "gradePixel at " + at);
                expectRgb (got, { s.r / 255, s.g / 255, s.b / 255 }, 2 * step, "script at " + at);
            }
        }
    }
};

static VideoLookTests videoLookTests;
}
