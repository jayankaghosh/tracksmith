#include "TestHelpers.h"
#include "video/FaceTrack.h"

namespace ts
{
struct FaceTrackTests : juce::UnitTest
{
    FaceTrackTests() : juce::UnitTest ("FaceTrack", "Tracksmith") {}

    using Frames = std::vector<std::vector<Face>>;
    static constexpr int W = 1920, H = 1080;
    static constexpr double fps = 25.0;

    /** One face moving from (x0, y0) to (x1, y1) over n frames. */
    static Frames line (int n, float x0, float y0, float x1, float y1, float size = 200)
    {
        Frames f ((size_t) n);

        for (int i = 0; i < n; ++i)
        {
            auto t = n > 1 ? (float) i / (float) (n - 1) : 0.0f;
            f[(size_t) i].push_back ({ x0 + t * (x1 - x0), y0 + t * (y1 - y0), size, 0.9f });
        }

        return f;
    }

    float biggestStep (const std::vector<float>& v)
    {
        float most = 0;

        for (size_t i = 1; i < v.size(); ++i)
            most = juce::jmax (most, std::abs (v[i] - v[i - 1]));

        return most;
    }

    void expectInside (CropRect r, int srcW, int srcH, const juce::String& what)
    {
        expect (r.x >= -0.01f && r.y >= -0.01f && r.x + r.w <= (float) srcW + 0.01f && r.y + r.h <= (float) srcH + 0.01f,
                what + ": " + juce::String (r.x) + "," + juce::String (r.y) + " " + juce::String (r.w) + "x" + juce::String (r.h));
    }

