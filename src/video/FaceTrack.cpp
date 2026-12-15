#include "FaceTrack.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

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
    const Face* first = nullptr;

    if (mark.time >= 0)
    {
        auto marked = juce::jlimit (0, juce::jmax (0, n - 1), (int) std::lround (mark.time * fps));

        // The marked frame, or the nearest frame that has a face.
        for (int d = 0; d < n && start < 0; ++d)
            for (auto f : { marked - d, marked + d })
                if (start < 0 && f >= 0 && f < n && ! faces[(size_t) f].empty())
                {
                    start = f;
                    first = &*std::min_element (faces[(size_t) f].begin(), faces[(size_t) f].end(),
                                                [&] (auto& a, auto& b) { return distance (a, mark.x, mark.y) < distance (b, mark.x, mark.y); });
                }
    }
    else
    {
        // The first 10 % of the frames from the first face seen (it may come in late).
        auto from = (int) (std::find_if (faces.begin(), faces.end(), [] (auto& f) { return ! f.empty(); }) - faces.begin());

        for (int f = from; f < from + juce::jmax (1, n / 10) && f < n; ++f)
            for (auto& face : faces[(size_t) f])
                if (start < 0 || face.size > first->size)
                    start = f, first = &face;
    }

    if (start < 0)
    {
        path.cx.assign ((size_t) n, (float) width / 2);
        path.cy.assign ((size_t) n, (float) height * 0.4f);
        path.size = (float) height * 0.12f;
        return path;
    }

    auto longSide = (float) juce::jmax (width, height);
    auto speed = 0.5f * longSide / (float) fps;                         // how far a face can move per frame
    auto window = juce::jmax (1, (int) std::lround (5 * fps));          // the longest gap one person is joined across
    auto settle = juce::jmax (1, (int) std::lround (0.5 * fps));        // a stand-in must be alone this long
    auto maxMiss = (int) std::lround (0.25 * fps);                      // frames a tracklet may skip

    // 1. Tracklets: each detection joins the nearest recent tracklet within a tight reach, nearest pairs first.
    struct Tracklet { int firstFrame, lastFrame; const Face* firstFace; const Face* lastFace; int next = -1, prev = -1; };
    std::vector<Tracklet> tracks;
    std::vector<std::vector<int>> trackOf (faces.size());   // per frame, per face: its tracklet
    std::vector<int> open;

    for (int f = 0; f < n; ++f)
    {
        auto& here = faces[(size_t) f];
        trackOf[(size_t) f].assign (here.size(), -1);
        open.erase (std::remove_if (open.begin(), open.end(), [&] (int t) { return f - tracks[(size_t) t].lastFrame > maxMiss + 1; }), open.end());
        std::vector<std::tuple<float, int, int>> pairs;   // distance, tracklet, face

        for (auto t : open)
        {
            auto& tr = tracks[(size_t) t];
            auto& a = *tr.lastFace;
            auto gate = a.size * (0.5f + 0.1f * (float) (f - tr.lastFrame - 1));

            for (size_t i = 0; i < here.size(); ++i)
                if (auto d = distance (here[i], a.cx, a.cy); d <= gate && here[i].size >= 0.7f * a.size && here[i].size <= 1.4f * a.size)
                    pairs.emplace_back (d, t, (int) i);
        }

        std::sort (pairs.begin(), pairs.end());
        std::vector<int> fed;

        for (auto [d, t, i] : pairs)
            if (trackOf[(size_t) f][(size_t) i] < 0 && std::find (fed.begin(), fed.end(), t) == fed.end())
            {
                trackOf[(size_t) f][(size_t) i] = t;
                tracks[(size_t) t].lastFrame = f;
                tracks[(size_t) t].lastFace = &here[(size_t) i];
                fed.push_back (t);
            }

        for (size_t i = 0; i < here.size(); ++i)
            if (trackOf[(size_t) f][i] < 0)
            {
                trackOf[(size_t) f][i] = (int) tracks.size();
                open.push_back ((int) tracks.size());
                tracks.push_back ({ f, f, &here[i], &here[i] });
            }
    }

    // 2. Identities: a tracklet that starts after another ended, near where it could have got to and
    // of a similar size, continues it. The cost is the distance plus how long the
    // face was lost (in `speed` units), so the most recently lost face is preferred, and when every lost
    // face finds a new tracklet the times cancel out and distance decides. Tracklets are in start order.
    std::vector<std::tuple<float, int, int>> links;   // cost, from, to

    for (size_t a = 0; a < tracks.size(); ++a)
    {
        auto& from = tracks[a];
        auto b = std::partition_point (tracks.begin(), tracks.end(), [&] (auto& t) { return t.firstFrame <= from.lastFrame; }) - tracks.begin();

        for (; b < (std::ptrdiff_t) tracks.size() && tracks[(size_t) b].firstFrame - from.lastFrame <= window; ++b)
        {
            auto& p = *from.lastFace;
            auto& q = *tracks[(size_t) b].firstFace;
            auto gap = (float) (tracks[(size_t) b].firstFrame - from.lastFrame);
            auto d = distance (q, p.cx, p.cy);

            // Symmetric: a link either way between two faces is judged the same, whichever was lost first.
            if (auto r = q.size / p.size; r >= 1.0f / 1.6f && r <= 1.6f && d <= std::max (p.size, q.size) + std::min (0.25f * longSide, speed * gap))
                links.emplace_back (d + speed * gap, (int) a, (int) b);
        }
    }

    std::sort (links.begin(), links.end());
    std::map<std::pair<int, int>, float> costOf;
    std::vector<std::pair<int, int>> chosen;

    for (auto [c, a, b] : links)
    {
        costOf[{ a, b }] = c;

        if (tracks[(size_t) a].next < 0 && tracks[(size_t) b].prev < 0)
        {
            tracks[(size_t) a].next = b, tracks[(size_t) b].prev = a;
            chosen.push_back ({ a, b });
        }
    }

    // Cheapest-first alone can hand the singer's lost face the partner's return when the partner was lost
    // earlier; trading the ends of two links whenever that lowers their total lets distance decide when
    // both come back. Links only trade with ones whose lost face went within `window` of theirs.
    std::sort (chosen.begin(), chosen.end(), [&] (auto& x, auto& y) { return tracks[(size_t) x.first].lastFrame < tracks[(size_t) y.first].lastFrame; });

    for (auto better = true; better;)
    {
        better = false;

        for (size_t i = 0; i < chosen.size(); ++i)
            for (size_t j = i + 1; j < chosen.size() && tracks[(size_t) chosen[j].first].lastFrame - tracks[(size_t) chosen[i].first].lastFrame <= window; ++j)
            {
                auto [a, b] = chosen[i];
                auto [c, d] = chosen[j];
                auto ad = costOf.find ({ a, d }), cb = costOf.find ({ c, b });

                if (ad != costOf.end() && cb != costOf.end() && ad->second + cb->second < costOf[{ a, b }] + costOf[{ c, d }] - 0.01f)
                {
                    chosen[i].second = d, chosen[j].second = b;
                    tracks[(size_t) a].next = d, tracks[(size_t) d].prev = a;
                    tracks[(size_t) c].next = b, tracks[(size_t) b].prev = c;
                    better = true;
                }
            }
    }

    std::vector<int> identity (tracks.size());

    for (size_t t = 0; t < tracks.size(); ++t)   // a chain's first tracklet comes first, so its id is set
        identity[t] = tracks[t].prev < 0 ? (int) t : identity[(size_t) tracks[t].prev];

    auto idOf = [&] (int f, size_t i) { return identity[(size_t) trackOf[(size_t) f][i]]; };
    auto followed = idOf (start, (size_t) (first - faces[(size_t) start].data()));

    // 3. The followed person's faces; anyone ever in a frame with them is someone else, for good.
    std::vector<const Face*> kept ((size_t) n, nullptr);
    std::vector<char> beside (tracks.size(), 0);
    std::vector<float> sizes;

    for (int f = 0; f < n; ++f)
        for (size_t i = 0; i < faces[(size_t) f].size(); ++i)
            if (idOf (f, i) == followed)
            {
                kept[(size_t) f] = &faces[(size_t) f][i];
                sizes.push_back (kept[(size_t) f]->size);

                for (size_t j = 0; j < faces[(size_t) f].size(); ++j)
                    beside[(size_t) idOf (f, j)] = 1;
            }

    // 4. While they are gone, the path holds, except for a person never seen beside them who is the only
    // face in the picture for half a second: they can't be told from the singer coming back.
    auto typical = median (sizes);
    auto standIn = [&] (int f)
    {
        auto& here = faces[(size_t) f];
        return kept[(size_t) f] == nullptr && here.size() == 1 && ! beside[(size_t) idOf (f, 0)]
                    && here[0].size >= 0.6f * typical && here[0].size <= 1.6f * typical ? idOf (f, 0) : -1;
    };

    for (int f = 0; f < n;)
    {
        auto who = standIn (f);
        auto end = f + 1;

        while (who >= 0 && end < n && standIn (end) == who)
            ++end;

        if (who >= 0 && end - f >= settle)
            for (int g = f; g < end; ++g)
                kept[(size_t) g] = &faces[(size_t) g][0];

        f = end;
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

    auto h = fullH / (1.0f + juce::jlimit (0.0f, 1.0f, framing));   // zoom 1.0x .. 2.0x, linear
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
    auto f = p.outputFormat();
    return { f.width, f.height };
}

bool cropsFrame (const VideoProject& p)
{
    auto out = outputSize (p);
    return p.framing > 0 || std::abs ((float) out.x / (float) out.y - (float) p.info.width / (float) juce::jmax (1, p.info.height)) >= 0.01f;
}

CropRect projectCrop (const VideoProject& p, const FacePath& path, int frame)
{
    if (! cropsFrame (p))
        return { 0, 0, (float) p.info.width, (float) p.info.height };

    auto out = outputSize (p);
    return cropAt (path, frame, p.info.width, p.info.height, out.x, out.y, p.framing);
}

float zoomOf (const VideoProject& p, const FacePath&)
{
    return 1.0f + juce::jlimit (0.0f, 1.0f, p.framing);
}
}
