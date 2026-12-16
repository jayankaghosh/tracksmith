#import <Vision/Vision.h>
#import <CoreVideo/CoreVideo.h>
#include "FaceFinder.h"

namespace ts
{
namespace
{
/** Vision's face boxes are smaller than YuNet's and sit lower (chin up to the brow, where YuNet takes in
    the forehead): these turn a Vision box into the YuNet one, so the same Framing frames a face the same
    on every computer. Medians over the 5105 frames of a 4K singing video where both found the face. */
constexpr float visionSizeToYunet = 1.219f;
constexpr float visionCentreToYunet = -0.101f;   // centre shift, in Vision box heights (up)
}

struct FaceFinder::Impl
{
    int width, height;
    CVPixelBufferRef pixels = nullptr;
    VNDetectFaceRectanglesRequest* request = nil;
};

bool FaceFinder::available() { return true; }

FaceFinder::FaceFinder (int width, int height) : impl (std::make_unique<Impl>())
{
    impl->width = width;
    impl->height = height;
    CVPixelBufferCreate (kCFAllocatorDefault, (size_t) width, (size_t) height, kCVPixelFormatType_32BGRA, nullptr, &impl->pixels);
    impl->request = [[VNDetectFaceRectanglesRequest alloc] init];
    impl->request.revision = VNDetectFaceRectanglesRequestRevision3;   // the one the constants above were measured with
}

FaceFinder::~FaceFinder()
{
    [impl->request release];

    if (impl->pixels != nullptr)
        CVPixelBufferRelease (impl->pixels);
}

std::vector<Face> FaceFinder::find (const uint8_t* bgr, int stride)
{
    std::vector<Face> faces;

    if (impl->pixels == nullptr)
        return faces;

    // Vision doesn't take 24-bit pictures: copy into the 32-bit buffer.
    CVPixelBufferLockBaseAddress (impl->pixels, 0);
    auto* base = static_cast<uint8_t*> (CVPixelBufferGetBaseAddress (impl->pixels));
    auto rowBytes = CVPixelBufferGetBytesPerRow (impl->pixels);

    for (int y = 0; y < impl->height; ++y)
    {
        auto* src = bgr + (size_t) y * (size_t) stride;
        auto* dst = base + (size_t) y * rowBytes;

        for (int x = 0; x < impl->width; ++x, src += 3, dst += 4)
        {
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
            dst[3] = 255;
        }
    }

    CVPixelBufferUnlockBaseAddress (impl->pixels, 0);

    @autoreleasepool
    {
        auto* handler = [[[VNImageRequestHandler alloc] initWithCVPixelBuffer: impl->pixels options: @{}] autorelease];

        if (! [handler performRequests: @[ impl->request ] error: nil])
            return faces;

        auto w = (float) impl->width, h = (float) impl->height;

        // Boxes come as fractions of the picture, measured from the bottom left.
        for (VNFaceObservation* face in impl->request.results)
        {
            auto box = face.boundingBox;

            if (face.confidence < 0.6f)
                continue;

            faces.push_back ({ (float) (box.origin.x + box.size.width / 2) * w,
                               (float) (1.0 - (box.origin.y + box.size.height / 2) + visionCentreToYunet * box.size.height) * h,
                               (float) box.size.height * h * visionSizeToYunet,
                               face.confidence });
        }
    }

    std::sort (faces.begin(), faces.end(), [] (auto& a, auto& b) { return a.score > b.score; });
    return faces;
}
}