    void runTest() override
    {
        beginTest ("one face moving in a line gives a path through its positions, one point per frame");
        {
            auto faces = line (250, 400, 500, 1400, 600);
            auto path = followFace (faces, {}, fps, W, H, 0.0);
            expectEquals ((int) path.cx.size(), 250);
            expectEquals ((int) path.cy.size(), 250);
            expectWithinAbsoluteError (path.size, 200.0f, 0.01f);

            for (int i : { 0, 60, 125, 200, 249 })
            {
                expectWithinAbsoluteError (path.cx[(size_t) i], faces[(size_t) i][0].cx, 1.0f);
                expectWithinAbsoluteError (path.cy[(size_t) i], faces[(size_t) i][0].cy, 1.0f);
            }

            // Smoothing keeps a straight line straight (away from the ends).
            auto smooth = followFace (faces, {}, fps, W, H);
            expectWithinAbsoluteError (smooth.cx[125], faces[125][0].cx, 2.0f);
        }

        beginTest ("a larger face appearing halfway doesn't take over from the marked one");
        {
            auto faces = line (200, 500, 500, 600, 500);

            for (size_t i = 100; i < faces.size(); ++i)
                faces[i].push_back ({ 1500, 400, 260, 0.95f });

            auto path = followFace (faces, { 1.0, 510, 500 }, fps, W, H);

            for (size_t i = 0; i < path.cx.size(); ++i)
                expect (path.cx[i] < 700, "frame " + juce::String ((int) i) + " went to " + juce::String (path.cx[i]));

            expectWithinAbsoluteError (path.size, 200.0f, 0.01f);

            // Marked on the second face, that one is followed instead.
            auto other = followFace (faces, { 6.0, 1490, 410 }, fps, W, H);
            expectWithinAbsoluteError (other.cx[150], 1500.0f, 1.0f);
            expectWithinAbsoluteError (other.size, 260.0f, 0.01f);
        }

        beginTest ("with no mark, the largest face at the start is followed");
        {
            auto faces = line (100, 500, 500, 500, 500, 150);

            for (auto& f : faces)
                f.push_back ({ 1400, 500, 240, 0.9f });

            expectWithinAbsoluteError (followFace (faces, {}, fps, W, H).cx[50], 1400.0f, 1.0f);
        }

        beginTest ("a stray one-frame detection far away is ignored");
        {
            auto faces = line (100, 600, 500, 600, 500);
            faces[50] = { { 1700, 200, 200, 0.9f } };   // the real face missed, a stray of the same size elsewhere
            faces[70].push_back ({ 1700, 900, 210, 0.99f });
            auto path = followFace (faces, {}, fps, W, H, 0.0);
            expectWithinAbsoluteError (path.cx[50], 600.0f, 1.0f);
            expectWithinAbsoluteError (path.cx[70], 600.0f, 1.0f);
            expectWithinAbsoluteError (path.cy[50], 500.0f, 1.0f);
        }

        beginTest ("a 3 s gap holds then eases, never jumping");
        {
            auto faces = line (300, 400, 500, 400, 500);

            for (size_t i = 150; i < 300; ++i)
                faces[i][0].cx = 1500;

            for (size_t i = 75; i < 150; ++i)   // 3 s at 25 fps with no face at all
                faces[i].clear();

            auto path = followFace (faces, {}, fps, W, H);
            expectEquals ((int) path.cx.size(), 300);
            expect (biggestStep (path.cx) <= 0.02f * W, "step " + juce::String (biggestStep (path.cx)));
            expectWithinAbsoluteError (path.cx[30], 400.0f, 1.0f);
            expectWithinAbsoluteError (path.cx[270], 1500.0f, 1.0f);
        }

        beginTest ("a second person in view never takes over while the followed face is gone for 3 s");
        {
            auto faces = line (300, 500, 500, 500, 500);

            for (size_t i = 100; i < 175; ++i)   // 3 s at 25 fps without the followed face
                faces[i].clear();

            for (auto& f : faces)
                f.push_back ({ 1300, 500, 200, 0.95f });   // same size, 800 px away, the whole time

            for (auto mark : { FaceMark { 1.0, 505, 495 }, FaceMark { 10.0, 500, 500 } })   // marked before or after the gap
            {
                auto path = followFace (faces, mark, fps, W, H);

                for (size_t i = 0; i < path.cx.size(); ++i)
                    expect (std::abs (path.cx[i] - 500) < 1.0f, "frame " + juce::String ((int) i) + " went to " + juce::String (path.cx[i]));

                expectWithinAbsoluteError (path.cy[250], 500.0f, 1.0f);
            }

            // The other person missed by the detector on the last frame before the gap (99, or 175 walking
            // back from a mark after it): still never taken.
            auto holes = faces;
            holes[99].pop_back();
            holes[175].pop_back();

            for (auto mark : { FaceMark { 1.0, 505, 495 }, FaceMark { 10.0, 500, 500 } })
            {
                auto path = followFace (holes, mark, fps, W, H);

                for (size_t i = 0; i < path.cx.size(); ++i)
                    expect (std::abs (path.cx[i] - 500) < 1.0f, "missed before the gap, frame " + juce::String ((int) i) + " went to " + juce::String (path.cx[i]));
            }

            // Marked on that very frame (the walk starts beside the gap with the other person unseen).
            for (auto [mark, missed] : { std::pair { FaceMark { 3.96, 500, 500 }, 99 }, { FaceMark { 7.0, 500, 500 }, 175 } })
            {
                auto marked = faces;
                marked[(size_t) missed].pop_back();
                auto path = followFace (marked, mark, fps, W, H);

                for (size_t i = 0; i < path.cx.size(); ++i)
                    expect (std::abs (path.cx[i] - 500) < 1.0f, "marked at " + juce::String (missed) + ", frame " + juce::String ((int) i) + " went to " + juce::String (path.cx[i]));
            }

            // The followed face comes back 350 px away, nearer its old place than the other person: it is
            // followed there, and the path never heads past it towards the other person.
            auto moved = faces;

            for (size_t i = 175; i < moved.size(); ++i)
                moved[i][0].cx = 850;

            auto path = followFace (moved, { 1.0, 500, 500 }, fps, W, H, 0.0);
            expectWithinAbsoluteError (path.cx[250], 850.0f, 1.0f);

            for (size_t i = 0; i < path.cx.size(); ++i)
                expect (path.cx[i] >= 499.0f && path.cx[i] <= 851.0f, "frame " + juce::String ((int) i) + " went to " + juce::String (path.cx[i]));
        }

        beginTest ("a singer who walks out and comes back alone on the other side is followed again");
        {
            auto faces = line (300, 400, 500, 400, 500);

            for (size_t i = 100; i < 150; ++i) faces[i].clear();
            for (size_t i = 150; i < 300; ++i) faces[i][0].cx = 1500;

            auto path = followFace (faces, { 1.0, 400, 500 }, fps, W, H, 0.0);
            expectWithinAbsoluteError (path.cx[250], 1500.0f, 1.0f);
        }

        beginTest ("the singer reappearing where another person was last seen is followed, not held off");
        {
            auto faces = line (300, 500, 500, 500, 500);

            for (size_t i = 0; i <= 100; ++i) faces[i].push_back ({ 800, 500, 200, 0.95f });   // gone after frame 100
            for (size_t i = 110; i < 120; ++i) faces[i].clear();
            for (size_t i = 120; i < 300; ++i) faces[i][0].cx = 770;

            auto path = followFace (faces, { 1.0, 500, 500 }, fps, W, H, 0.0);
            expectWithinAbsoluteError (path.cx[200], 770.0f, 1.0f);
            expectWithinAbsoluteError (path.cx[299], 770.0f, 1.0f);
        }

        beginTest ("a singer who jumps far and flickers once is picked up again when alone");
        {
            auto faces = line (300, 400, 500, 400, 500);

            for (size_t i = 100; i < 102; ++i) faces[i].clear();
            for (size_t i = 102; i < 300; ++i) faces[i][0].cx = 1700;
            faces[105].clear();

            auto path = followFace (faces, { 1.0, 400, 500 }, fps, W, H, 0.0);
            expectWithinAbsoluteError (path.cx[200], 1700.0f, 1.0f);
        }

        beginTest ("after a dark stage where both people are lost, the other person coming back first is not taken");
        {
            auto faces = line (300, 500, 500, 500, 500);

            for (auto& f : faces) f.push_back ({ 800, 500, 200, 0.95f });
            for (size_t i = 100; i < 125; ++i) faces[i].clear();
            faces[125].erase (faces[125].begin());   // the other person is back a frame before the singer

            auto later = faces;   // the singer lost a few frames after the other person
            for (size_t i = 100; i < 103; ++i) later[i] = { { 500, 500, 200, 0.9f } };

            for (auto* f : { &faces, &later })
            {
                auto path = followFace (*f, { 1.0, 500, 500 }, fps, W, H, 0.0);

                for (size_t i = 0; i < path.cx.size(); ++i)
                    expect (std::abs (path.cx[i] - 500) < 1.0f, "frame " + juce::String ((int) i) + " went to " + juce::String (path.cx[i]));
            }
        }

        beginTest ("in a duet where the partner is lost first and back first, the singer looking down a little later is not swapped for them");
        {
            // Partner lost on frames 100..(partnerBack - 1), singer lost on 110..(singerBack - 1).
            for (auto [partnerBack, singerBack] : { std::pair { 125, 140 },     // the partner back 0.6 s first
                                                    std::pair { 115, 140 },     // the partner back 1 s first
                                                    std::pair { 125, 150 } })   // only the partner back for 1 s, then the singer beside them
            {
                auto faces = line (400, 500, 500, 500, 500);

                for (size_t i = 0; i < faces.size(); ++i)
                {
                    if (i >= 110 && i < (size_t) singerBack) faces[i].clear();
                    if (i < 100 || i >= (size_t) partnerBack) faces[i].push_back ({ 800, 500, 200, 0.95f });
                }

                auto path = followFace (faces, { 1.0, 500, 500 }, fps, W, H, 0.0);

                for (size_t i = 0; i < path.cx.size(); ++i)
                    expect (std::abs (path.cx[i] - 500) < 1.0f, "partner back " + juce::String (partnerBack) + ", singer " + juce::String (singerBack)
                                                                    + ": frame " + juce::String ((int) i) + " went to " + juce::String (path.cx[i]));
            }
        }

        beginTest ("a close-up singer and a smaller partner lost in turn are never swapped, whichever way the sizes compare");
        {
            struct Case { float partnerSize; int partnerLost, partnerBack, singerLost, singerBack; };

            for (auto partnerX : { 800.0f, 1200.0f })
                for (auto c : { Case { 200, 100, 151, 140, 170 }, Case { 185, 100, 151, 140, 170 },
                                Case { 200, 100, 161, 140, 190 }, Case { 185, 100, 161, 140, 190 },
                                Case { 185, 100, 125, 110, 140 } })
                {
                    auto faces = line (400, 500, 500, 500, 500, 300);

                    for (size_t i = 0; i < faces.size(); ++i)
                    {
                        if (i >= (size_t) c.singerLost && i < (size_t) c.singerBack) faces[i].clear();
                        if (i < (size_t) c.partnerLost || i >= (size_t) c.partnerBack) faces[i].push_back ({ partnerX, 500, c.partnerSize, 0.95f });
                    }

                    auto path = followFace (faces, { 1.0, 500, 500 }, fps, W, H, 0.0);
                    auto what = juce::String (c.partnerSize) + " px at " + juce::String (partnerX) + ", partner back " + juce::String (c.partnerBack)
                              + ", singer " + juce::String (c.singerBack);

                    for (size_t i = 0; i < path.cx.size(); ++i)
                        expect (std::abs (path.cx[i] - 500) < 1.0f, what + ": frame " + juce::String ((int) i) + " went to " + juce::String (path.cx[i]));
                }
        }

        beginTest ("a singer who walks away from the start keeps being followed when someone enters where they began");
        {
            auto faces = line (101, 500, 500, 1200, 500);
            faces.resize (200, { { 1200, 500, 200, 0.9f } });

            for (size_t i = 100; i < 200; ++i) faces[i].push_back ({ 600, 500, 200, 0.95f });

            auto path = followFace (faces, { 0.0, 500, 500 }, fps, W, H, 0.0);
            expectWithinAbsoluteError (path.cx[100], 1200.0f, 1.0f);

            for (size_t i = 100; i < 200; ++i)
                expectWithinAbsoluteError (path.cx[i], 1200.0f, 1.0f);
        }

        beginTest ("the singer coming back near another person who is still in view is followed, not held forever");
        {
            auto faces = line (300, 500, 500, 500, 500);

            for (size_t i = 100; i < 110; ++i) faces[i].clear();
            for (size_t i = 110; i < 300; ++i) faces[i][0].cx = 750;
            for (auto& f : faces) f.push_back ({ 900, 500, 200, 0.95f });

            auto path = followFace (faces, { 1.0, 500, 500 }, fps, W, H, 0.0);
            expectWithinAbsoluteError (path.cx[200], 750.0f, 1.0f);
            expectWithinAbsoluteError (path.cx[299], 750.0f, 1.0f);

            for (size_t i = 0; i < path.cx.size(); ++i)
                expect (path.cx[i] <= 751.0f, "frame " + juce::String ((int) i) + " went to " + juce::String (path.cx[i]));
        }

        beginTest ("known limit: a face never seen beside the singer, alone for half a second in a long gap, is taken for them");
        {
            auto faces = line (300, 500, 500, 500, 500);

            for (size_t i = 100; i < 300; ++i) faces[i].clear();

            auto shortVisit = faces;
            for (size_t i = 150; i < 160; ++i) shortVisit[i].push_back ({ 1300, 500, 200, 0.9f });   // 0.4 s: not taken
            for (size_t i = 150; i < 175; ++i) faces[i].push_back ({ 1300, 500, 200, 0.9f });        // 1 s: taken

            auto path = followFace (faces, { 1.0, 500, 500 }, fps, W, H, 0.0);
            expectWithinAbsoluteError (path.cx[160], 1300.0f, 1.0f);

            for (auto x : followFace (shortVisit, { 1.0, 500, 500 }, fps, W, H, 0.0).cx)
                expectWithinAbsoluteError (x, 500.0f, 1.0f);
        }

        beginTest ("a face missing at the start and end holds its first and last place");
        {
            auto faces = line (100, 700, 400, 700, 400);

            for (size_t i = 0; i < 20; ++i) faces[i].clear();
            for (size_t i = 80; i < 100; ++i) faces[i].clear();

            auto path = followFace (faces, {}, fps, W, H);
            expectWithinAbsoluteError (path.cx.front(), 700.0f, 0.5f);
            expectWithinAbsoluteError (path.cx.back(), 700.0f, 0.5f);
        }

        beginTest ("smoothing keeps a constant input constant");
        {
            auto path = followFace (line (120, 960, 400, 960, 400), {}, fps, W, H, 2.0);

            for (size_t i = 0; i < path.cx.size(); ++i)
            {
                expectWithinAbsoluteError (path.cx[i], 960.0f, 0.01f);
                expectWithinAbsoluteError (path.cy[i], 400.0f, 0.01f);
            }
        }

        beginTest ("no faces at all gives a centred path");
        {
            auto path = followFace (Frames (40), {}, fps, W, H);
            expectEquals ((int) path.cx.size(), 40);
            expectWithinAbsoluteError (path.cx[10], W / 2.0f, 0.01f);
            expect (path.size > 0);
            expect (followFace ({}, {}, fps, W, H).cx.empty());
        }

        beginTest ("9:16 crops of a 16:9 source keep their shape and never leave the source");
        {
            for (auto [x, y] : { std::pair { 0.0f, 0.0f }, { (float) W, 0.0f }, { 0.0f, (float) H }, { (float) W, (float) H }, { W / 2.0f, H / 2.0f } })
                for (auto framing : { 0.0f, 0.5f, 1.0f })
                {
                    auto path = followFace (line (10, x, y, x, y, 150), {}, fps, W, H);
                    auto r = cropAt (path, 5, W, H, 1080, 1920, framing);
                    expectInside (r, W, H, "corner " + juce::String (x) + "," + juce::String (y));
                    expectWithinAbsoluteError (r.w / r.h, 1080.0f / 1920.0f, 0.001f);
                    expect (r.h >= H / 2.0f - 0.01f, "zoomed past 2x");
                }

            // Framing 0.5 is 1.5x: a 720 px tall crop, the face 0.30 from the top.
            auto path = followFace (line (10, 960, 500, 960, 500, 150), {}, fps, W, H);
            auto r = cropAt (path, 3, W, H, 1080, 1920, 0.5f);
            expectWithinAbsoluteError (r.h, 720.0f, 0.5f);
            expectWithinAbsoluteError (r.y, 500.0f - 0.30f * 720.0f, 0.5f);
            expectWithinAbsoluteError (r.x + r.w / 2, 960.0f, 0.5f);

            // A huge face can't zoom out past the full height.
            auto big = followFace (line (10, 960, 540, 960, 540, 900), {}, fps, W, H);
            expectWithinAbsoluteError (cropAt (big, 0, W, H, 1080, 1920, 0.0f).h, (float) H, 0.5f);
        }

        beginTest ("landscape shows the whole frame at framing 0 and zooms the same way otherwise");
        {
            auto path = followFace (line (10, 1700, 200, 1700, 200, 100), {}, fps, W, H);
            auto full = cropAt (path, 0, W, H, 1920, 1080, 0.0f);
            expectWithinAbsoluteError (full.x, 0.0f, 0.01f);
            expectWithinAbsoluteError (full.y, 0.0f, 0.01f);
            expectWithinAbsoluteError (full.w, (float) W, 0.01f);
            expectWithinAbsoluteError (full.h, (float) H, 0.01f);

            auto close = cropAt (path, 0, W, H, 1920, 1080, 1.0f);
            expectWithinAbsoluteError (close.h, H / 2.0f, 0.5f);   // 2.0x
            expectWithinAbsoluteError (close.w / close.h, 1920.0f / 1080.0f, 0.001f);
            expectInside (close, W, H, "landscape close");
        }

        beginTest ("a portrait 1080x1920 source works the same");
        {
            constexpr int pw = 1080, ph = 1920;

            for (auto [x, y] : { std::pair { 0.0f, 0.0f }, { (float) pw, (float) ph }, { 540.0f, 700.0f } })
            {
                auto path = followFace (line (30, x, y, x, y, 250), { 0.4, x, y }, fps, pw, ph);
                expectWithinAbsoluteError (path.cx[15], x, 0.5f);

                for (auto framing : { 0.25f, 0.5f, 1.0f })
                {
                    auto r = cropAt (path, 15, pw, ph, 1080, 1920, framing);
                    expectInside (r, pw, ph, "portrait");
                    expectWithinAbsoluteError (r.w / r.h, 1080.0f / 1920.0f, 0.001f);
                    expect (r.h >= ph / 2.0f - 0.01f);
                }
            }
        }

        beginTest ("the output size is the format's");
        {
            VideoProject p;
            p.info.width = 3840; p.info.height = 2160;
            p.orientation = Orientation::portrait; p.format = "reels";
            expect (outputSize (p) == juce::Point<int> (1080, 1920));
            p.format = "instagram";
            expect (outputSize (p) == juce::Point<int> (1080, 1350));
            p.orientation = Orientation::landscape; p.format = "youtube4k";
            expect (outputSize (p) == juce::Point<int> (3840, 2160));
            p.format = "cinematic";
            expect (outputSize (p) == juce::Point<int> (1920, 804));
        }

        beginTest ("zoom is 1 + framing in every format, from the largest crop of the output's aspect, even with a big face");
        {
            VideoProject p;
            p.info.width = W; p.info.height = H;
            auto big = followFace (line (10, 960, 540, 960, 540, 700), {}, fps, W, H);

            for (auto o : { Orientation::landscape, Orientation::portrait })
                for (auto& f : formatsFor (o, p.info))
                {
                    p.orientation = o;
                    p.format = f.id;
                    auto aspect = (float) f.width / (float) f.height;
                    auto fullH = std::min ((float) H, W / aspect);
                    float lastH = 1e9f, lastZoom = 0;

                    for (auto framing : { 0.0f, 0.1f, 0.4f, 0.7f, 1.0f })
                    {
                        p.framing = framing;
                        auto r = projectCrop (p, big, 5);
                        expect (zoomOf (p, big) == 1.0f + framing, f.name + " zoom");
                        expectWithinAbsoluteError (r.h, fullH / (1.0f + framing), 0.5f, f.name + " crop height");
                        expectWithinAbsoluteError (r.w / r.h, aspect, 0.01f, f.name + " aspect");
                        expectInside (r, W, H, f.name);
                        expect (r.h < lastH && zoomOf (p, big) > lastZoom, f.name + " closer at every step");
                        lastH = r.h;
                        lastZoom = zoomOf (p, big);
                    }
                }

            p.framing = 0.4f;
            expectEquals (zoomOf (p, big), 1.4f);
            p.framing = 1.0f;
            expectEquals (zoomOf (p, big), 2.0f);
        }

        beginTest ("a 16:9 source in YouTube 16:9 at 1.0x is the whole frame; in Reels 9:16 a full-height crop on the face");
        {
            VideoProject p;
            p.info.width = W; p.info.height = H;
            p.orientation = Orientation::landscape; p.format = "youtube"; p.framing = 0;
            auto path = followFace (line (10, 1200, 400, 1200, 400, 150), {}, fps, W, H);
            expect (! cropsFrame (p));
            auto whole = projectCrop (p, path, 3);
            expect (whole.x == 0 && whole.y == 0 && whole.w == (float) W && whole.h == (float) H);
            expectEquals (zoomOf (p, path), 1.0f);

            p.framing = 0.5f;
            expect (cropsFrame (p), "zoomed in, the crop follows the face");
            expectWithinAbsoluteError (projectCrop (p, path, 3).x + projectCrop (p, path, 3).w / 2, 1200.0f, 0.5f);

            p.orientation = Orientation::portrait; p.format = "reels"; p.framing = 0;
            expect (cropsFrame (p), "another aspect always crops");
            auto r = projectCrop (p, path, 3);
            expectWithinAbsoluteError (r.h, (float) H, 0.01f);
            expectWithinAbsoluteError (r.w, H * 9.0f / 16.0f, 0.01f);
            expectWithinAbsoluteError (r.x + r.w / 2, 1200.0f, 0.5f);
            expectEquals (zoomOf (p, path), 1.0f);

            p.format = "square";   // the square crop follows too
            expectWithinAbsoluteError (projectCrop (p, path, 3).x + projectCrop (p, path, 3).w / 2, 1200.0f, 0.5f);
        }
    }
};

static FaceTrackTests faceTrackTests;
}
