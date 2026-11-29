#pragma once

namespace ts
{
/** Puts the calling thread below the audio engine (long background jobs: vocal removal, lyrics). */
void runBelowAudio();
}
