#pragma once

#include "MobileContext.h"

namespace ts::ios
{
/** Whisper's listening model for the phone (large-v3-turbo, 5-bit: multilingual, Bengali and Hindi included),
    downloaded once when lyrics by listening is first used, and checked against its published checksum. */
namespace WhisperModel
{
    juce::String sizeText();

    /** Blocks (run it in a Job): progress goes to job.progress, job.cancelled stops it.
        Returns an error for the user, or nothing when the model is in place. */
    juce::String download (Job&);
}
}
