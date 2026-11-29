#include "WhisperModel.h"
#include "karaoke/Transcriber.h"

namespace ts::ios::WhisperModel
{
namespace
{
    // huggingface.co/ggerganov/whisper.cpp (MIT), pinned by its SHA-256.
    const char* const url = "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-large-v3-turbo-q5_0.bin";
    const char* const sha256 = "394221709cd5ad1f40c46e6031ca61bce88931e6e088c188294c6d5a55ffa7e2";
    constexpr juce::int64 bytes = 574041195;
}

juce::String sizeText()
{
    return juce::String (juce::roundToInt ((double) bytes / 1.0e6)) + " MB";
}

juce::String download (Job& job)
{
    auto target = Transcriber::installedModel();

    if (target.existsAsFile())
        return {};

    target.getParentDirectory().createDirectory();

    if (target.getParentDirectory().getBytesFreeOnVolume() < bytes + 200 * 1024 * 1024)
        return "Not enough free space on this phone for the listening model (" + sizeText() + ").";

    auto partial = target.getSiblingFile (target.getFileName() + ".part");
    partial.deleteFile();

    int status = 0;
    auto stream = juce::URL (url).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                         .withConnectionTimeoutMs (20000).withStatusCode (&status).withNumRedirectsToFollow (5));

    if (stream == nullptr || status >= 400)
        return "Couldn't download the listening model. Check the connection and try again.";

    {
        juce::FileOutputStream out (partial);

        if (! out.openedOk())
            return "Couldn't save the listening model.";

        juce::HeapBlock<char> buffer (1 << 16);
        juce::int64 got = 0;

        while (! stream->isExhausted())
        {
            if (job.cancelled)
            {
                out.flush();
                partial.deleteFile();
                return {};
            }

            auto n = stream->read (buffer, 1 << 16);

            if (n <= 0)
                break;

            out.write (buffer, (size_t) n);
            got += n;
            job.progress = (float) ((double) got / (double) bytes);
        }

        out.flush();
    }

    if (juce::SHA256 (partial).toHexString() != sha256)
    {
        partial.deleteFile();
        return "The listening model didn't download completely. Try again.";
    }

    partial.moveFileTo (target);
    return {};
}
}
