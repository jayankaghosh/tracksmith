#include "VideoLook.h"
#include <cmath>

namespace ts
{
namespace
{
LookParams presetParams (const juce::String& name)
{
    LookParams p;   // Natural: no change

    if (name == "Natural")
        return p;

    // Studio: the approved option A
    p.highlights = 0.25f;
    p.shadows = 0.02f;
    p.contrast = 1.15f;
    p.saturation = 0.90f;
    p.splitTone = 1.0f;
    p.vignette = 0.30f;

    if (name == "Moody")
    {
        p.exposure = 0.88f;
        p.contrast = 1.30f;
        p.saturation = 0.80f;
        p.shadows = 0.04f;
        p.vignette = 0.45f;
    }
    else if (name == "Warm")
    {
        p.warmth = 0.5f;
        p.saturation = 1.0f;
    }

    return p;
}

/** The grade at every point of a size^3 grid, red fastest, rounded as the .cube file stores it. */
std::vector<float> lookTable (const LookParams& p, int size)
{
    std::vector<float> t ((size_t) (size * size * size * 3));
    auto* out = t.data();

    for (int b = 0; b < size; ++b)
        for (int g = 0; g < size; ++g)
            for (int r = 0; r < size; ++r, out += 3)
            {
                float in[3] { (float) r / (float) (size - 1), (float) g / (float) (size - 1), (float) b / (float) (size - 1) };
                gradePixel (p, in, out);

                for (int c = 0; c < 3; ++c)
                    out[c] = std::round (out[c] * 1e5f) / 1e5f;
            }

    return t;
}

bool writeTable (const std::vector<float>& t, int size, const juce::File& file)
{
    juce::MemoryOutputStream s;
    s << "LUT_3D_SIZE " << size << "\n";

    for (size_t i = 0; i < t.size(); i += 3)
        s << juce::String::formatted ("%.5f %.5f %.5f\n", t[i], t[i + 1], t[i + 2]);

    return file.replaceWithData (s.getData(), s.getDataSize()) && file.getSize() == (juce::int64) s.getDataSize();
}

template <typename Pixel>
void applyTo (juce::Image& image, const juce::Image& mask, juce::Point<int> cut, const std::vector<float>& lut)
{
    constexpr int n = 33;
    struct Axis { int i; float f; };
    std::array<Axis, 256> axis;   // where each 8-bit value falls on the grid

    for (int v = 0; v < 256; ++v)
    {
        auto pos = (float) v * (n - 1) / 255.0f;
        auto i = juce::jmin ((int) pos, n - 2);
        axis[(size_t) v] = { i, pos - (float) i };
    }

    juce::Image::BitmapData px (image, juce::Image::BitmapData::readWrite);
    std::optional<juce::Image::BitmapData> m;

    if (mask.isValid())
        m.emplace (mask, juce::Image::BitmapData::readOnly);

    for (int y = 0; y < px.height; ++y)
        for (int x = 0; x < px.width; ++x)
        {
            auto* p = (Pixel*) px.getPixelPointer (x, y);
            int rgb[3] { p->getRed(), p->getGreen(), p->getBlue() };

            if (m)
            {
                auto k = (float) ((juce::PixelRGB*) m->getPixelPointer (cut.x + x, cut.y + y))->getRed() / 255.0f;

                for (auto& c : rgb)
                    c = (int) std::lrint ((float) c * k);
            }

            auto [ri, rf] = axis[(size_t) rgb[0]];
            auto [gi, gf] = axis[(size_t) rgb[1]];
            auto [bi, bf] = axis[(size_t) rgb[2]];
            float out[3] {};

            for (int corner = 0; corner < 8; ++corner)
            {
                int dr = corner & 1, dg = (corner >> 1) & 1, db = corner >> 2;
                auto w = (dr ? rf : 1 - rf) * (dg ? gf : 1 - gf) * (db ? bf : 1 - bf);
                auto* v = lut.data() + 3 * ((ri + dr) + n * ((gi + dg) + n * (bi + db)));

                for (int c = 0; c < 3; ++c)
                    out[c] += w * v[c];
            }

            auto byte = [] (float v) { return (juce::uint8) juce::jlimit (0, 255, (int) std::lrint (v * 255.0f)); };
            p->setARGB (255, byte (out[0]), byte (out[1]), byte (out[2]));
        }
}
}

juce::StringArray presetNames() { return { "Natural", "Studio", "Moody", "Warm" }; }

LookSettings presetSettings (const juce::String& name)
{
    LookSettings s;
    s.preset = presetNames().contains (name) ? name : juce::String ("Studio");
    return s;
}

LookParams paramsFor (const LookSettings& s)
{
    auto p = presetParams (s.preset);
    p.exposure *= 1 + 0.35f * s.brightness;
    p.contrast += 0.35f * s.contrast;
    p.highlights += 0.25f * s.highlights;
    p.shadows += (s.shadows > 0 ? 0.06f : 0.04f) * s.shadows;   // below 0 lifts the blacks
    p.saturation *= 1 + 0.5f * s.saturation;
    p.warmth += s.warmth;
    p.tint = s.tint;
    p.vignette = s.vignette < 0 ? p.vignette * (1 + s.vignette) : p.vignette + (0.8f - p.vignette) * s.vignette;
    return p;
}

void gradePixel (const LookParams& p, const float rgbIn[3], float rgbOut[3])
{
    float x[3] { rgbIn[0] * p.exposure, rgbIn[1] * p.exposure, rgbIn[2] * p.exposure };
    auto lum = std::max (0.299f * x[0] + 0.587f * x[1] + 0.114f * x[2], 1e-6f);
    // Tone curve on brightness only, so colours keep their hue
    auto t = std::pow (lum, 1 / p.midtones);
    constexpr float knee = 0.30f;

    if (t > knee)
        t = knee + (t - knee) * (1 - p.highlights);

    t = juce::jlimit (0.0f, 1.0f, (t - p.shadows) / (1 - p.shadows));
    t = juce::jlimit (0.0f, 1.0f, 0.25f + (t - 0.25f) * p.contrast);

    constexpr float teal[3] { -0.02f, 0.004f, 0.03f }, warm[3] { 0.03f, 0.005f, -0.025f };
    auto dark = (1 - t) * (1 - t), bright = t * t;
    float balance[3] { (1 + 0.06f * p.warmth) * (1 + 0.03f * p.tint), 1 - 0.06f * p.tint, (1 - 0.06f * p.warmth) * (1 + 0.03f * p.tint) };

    for (int c = 0; c < 3; ++c)
    {
        auto v = t + (x[c] * (t / lum) - t) * p.saturation;
        v += p.splitTone * (dark * teal[c] + bright * warm[c]);
        rgbOut[c] = juce::jlimit (0.0f, 1.0f, v * balance[c]);
    }
}

bool writeCube (const LookParams& p, const juce::File& file, int size)
{
    return writeTable (lookTable (p, size), size, file);
}

bool writeHlgCube (const juce::File& file, int size)
{
    constexpr double a = 0.17883277, b = 0.28466892, c = 0.55991073;
    constexpr double toRec709[3][3] { { 1.6605, -0.5876, -0.0728 }, { -0.1246, 1.1329, -0.0083 }, { -0.0182, -0.1006, 1.1187 } };
    std::vector<float> t ((size_t) (size * size * size * 3));
    auto* out = t.data();

    for (int bi = 0; bi < size; ++bi)
        for (int gi = 0; gi < size; ++gi)
            for (int ri = 0; ri < size; ++ri, out += 3)
            {
                double lin[3];
                int idx[3] { ri, gi, bi };

                for (int k = 0; k < 3; ++k)
                {
                    auto e = (double) idx[k] / (size - 1);
                    lin[k] = e <= 0.5 ? e * e / 3 : (std::exp ((e - c) / a) + b) / 12;
                }

                auto y = 0.2627 * lin[0] + 0.6780 * lin[1] + 0.0593 * lin[2];
                auto gain = std::pow (std::max (y, 1e-6), 0.2) * 1000 / 203;   // OOTF 1.2; 203 nits = SDR white

                for (int k = 0; k < 3; ++k)
                {
                    auto v = std::max (0.0, gain * (toRec709[k][0] * lin[0] + toRec709[k][1] * lin[1] + toRec709[k][2] * lin[2]));

                    if (v >= 0.8)
                        v = 0.8 + 0.2 * (1 - std::exp (-(v - 0.8) / 0.2));

                    out[k] = (float) std::pow (v, 1 / 2.4);
                }
            }

    return writeTable (t, size, file);
}

juce::Image vignetteMask (int outW, int outH, const LookParams& p)
{
    juce::Image mask (juce::Image::RGB, 2 * outW, 2 * outH, false, juce::SoftwareImageType());
    juce::Image::BitmapData d (mask, juce::Image::BitmapData::writeOnly);
    auto r = (float) (p.vignetteSize * std::max ((double) outW, outH * 0.6));

    for (int y = 0; y < 2 * outH; ++y)
    {
        auto dy = (float) (y - outH) / (r * 1.4f);

        for (int x = 0; x < 2 * outW; ++x)
        {
            auto dx = (float) (x - outW) / r;
            auto v = 1 - p.vignette * (1 - std::exp (-(dx * dx + dy * dy) / 2));
            auto g = (juce::uint8) (v * 255);   // truncated, as the script's astype(uint8)
            ((juce::PixelRGB*) d.getPixelPointer (x, y))->setARGB (255, g, g, g);
        }
    }

    return mask;
}

juce::Point<int> vignetteCut (const CropRect& crop, const FacePath& path, int frame, int outW, int outH)
{
    double cx = crop.x + crop.w / 2, cy = crop.y + 0.3 * crop.h;   // no path: where the face would sit

    if (! path.cx.empty())
    {
        auto i = (size_t) juce::jlimit (0, (int) path.cx.size() - 1, frame);
        cx = path.cx[i];
        cy = path.cy[i];
    }

    auto s = (double) outH / crop.h;
    auto fx = (int) juce::jlimit (0.0, (double) outW, (cx - crop.x) * s);
    auto fy = (int) juce::jlimit (0.0, (double) outH, (cy - crop.y) * s + 0.05 * outH);
    return { outW - fx, outH - fy };
}

void LookPreview::set (const LookParams& p)
{
    params = p;
    lut = lookTable (p, 33);
}

void LookPreview::apply (juce::Image& image, juce::Point<int> cut) const
{
    if (lut.empty())
        return;

    auto w = image.getWidth(), h = image.getHeight();
    auto vignetted = params.vignette > 0;

    if (vignetted && (mask.getWidth() != 2 * w || mask.getHeight() != 2 * h
                      || ! juce::exactlyEqual (maskParams.vignette, params.vignette) || ! juce::exactlyEqual (maskParams.vignetteSize, params.vignetteSize)))
    {
        mask = vignetteMask (w, h, params);
        maskParams = params;
    }

    cut.x = juce::jlimit (0, w, cut.x);
    cut.y = juce::jlimit (0, h, cut.y);
    auto m = vignetted ? mask : juce::Image();

    if (image.getFormat() == juce::Image::RGB)
        applyTo<juce::PixelRGB> (image, m, cut, lut);
    else
    {
        image = image.convertedToFormat (juce::Image::ARGB);
        applyTo<juce::PixelARGB> (image, m, cut, lut);
    }
}
}
