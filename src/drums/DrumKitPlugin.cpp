#include "DrumKitPlugin.h"

namespace ts
{
const char* DrumKitPlugin::xmlTypeName = "tracksmith.drumkit";

namespace
{
    const juce::Identifier kitProperty ("kit");

    /** Notes from other drum maps that should still sound: pedal hat, second kick and snare, etc. */
    std::optional<DrumVoice> voiceForAnyNote (int note)
    {
        if (auto v = drumVoiceForNote (note))
            return v;

        switch (note)
        {
            case 35: return DrumVoice::kick;
            case 40: return DrumVoice::snare;
            case 44: return DrumVoice::closedHat;
            case 41: case 43: return DrumVoice::lowTom;
            case 48: return DrumVoice::highTom;
            case 57: return DrumVoice::crash;
            case 59: return DrumVoice::ride;
            default: return std::nullopt;
        }
    }
}

DrumKitPlugin::DrumKitPlugin (te::PluginCreationInfo info) : te::Plugin (info)
{
    kitId.referTo (state, kitProperty, getUndoManager(), "classic");
    rebuildKit();
}

DrumKitPlugin::~DrumKitPlugin()
{
    notifyListenersOfDeletion();
}

void DrumKitPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    if (std::abs (info.sampleRate - sampleRate) > 0.5 || currentKit() == nullptr)
    {
        sampleRate = info.sampleRate;
        rebuildKit();
    }
}

void DrumKitPlugin::reset()
{
    // Called on the message thread while the audio thread may still be playing: ask, don't touch.
    clearVoices = true;
}

void DrumKitPlugin::setKit (const juce::String& id)
{
    kitId = id;   // rebuilds through valueTreePropertyChanged
}

void DrumKitPlugin::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id)
{
    if (v == state && id == kitProperty)
    {
        kitId.forceUpdateOfCachedValue();
        rebuildKit();
    }

    te::Plugin::valueTreePropertyChanged (v, id);
}

void DrumKitPlugin::rebuildKit()
{
    auto kit = buildKit (kitId.get(), sampleRate);
    std::shared_ptr<const KitSamples> toFree;

    {
        const juce::SpinLock::ScopedLockType sl (handoverLock);
        toFree = std::move (retired);
        retired = nullptr;
        pending = kit;
        latest = kit;
    }
}   // the old kit is freed here, on the message thread

std::shared_ptr<const KitSamples> DrumKitPlugin::currentKit() const
{
    const juce::SpinLock::ScopedLockType sl (handoverLock);
    return latest;
}

void DrumKitPlugin::audition (DrumVoice v, int velocity)
{
    auto scope = auditionFifo.write (1);

    if (scope.blockSize1 > 0)
        auditions[(size_t) scope.startIndex1] = { (int) v, velocity };
}

void DrumKitPlugin::startVoice (int voice, float gain, int offset)
{
    if (active == nullptr || ! juce::isPositiveAndBelow (voice, numDrumVoices))
        return;

    // The closed hat cuts the open hat short.
    if (voice == (int) DrumVoice::closedHat)
        for (auto& p : playing)
            if (p.voice == (int) DrumVoice::openHat && p.fadeLeft < 0)
                p.fadeLeft = fadeSamples;

    // A free slot, or else the one that has played longest.
    Playing* slot = nullptr;
    for (auto& p : playing)
        if (p.voice < 0) { slot = &p; break; }

    if (slot == nullptr)
    {
        slot = &playing[0];
        for (auto& p : playing)
            if (p.position > slot->position) slot = &p;
    }

    auto pan = active->pan[(size_t) voice];
    auto angle = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
    *slot = { voice, 0, offset, -1, gain * std::cos (angle) * juce::MathConstants<float>::sqrt2,
              gain * std::sin (angle) * juce::MathConstants<float>::sqrt2 };
}

void DrumKitPlugin::renderVoices (float* left, float* right, int start, int num)
{
    for (auto& p : playing)
    {
        if (p.voice < 0)
            continue;

        auto& sound = active->sounds[(size_t) p.voice];
        auto* src = sound.getReadPointer (0);
        auto length = sound.getNumSamples();

        for (int i = start + juce::jmin (p.delay, num); i < start + num; ++i)
        {
            if (p.position >= length || p.fadeLeft == 0)
            {
                p.voice = -1;
                break;
            }

            auto x = src[p.position++];

            if (p.fadeLeft > 0)
                x *= (float) p.fadeLeft-- / (float) fadeSamples;

            left[i] += x * p.gainL;
            right[i] += x * p.gainR;
        }

        p.delay = juce::jmax (0, p.delay - num);
    }
}

void DrumKitPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0)
        return;

    if (clearVoices.exchange (false))
        for (auto& p : playing)
            p.voice = -1;

    {
        const juce::SpinLock::ScopedTryLockType tl (handoverLock);

        if (tl.isLocked() && pending != nullptr && retired == nullptr)
        {
            retired = std::move (active);
            active = std::move (pending);
            pending = nullptr;

            for (auto& p : playing)   // sounds from the old kit fade out quickly instead of clicking
                if (p.voice >= 0 && p.fadeLeft < 0)
                    p.fadeLeft = fadeSamples;
        }
    }

    if (active == nullptr)
        return;

    auto& buffer = *fc.destBuffer;
    auto stereo = buffer.getNumChannels() > 1;
    auto* left = buffer.getWritePointer (0, fc.bufferStartSample);
    auto* right = stereo ? buffer.getWritePointer (1, fc.bufferStartSample) : left;
    auto n = fc.bufferNumSamples;

    // Hits from the editor's audition, at the start of the block.
    {
        auto scope = auditionFifo.read (auditionFifo.getNumReady());
        auto take = [this] (int startIndex, int count)
        {
            for (int i = 0; i < count; ++i)
            {
                auto [voice, vel] = auditions[(size_t) (startIndex + i)];
                startVoice (voice, std::pow (vel / 127.0f, 1.6f), 0);
            }
        };
        take (scope.startIndex1, scope.blockSize1);
        take (scope.startIndex2, scope.blockSize2);
    }

    int cursor = 0;

    if (fc.bufferForMidiMessages != nullptr)
    {
        if (fc.bufferForMidiMessages->isAllNotesOff)
            for (auto& p : playing)
                if (p.voice >= 0 && p.fadeLeft < 0) p.fadeLeft = fadeSamples;

        for (auto& m : *fc.bufferForMidiMessages)
        {
            if (! m.isNoteOn())
                continue;

            auto voice = voiceForAnyNote (m.getNoteNumber());

            if (! voice.has_value())
                continue;

            auto at = juce::jlimit (0, n - 1, juce::roundToInt (m.getTimeStamp() * sampleRate));

            if (at > cursor)
            {
                renderVoices (left, right, cursor, at - cursor);
                cursor = at;
            }

            startVoice ((int) *voice, std::pow (m.getVelocity() / 127.0f, 1.6f), 0);
        }
    }

    renderVoices (left, right, cursor, n - cursor);
}
}
