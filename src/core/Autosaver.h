#pragma once

#include "Session.h"

namespace ts
{
/** Saves the song every interval if it changed. Call saveNow() after every take. */
class Autosaver : private juce::Timer
{
public:
    Autosaver (Session&, int intervalMs = 60000);
    ~Autosaver() override;

    /** Saves straight away if there are changes. Returns false only if a save failed. */
    bool saveNow();

private:
    void timerCallback() override;

    Session& session;
};
}
