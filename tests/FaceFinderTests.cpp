#include "TestHelpers.h"
#include "video/FaceFinder.h"

namespace ts
{
struct FaceFinderTests : juce::UnitTest
{
    FaceFinderTests() : juce::UnitTest ("FaceFinder", "Tracksmith") {}

    // tests/data/face.jpg (640x360): the face's centre and box height, as YuNet finds them.
    static constexpr float photoX = 394.7f, photoY = 175.4f, photoSize = 135.6f;

    static juce::File photo() { return juce::File (TS_TEST_DATA_DIR).getChildFile ("face.jpg"); }

    /** A synthetic YuNet output for a 640x640 input with `cells` set: (stride index, row, col, cls, obj, dx, dy, log w, log h). */
    struct Cell { int s, row, col; float cls, obj, dx, dy, lw, lh; };

    std::vector<Face> decode (std::initializer_list<Cell> cells, float threshold = 0.6f)
    {
        constexpr int strides[] { 8, 16, 32 };
        std::vector<float> cls[3], obj[3], bbox[3];

        for (int i = 0; i < 3; ++i)
        {
            auto n = (size_t) (640 / strides[i]) * (size_t) (640 / strides[i]);
            cls[i].assign (n, 0.0f);
            obj[i].assign (n, 0.0f);
            bbox[i].assign (n * 4, 0.0f);
        }

        for (auto& c : cells)
        {
            auto idx = (size_t) (c.row * (640 / strides[c.s]) + c.col);
            cls[c.s][idx] = c.cls;
            obj[c.s][idx] = c.obj;
            bbox[c.s][idx * 4 + 0] = c.dx;
            bbox[c.s][idx * 4 + 1] = c.dy;
            bbox[c.s][idx * 4 + 2] = c.lw;
            bbox[c.s][idx * 4 + 3] = c.lh;
        }

        const float* c[3] { cls[0].data(), cls[1].data(), cls[2].data() };
        const float* o[3] { obj[0].data(), obj[1].data(), obj[2].data() };
        const float* b[3] { bbox[0].data(), bbox[1].data(), bbox[2].data() };
        return decodeYunet (c, o, b, 640, 640, threshold);
    }

