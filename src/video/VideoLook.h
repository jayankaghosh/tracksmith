#pragma once

#include "FaceTrack.h"

namespace ts
{
/** The look's maths values (the reference script's constants plus warmth). */
struct LookParams
{
    float exposure = 1, midtones = 1, highlights = 0, shadows = 0, contrast = 1, saturation = 1,
          splitTone = 0, warmth = 0, tint = 0, vignette = 0, vignetteSize = 0.55f;
};

/** The preset's values moved by the sliders. An unknown preset name counts as Studio. */
LookParams paramsFor (const LookSettings&);

/** "Natural", "Studio", "Moody" or "Warm" with every slider at 0. */
LookSettings presetSettings (const juce::String& name);
juce::StringArray presetNames();

/** The colour look on RGB 0..1: the script's grade(), then warmth and tint. */
void gradePixel (const LookParams&, const float rgbIn[3], float rgbOut[3]);

/** The grade (no vignette) as a .cube file (false when it couldn't be written whole) for ffmpeg's lut3d: LUT_3D_SIZE `size`, red changing fastest. */
bool writeCube (const LookParams&, const juce::File&, int size = 33);

/** HLG (bt2020 RGB code values, as ffmpeg gives after a 16-bit conversion) to SDR Rec.709, the
    script's hlg_to_sdr: inverse OETF, OOTF 1.2, 203-nit white, BT.2020 to 709, soft knee at 0.8. */
bool writeHlgCube (const juce::File&, int size = 65);

/** The vignette at twice the output size (grey RGB, 255 = untouched), lit area at its centre.
    Each frame uses the outW x outH slice at vignetteCut. */
juce::Image vignetteMask (int outW, int outH, const LookParams&);

/** Top-left of the frame's slice of vignetteMask: the lit centre sits at the face, 0.05 * outH lower. */
juce::Point<int> vignetteCut (const CropRect&, const FacePath&, int frame, int outW, int outH);

/** What export does to a cropped, scaled frame: vignette multiply, then the 33^3 look cube (trilinear). */
class LookPreview
{
public:
    void set (const LookParams&);
    void apply (juce::Image&, juce::Point<int> cut) const;

private:
    LookParams params;
    std::vector<float> lut;
    mutable juce::Image mask;   // rebuilt when the frame size or vignette changes
    mutable LookParams maskParams;
};
}
