#include "FaceTrack.h"
#include <algorithm>
#include <cmath>

namespace ts
{
namespace
{
float median (std::vector<float> v)
{
    auto mid = v.begin() + (std::ptrdiff_t) (v.size() / 2);
    std::nth_element (v.begin(), mid, v.end());
    auto m = *mid;

    if (v.size() % 2 == 0)
        m = 0.5f * (m + *std::max_element (v.begin(), mid));

    return m;
}

float distance (const Face& f, float x, float y) { return std::hypot (f.cx - x, f.cy - y); }

/** The script's smooth(): a Gaussian with the ends held (edge padding). */
std::vector<float> smooth (const std::vector<float>& x, double sigma)
{
    auto n = (int) x.size();
    auto r = (int) (3 * sigma) + 1;
    std::vector<double> k ((size_t) (2 * r + 1));
    double sum = 0;

    for (int i = -r; i <= r; ++i)
        sum += k[(size_t) (i + r)] = std::exp (-0.5 * (i / sigma) * (i / sigma));

    std::vector<float> out ((size_t) n);

    for (int i = 0; i < n; ++i)
    {
        double acc = 0;

        for (int j = -r; j <= r; ++j)
            acc += k[(size_t) (j + r)] * x[(size_t) juce::jlimit (0, n - 1, i + j)];

        out[(size_t) i] = (float) (acc / sum);
    }

    return out;
}
}

FacePath followFace (const std::vector<std::vector<Face>>& faces, const FaceMark& mark, double fps,
                     int width, int height, double smoothSeconds)
{
    auto n = (int) faces.size();
    fps = fps > 0 ? fps : 25.0;
    FacePath path;

    // Where to start: the marked face, or the largest one early on.
    int start = -1;
    Face first {};

    if (mark.time >= 0)
    {
        auto marked = juce::jlimit (0, juce::jmax (0, n - 1), (int) std::lround (mark.time * fps));

        // The marked frame, or the nearest frame that has a face.
        for (int d = 0; d < n && start < 0; ++d)
            for (auto f : { marked - d, marked + d })
                if (start < 0 && f >= 0 && f < n && ! faces[(size_t) f].empty())
                {
                    start = f;
                    first = *std::min_element (faces[(size_t) f].begin(), faces[(size_t) f].end(),
                                               [&] (auto& a, auto& b) { return distance (a, mark.x, mark.y) < distance (b, mark.x, mark.y); });
                }
    }
    else
    {
        // The first 10 % of the frames from the first face seen (it may come in late).
        auto from = (int) (std::find_if (faces.begin(), faces.end(), [] (auto& f) { return ! f.empty(); }) - faces.begin());

        for (int f = from; f < from + juce::jmax (1, n / 10) && f < n; ++f)
            for (auto& face : faces[(size_t) f])
                if (start < 0 || face.size > first.size)
                    start = f, first = face;
    }

    if (start < 0)
    {
        path.cx.assign ((size_t) n, (float) width / 2);
        path.cy.assign ((size_t) n, (float) height * 0.4f);
        path.size = (float) height * 0.12f;
        return path;
    }

    // Walk away from the start both ways, keeping to the same face. Other people are remembered as
    // rivals (at their last place, for 5 s after they were last seen, even when the detector misses
    // them) and never taken, so while the followed face is gone the path holds rather than moving to
    // someone else. A rival unseen for over `settle` no longer holds off a face the followed one could be.
    std::vector<const Face*> kept ((size_t) n, nullptr);
    kept[(size_t) start] = &first;
    auto window = (size_t) juce::jmax (1, (int) std::lround (5 * fps));   // sizes of the last 5 s: a singer may step closer
    auto longSide = (float) juce::jmax (width, height);
    auto speed = 0.5f * longSide;                                         // how far a face can move per second
    auto settle = juce::jmax (1, (int) std::lround (0.5 * fps));         // a face far away must stay this long, alone

    auto othersIn = [&] (int f, const Face* followed)
    {
        std::vector<Face> others;

        for (auto& face : faces[(size_t) f])
            if (&face != followed && distance (face, followed->cx, followed->cy) > 0.5f * followed->size)
                others.push_back (face);

        return others;
    };

    std::vector<std::pair<Face, int>> rivals;   // last place, frame last seen

    // Each face moves the nearest rival within `near` there, or becomes a new rival; old ones go.
    auto noteRivals = [&] (const std::vector<Face>& others, int f, float near)
    {
        for (auto& face : others)
        {
            auto r = std::min_element (rivals.begin(), rivals.end(), [&] (auto& a, auto& b)
                                       { return distance (face, a.first.cx, a.first.cy) < distance (face, b.first.cx, b.first.cy); });

            if (r != rivals.end() && distance (face, r->first.cx, r->first.cy) <= near)
                *r = { face, f };
            else
                rivals.push_back ({ face, f });
        }

        rivals.erase (std::remove_if (rivals.begin(), rivals.end(), [&] (auto& r) { return (size_t) std::abs (f - r.second) > window; }),
                      rivals.end());
    };

    // Both walks start knowing the people beside the start face, also from the nearest frame either
    // side that shows more than one face (the start frame may have missed someone).
    for (int step : { -1, 1 })
        for (int g = start + step; g >= 0 && g < n && (size_t) std::abs (g - start) <= window; g += step)
            if (faces[(size_t) g].size() > 1)
            {
                auto& near = *std::min_element (faces[(size_t) g].begin(), faces[(size_t) g].end(), [&] (auto& a, auto& b)
                                                { return distance (a, first.cx, first.cy) < distance (b, first.cx, first.cy); });
                noteRivals (othersIn (g, &near), g, first.size);
                break;
            }

    noteRivals (othersIn (start, &first), start, first.size);
    auto startRivals = rivals;

    for (int step : { 1, -1 })
    {
        std::vector<float> sizes { first.size };
        rivals = startRivals;
        auto last = start;

        for (int f = start + step; f >= 0 && f < n; f += step)
        {
            auto& prev = *kept[(size_t) last];
            auto typical = median (std::vector<float> (sizes.end() - (std::ptrdiff_t) std::min (sizes.size(), window), sizes.end()));
            auto reach = typical + std::min (0.25f * longSide, speed * (float) std::abs (f - last) / (float) fps);
            auto similar = [&] (const Face& face) { return face.size >= 0.6f * typical && face.size <= 1.6f * typical; };
            auto isRival = [&] (const Face& face)
            {
                auto d = distance (face, prev.cx, prev.cy);
                auto couldBeIt = similar (face) && d <= reach;

                return std::any_of (rivals.begin(), rivals.end(), [&] (auto& r)
                                    { return distance (face, r.first.cx, r.first.cy) < d && (! couldBeIt || std::abs (f - r.second) <= settle); });
            };

            const Face* best = nullptr;

            for (auto& face : faces[(size_t) f])
            {
                auto d = distance (face, prev.cx, prev.cy);

                if (similar (face) && d <= reach && ! isRival (face)
                    && (best == nullptr || d < distance (*best, prev.cx, prev.cy)))
                    best = &face;
            }

            // Out of reach: picked up again only when it's the one face in the picture, for half a second.
            if (best == nullptr && faces[(size_t) f].size() == 1 && similar (faces[(size_t) f][0]) && ! isRival (faces[(size_t) f][0]))
            {
                auto* lone = &faces[(size_t) f][0];
                auto stays = true;

                for (int g = f + step, k = 1; k < settle && stays; g += step, ++k)
                {
                    stays = g >= 0 && g < n && faces[(size_t) g].size() == 1
                            && distance (faces[(size_t) g][0], lone->cx, lone->cy) <= typical;
                    lone = stays ? &faces[(size_t) g][0] : lone;
                }

                if (stays)
                    best = &faces[(size_t) f][0];
            }

            if (best != nullptr)
            {
                kept[(size_t) f] = best;
                sizes.push_back (best->size);
                noteRivals (othersIn (f, best), f, reach);
                last = f;
            }
            else
            {
                // Follow the rivals as they move.
                std::vector<Face> seen;

                for (auto& face : faces[(size_t) f])
                    if (isRival (face))
                        seen.push_back (face);

                noteRivals (seen, f, reach);
            }
        }
    }

    // Fill the gaps by easing from one found face to the next (holding at the ends), then smooth.
    std::vector<float> cx ((size_t) n), cy ((size_t) n), keptSizes;
    int prev = -1;

    for (int f = 0; f <= n; ++f)
    {
        if (f < n && kept[(size_t) f] == nullptr)
            continue;

        auto* a = prev >= 0 ? kept[(size_t) prev] : kept[(size_t) f];
        auto* b = f < n ? kept[(size_t) f] : a;

        for (int g = prev + 1; g < f; ++g)
        {
            auto t = prev >= 0 && f < n ? (float) (g - prev) / (float) (f - prev) : 0.0f;
            cx[(size_t) g] = a->cx + t * (b->cx - a->cx);
            cy[(size_t) g] = a->cy + t * (b->cy - a->cy);
        }

        if (f < n)
        {
            cx[(size_t) f] = b->cx;
            cy[(size_t) f] = b->cy;
            keptSizes.push_back (b->size);
        }

        prev = f;
    }

    auto sigma = smoothSeconds * fps;
    path.cx = sigma > 0 ? smooth (cx, juce::jmax (sigma, 1.0)) : cx;
    path.cy = sigma > 0 ? smooth (cy, juce::jmax (sigma, 1.0)) : cy;
    path.size = median (keptSizes);
    return path;
}

CropRect cropAt (const FacePath& path, int frame, int srcW, int srcH, int outW, int outH, float framing)
{
    auto sw = (float) srcW, sh = (float) srcH, aspect = (float) outW / (float) outH;
    auto fullH = std::min (sh, sw / aspect);   // the tallest crop of the output's shape that fits

    // Same shape as the source (allowing for even-size rounding): framing 0 is the whole picture.
    if (framing <= 0 && std::abs (aspect - sw / sh) < 0.01f)
        return { 0, 0, sw, sh };

    auto fraction = 0.12f + 0.16f * framing;
    auto h = juce::jlimit (fullH / 2.0f, fullH, path.size / fraction);
    auto w = h * aspect;
    auto cx = sw / 2, cy = sh * 0.4f;

    if (! path.cx.empty())
    {
        auto i = (size_t) juce::jlimit (0, (int) path.cx.size() - 1, frame);
        cx = path.cx[i];
        cy = path.cy[i];
    }

    return { juce::jlimit (0.0f, std::max (0.0f, sw - w), cx - w / 2), juce::jlimit (0.0f, std::max (0.0f, sh - h), cy - 0.30f * h), w, h };
}

juce::Point<int> outputSize (const VideoProject& p)
{
    if (p.shape == Shape::vertical)
        return { 1080, 1920 };

    auto k = std::min (1.0, 1920.0 / std::max (1, std::max (p.info.width, p.info.height)));
    return { (int) (p.info.width * k) / 2 * 2, (int) (p.info.height * k) / 2 * 2 };
}

bool cropsFrame (const VideoProject& p)
{
    return p.shape == Shape::vertical || p.framing > 0;
}

CropRect projectCrop (const VideoProject& p, const FacePath& path, int frame)
{
    if (! cropsFrame (p))
        return { 0, 0, (float) p.info.width, (float) p.info.height };

    auto out = outputSize (p);
    return cropAt (path, frame, p.info.width, p.info.height, out.x, out.y, p.framing);
}

float zoomOf (const VideoProject& p, const FacePath& path)
{
    if (! cropsFrame (p))
        return 1.0f;

    auto out = outputSize (p);
    auto crop = projectCrop (p, path, 0);   // one face size for the clip: the same zoom on every frame
    auto fullH = std::min ((float) p.info.height, (float) p.info.width * (float) out.y / (float) out.x);
    return crop.h > 0 ? fullH / crop.h : 1.0f;
}
}