    void runTest() override
    {
        beginTest ("YuNet's output is decoded per stride: centre from the cell, size from exp, score sqrt (cls * obj)");
        {
            // Stride 16, row 10, col 20: centre (20.5 * 16, 10.25 * 16), box e^2 * 16 tall.
            auto faces = decode ({ { 1, 10, 20, 0.81f, 1.0f, 0.5f, 0.25f, 1.5f, 2.0f } });
            expectEquals ((int) faces.size(), 1);

            if (faces.size() == 1)
            {
                expectWithinAbsoluteError (faces[0].cx, 328.0f, 0.01f);
                expectWithinAbsoluteError (faces[0].cy, 164.0f, 0.01f);
                expectWithinAbsoluteError (faces[0].size, std::exp (2.0f) * 16.0f, 0.01f);
                expectWithinAbsoluteError (faces[0].score, 0.9f, 0.001f);
            }

            // Stride 8 and 32 use their own grids (80 and 20 cells across).
            faces = decode ({ { 0, 2, 79, 1.0f, 1.0f, 0, 0, 0, 0 }, { 2, 19, 0, 1.0f, 1.0f, 0, 0, 0, 0 } });
            expectEquals ((int) faces.size(), 2);

            for (auto& f : faces)
                expect ((std::abs (f.cx - 632) < 0.01f && std::abs (f.cy - 16) < 0.01f && std::abs (f.size - 8) < 0.01f)
                        || (std::abs (f.cx - 0) < 0.01f && std::abs (f.cy - 608) < 0.01f && std::abs (f.size - 32) < 0.01f));
        }

        beginTest ("YuNet faces under the threshold are dropped; scores are clamped to 0..1");
        {
            expect (decode ({ { 1, 5, 5, 0.5f, 0.6f, 0, 0, 1, 1 } }).empty());                      // sqrt (0.3) = 0.55
            expectEquals ((int) decode ({ { 1, 5, 5, 0.6f, 0.6f, 0, 0, 1, 1 } }).size(), 1);      // exactly 0.6
            auto clamped = decode ({ { 1, 5, 5, 1.7f, 1.0f, 0, 0, 1, 1 } });
            expect (clamped.size() == 1 && clamped[0].score <= 1.0f);
        }

        beginTest ("overlapping YuNet boxes are merged into the best; separate faces are kept");
        {
            // Two stride-16 cells next to each other with big boxes (~118 px): the same face.
            auto faces = decode ({ { 1, 10, 10, 0.8f, 0.8f, 0, 0, 2, 2 }, { 1, 10, 11, 0.95f, 0.95f, 0, 0, 2, 2 },
                                   { 1, 30, 30, 0.9f, 0.9f, 0, 0, 2, 2 } });
            expectEquals ((int) faces.size(), 2);

            if (faces.size() == 2)
            {
                expectWithinAbsoluteError (faces[0].score, 0.95f, 0.001f);   // best first
                expectWithinAbsoluteError (faces[0].cx, 176.0f, 0.01f);
                expectWithinAbsoluteError (faces[1].cx, 480.0f, 0.01f);
            }
        }

        beginTest ("face lists survive a save and load; a damaged file is refused");
        {
            auto file = test::tempDir().getChildFile ("faces.bin");
            std::vector<std::vector<Face>> lists { {}, { { 1, 2, 3, 0.9f } }, { { 4, 5, 6, 0.7f }, { 7, 8, 9, 0.8f } } };
            expect (saveFaces (file, lists).wasOk());
            auto back = loadFaces (file);
            expect (back.has_value());

            if (back)
            {
                expectEquals ((int) back->size(), 3);
                expect ((*back)[0].empty());
                expectEquals ((int) (*back)[2].size(), 2);
                expectWithinAbsoluteError ((*back)[2][1].size, 9.0f, 0.0f);
                expectWithinAbsoluteError ((*back)[1][0].score, 0.9f, 0.0f);
            }

            juce::MemoryBlock data;
            file.loadFileAsData (data);
            data.setSize (data.getSize() - 3);
            file.replaceWithData (data.getData(), data.getSize());
            expect (! loadFaces (file).has_value(), "a cut-short file");
            file.replaceWithText ("not faces at all");
            expect (! loadFaces (file).has_value(), "a stranger's file");
            expect (! loadFaces (file.getSiblingFile ("missing.bin")).has_value());
        }

        if (! FaceFinder::available())
        {
            logMessage ("faces can't be found in this build: the face finder tests are skipped");
            return;
        }

        beginTest ("the test photo has one face, found where it is");
        {
            auto image = juce::ImageFileFormat::loadFrom (photo());
            expect (image.isValid() && image.getWidth() == 640 && image.getHeight() == 360);
            std::vector<uint8_t> bgr ((size_t) 640 * 360 * 3);
            {
                juce::Image::BitmapData px (image, juce::Image::BitmapData::readOnly);

                for (int y = 0; y < 360; ++y)
                    for (int x = 0; x < 640; ++x)
                    {
                        auto c = px.getPixelColour (x, y);
                        auto* p = bgr.data() + ((size_t) y * 640 + (size_t) x) * 3;
                        p[0] = c.getBlue();
                        p[1] = c.getGreen();
                        p[2] = c.getRed();
                    }
            }

            FaceFinder finder (640, 360);
            auto faces = finder.find (bgr.data(), 640 * 3);
            expectEquals ((int) faces.size(), 1);

            if (faces.size() == 1)
            {
                logMessage ("photo face at " + juce::String (faces[0].cx, 1) + ", " + juce::String (faces[0].cy, 1)
                            + " size " + juce::String (faces[0].size, 1) + " score " + juce::String (faces[0].score, 2));
                expectWithinAbsoluteError (faces[0].cx, photoX, 0.05f * 640);
                expectWithinAbsoluteError (faces[0].cy, photoY, 0.05f * 360);
                expectWithinAbsoluteError (faces[0].size, photoSize, 0.25f * photoSize);
                expect (faces[0].score >= 0.6f);
            }

            std::vector<uint8_t> blank (bgr.size(), 0);
            expect (finder.find (blank.data(), 640 * 3).empty(), "a blank frame");
        }

        auto ffmpeg = findFfmpeg();

        if (! ffmpeg)
        {
            logMessage ("ffmpeg isn't installed: the live face pass test is skipped");
            return;
        }

        beginTest ("the face pass over a 2 s clip finds the face on every frame and reports progress to the end");
        {
            auto clip = test::tempDir().getChildFile ("face.mp4");
            juce::ChildProcess make;
            expect (make.start (juce::StringArray { ffmpeg->getFullPathName(), "-v", "error", "-loop", "1", "-i", photo().getFullPathName(),
                                                    "-t", "2", "-r", "25", "-pix_fmt", "yuv420p", clip.getFullPathName() }));
            make.waitForProcessToFinish (60000);

            juce::String error;
            auto info = probeVideo (clip, error);
            expect (info.has_value(), error);

            if (info)
            {
                float last = 0;
                auto faces = findFacesInVideo (clip, *info, [&] (float p) { expect (p >= last); last = p; return true; });
                expect (faces.has_value());

                if (faces)
                {
                    expectEquals ((int) faces->size(), 50);

                    for (size_t i = 0; i < faces->size(); ++i)
                        expect ((*faces)[i].size() == 1, "frame " + juce::String ((int) i));

                    if (! faces->empty() && ! faces->front().empty())
                        expectWithinAbsoluteError (faces->front()[0].cx, photoX, 0.05f * 640);
                }

                expectWithinAbsoluteError (last, 1.0f, 0.0f);
                expect (! findFacesInVideo (clip, *info, [] (float) { return false; }).has_value(), "a stopped pass gives nothing");

                auto cutShort = *info;   // ffmpeg ending at half the frames the file says it has
                cutShort.duration *= 2;
                expect (! findFacesInVideo (clip, cutShort, {}).has_value(), "a pass that ends early gives nothing");
            }
        }
    }
};

static FaceFinderTests faceFinderTests;
}
