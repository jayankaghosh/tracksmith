#include "Session.h"
#include "InputLevel.h"
#include "karaoke/VocalMatch.h"
#include "EngineSetup.h"
#include "drums/DrumKitPlugin.h"
#include "drums/DrumStyles.h"
#include "WavRepair.h"
#include "effects/Effect.h"

namespace ts
{
namespace
{
    /** Marks a plugin switched off for a take; never meant to stay in a saved song. */
    const juce::Identifier pausedForTakeId ("tracksmithPausedForTake");
    /** Builds an Edit tied to its file. Tracktion writes clip paths with
        File::getRelativePathFrom (editFile), i.e. relative to the edit file as if it were a
        folder ("../Audio/take.wav"), so they are resolved the same way here. Its default
        resolver resolves them beside the file instead, which points outside the song folder. */
    std::unique_ptr<te::Edit> makeEdit (te::Engine& engine, const juce::ValueTree& state, const juce::File& editFile)
    {
        if (! state.isValid())
            return {};

        auto id = te::ProjectItemID::fromProperty (state, te::IDs::projectID);

        if (! id.isValid())
            id = te::ProjectItemID::createNewID (te::ProjectID{});

        te::Edit::Options options { engine, state, id };
        options.editFileRetriever = [editFile] { return editFile; };
        options.filePathResolver = [editFile] (const juce::String& path) -> juce::File
        {
            if (juce::File::isAbsolutePath (path))
                return path;

            auto relativeToEdit = editFile.getChildFile (path);

            if (relativeToEdit.exists())
                return relativeToEdit;

            return editFile.getSiblingFile (path);
        };
        options.numAudioTracks = 0; // a new song starts empty; the user adds what they need

        return te::Edit::createEdit (std::move (options));
    }
}

std::unique_ptr<Session> Session::open (te::Engine& engine, const ProjectFolder& folder)
{
    auto file = folder.editFile();
    auto state = file.existsAsFile() ? te::loadEditFromFile (engine, file, te::ProjectItemID{})
                                     : te::createEmptyEdit (engine);

    auto isNew = ! file.existsAsFile();
    auto edit = makeEdit (engine, state, file);

    if (edit == nullptr)
        return {};

    // Plugins paused for a take that was saved mid-way (and then the app stopped) come back on.
    for (auto* p : te::getAllPlugins (*edit, false))
        if (p->state.hasProperty (pausedForTakeId))
        {
            p->state.setProperty (te::IDs::enabled, true, nullptr);
            p->state.removeProperty (pausedForTakeId, nullptr);
        }

    if (isNew)
    {
        if (auto lim = edit->getPluginCache().createNewPlugin (effects::pluginTypeFor ("limiter"), {}))
            edit->getMasterPluginList().insertPlugin (lim, 0, nullptr);

        // The limiter already keeps peaks under -1 dB; Tracktion's -3 dB master default would only waste headroom.
        if (auto vol = edit->getMasterVolumePlugin())
            vol->setVolumeDb (0.0f);
    }

    edit->resetChangedStatus();

    return std::unique_ptr<Session> (new Session (folder, std::move (edit)));
}

Session::Session (const ProjectFolder& f, std::unique_ptr<te::Edit> e)
    : projectFolder (f), editPtr (std::move (e)), watchedState (editPtr->state)
{
    // Every song has its Reverb and Delay buses; adding them while loading isn't a user change.
    ensureSendBuses();
    ensureLoudnessMeter();
    masterMeter();   // made on first use otherwise, which would count as a change to an untouched song
    removeStackedDuplicates (false);   // songs recorded with a take stacked on itself play it once again
    editPtr->getUndoManager().clearUndoHistory();

    // Tracktion tidies the state up while loading; only changes after that count.
    editPtr->dispatchPendingUpdatesSynchronously();
    editContentOrder = contentOrder (editPtr->state);
    watchedState.addListener (this);
    // Off until the app turns it on. Only the flag: the inputs are shared by every open song, and
    // this one only applies its setting once it's the song in front (setLive).
    liveMonitoringOn = false;
    setRecordingOffsetMs (recordingOffsetMs());  // inputs may be new since it was set
    updateEffectTempo();
    editPtr->engine.getDeviceManager().addChangeListener (this);
    editPtr->getTransport().addListener (this);
    editPtr->engine.getDeviceManager().deviceManager.addAudioCallback (&deviceStopGuard);

    if (auto* device = editPtr->engine.getDeviceManager().deviceManager.getCurrentAudioDevice())
        directMonitor.audioDeviceAboutToStart (device);

    editPtr->engine.getDeviceManager().deviceManager.addAudioCallback (&directMonitor);
}

juce::String Session::contentOrder (const juce::ValueTree& v)
{
    juce::String order;

    for (auto c : v)
        if (te::TrackList::isTrack (c))
            order << c[te::IDs::id].toString() << ";";

    return order;
}

void Session::valueTreeChildOrderChanged (juce::ValueTree& p, int, int)
{
    // The engine moves its own bookkeeping around inside the song; only moving tracks is a change.
    if (p == editPtr->state)
    {
        auto now = contentOrder (p);
        dirty = dirty || now != editContentOrder;
        editContentOrder = now;
        return;
    }

    dirty = dirty || isSongContent (p);
}

bool Session::isSongContent (const juce::ValueTree& v)
{
    for (auto t = v; t.isValid(); t = t.getParent())
        if (t.hasType (te::IDs::TRANSPORT) || t.hasType (te::IDs::INPUTDEVICES))
            return false;

    return true;
}

Session::~Session()
{
    restorePausedEffects();
    editPtr->engine.getDeviceManager().removeChangeListener (this);
    editPtr->engine.getDeviceManager().deviceManager.removeAudioCallback (&deviceStopGuard);
    editPtr->engine.getDeviceManager().deviceManager.removeAudioCallback (&directMonitor);
    editPtr->getTransport().removeListener (this);
    cancelPendingUpdate();
    watchedState.removeListener (this);
}

//==============================================================================
const juce::Identifier Session::returnBusId ("tracksmithReturnBus");

juce::Array<te::AudioTrack*> Session::userTracks() const
{
    juce::Array<te::AudioTrack*> out;

    for (auto* t : te::getAudioTracks (*editPtr))
        if (! t->state.hasProperty (returnBusId))
            out.add (t);

    return out;
}

int Session::numTracks() const
{
    return userTracks().size();
}

te::AudioTrack* Session::track (int index) const
{
    return userTracks()[index];
}

juce::String Session::cleanTrackName (const juce::String& name)
{
    auto cleaned = name.replaceCharacters ("/\\:", "---").removeCharacters ("\r\n\t").trim();
    return cleaned.isEmpty() ? juce::String ("Track") : cleaned;
}

//==============================================================================
namespace
{
    const juce::Identifier drumPatternId ("tracksmithDrumPattern");
    const juce::Identifier drumSeedId ("tracksmithDrumSeed");
}

te::AudioTrack* Session::addDrumTrack (const juce::String& name)
{
    if (! beginEdit ("Add drum track"))
        return nullptr;

    auto* t = addTrack (name, false);

    if (t == nullptr)
        return nullptr;

    if (auto kit = editPtr->getPluginCache().createNewPlugin (DrumKitPlugin::xmlTypeName, {}))
        t->pluginList.insertPlugin (kit, 0, nullptr);

    return t;
}

bool Session::isDrumTrack (const te::AudioTrack* t)
{
    if (t != nullptr)
        for (auto* p : t->pluginList)
            if (dynamic_cast<DrumKitPlugin*> (p) != nullptr)
                return true;

    return false;
}

bool Session::isDrumTrack (int trackIndex) const    { return isDrumTrack (track (trackIndex)); }

int Session::trackIndexOf (const te::Clip& c) const
{
    return indexOf (c.getTrack());
}

DrumKitPlugin* Session::drumKit (int trackIndex) const
{
    if (auto* t = track (trackIndex))
        for (auto* p : t->pluginList)
            if (auto* kit = dynamic_cast<DrumKitPlugin*> (p))
                return kit;

    return nullptr;
}

bool Session::setDrumKit (int trackIndex, const juce::String& kitId)
{
    auto* kit = drumKit (trackIndex);

    if (kit == nullptr || ! beginEdit ("Change drum kit"))
        return false;

    kit->setKit (kitId);
    return true;
}

te::Clip* Session::addDrumClip (int trackIndex, const DrumPattern& pattern, te::TimePosition start, const juce::String& name)
{
    auto* t = track (trackIndex);

    if (! isDrumTrack (t) || ! beginEdit ("Add drum pattern"))
        return nullptr;

    auto& tempo = editPtr->tempoSequence;
    auto end = tempo.toTime (tempo.toBeats (start) + te::BeatDuration::fromBeats (pattern.lengthBeats()));
    auto clip = t->insertMIDIClip (name, { start, end }, nullptr);

    if (clip == nullptr)
        return nullptr;

    clip->state.setProperty (drumPatternId, pattern.toString(), &editPtr->getUndoManager());
    // The humanize seed lives on the clip, so copies and split halves keep the same feel.
    clip->state.setProperty (drumSeedId, juce::Random::getSystemRandom().nextInt (0x7fffffff), &editPtr->getUndoManager());
    writeDrumNotes (*clip);
    return clip.get();
}

te::Clip* Session::addDrumStyle (int trackIndex, const juce::String& styleId, te::TimePosition start, int bars)
{
    auto* style = findDrumStyle (styleId);

    if (style == nullptr)
        return nullptr;

    auto& sig = editPtr->tempoSequence.getTimeSigAt (start);
    return addDrumClip (trackIndex, drumPhrase (*style, bars, sig.numerator.get(), sig.denominator.get()), start, style->name);
}

te::Clip* Session::addDrumStyleOnNewTrack (const juce::String& styleId, te::TimePosition start, int bars)
{
    if (findDrumStyle (styleId) == nullptr || isRecording())
        return nullptr;

    beginGesture ("Add drums");
    te::Clip* clip = nullptr;

    if (addDrumTrack() != nullptr)
        clip = addDrumStyle (numTracks() - 1, styleId, start, bars);

    endGesture();
    return clip;
}

te::TimePosition Session::nextFreeBar (int trackIndex, te::TimePosition near) const
{
    auto& tempo = editPtr->tempoSequence;
    auto bar = [&] (te::TimePosition t, bool up)
    {
        auto beats = tempo.toBeats (t).inBeats();
        auto bpb = (double) tempo.getTimeSigAt (t).numerator.get();
        auto bars = beats / bpb;
        return tempo.toTime (te::BeatPosition::fromBeats ((up ? std::ceil (bars - 1.0e-6) : std::floor (bars + 1.0e-6)) * bpb));
    };

    auto start = bar (near, false);
    auto* t = track (trackIndex);

    // Past any pattern covering this point. Each step moves strictly forward, so this ends.
    for (int guard = 0; t != nullptr && guard < 100000; ++guard)
    {
        te::Clip* covering = nullptr;

        for (auto* c : t->getClips())
            if (c->getPosition().time.contains (start))
                covering = c;

        if (covering == nullptr)
            break;

        auto end = covering->getPosition().getEnd();
        auto next = juce::jmax (bar (end, true), end);   // a hair past a bar line still counts as that bar
        start = next > start ? next : end;
    }

    return start;
}

bool Session::isDrumClip (const te::Clip& c)
{
    return c.state.hasProperty (drumPatternId);
}

std::optional<DrumPattern> Session::drumPattern (const te::Clip& c) const
{
    if (dynamic_cast<const te::MidiClip*> (&c) == nullptr || ! c.state.hasProperty (drumPatternId))
        return std::nullopt;

    return DrumPattern::fromString (c.state[drumPatternId].toString());
}

bool Session::setDrumPattern (te::Clip& c, const DrumPattern& pattern)
{
    if (! drumPattern (c).has_value() || ! beginEdit ("Edit drum pattern"))
        return false;

    c.state.setProperty (drumPatternId, pattern.toString(), &editPtr->getUndoManager());
    writeDrumNotes (c);
    return true;
}

void Session::writeDrumNotes (te::Clip& c)
{
    auto* mc = dynamic_cast<te::MidiClip*> (&c);
    auto pattern = drumPattern (c);

    if (mc == nullptr || ! pattern.has_value())
        return;

    // Notes are in beats from the clip's content start; cover everything up to the clip's end.
    auto* um = &editPtr->getUndoManager();
    auto& seq = mc->getSequence();
    seq.clear (um);
    auto totalBeats = mc->getContentBeatAtTime (mc->getPosition().getEnd()).inBeats();
    auto seed = mc->state.hasProperty (drumSeedId) ? (int) mc->state[drumSeedId] : (int) (mc->itemID.getRawID() & 0x7fffffff);

    for (auto& n : pattern->notes (totalBeats, seed))
        seq.addNote (drumNoteFor (n.voice), te::BeatPosition::fromBeats (n.beat), te::BeatDuration::fromBeats (n.lengthBeats),
                     n.velocity, 0, um);
}

int Session::setUpKaraoke (const juce::File& backing, const juce::File& vocals, const juce::String& songName)
{
    if (isRecording() || ! backing.existsAsFile() || ! vocals.existsAsFile())
        return -1;

    auto name = cleanTrackName (songName).substring (0, 80);

    // Files the separation already wrote into this song are used where they are.
    juce::Array<juce::File> copied;
    auto bringIn = [&] (const juce::File& source, const juce::String& suffix)
    {
        if (source.isAChildOf (projectFolder.audioDir()))
            return source;

        auto dest = projectFolder.audioDir().getNonexistentChildFile (ProjectFolder::sanitiseName (name) + " (" + suffix + ")",
                                                                      source.getFileExtension(), false);
        if (! source.copyFileTo (dest))
            return juce::File();

        copied.add (dest);
        return dest;
    };

    auto giveUp = [&]
    {
        for (auto& f : copied)
            f.deleteFile();
        return -1;
    };

    auto backingFile = bringIn (backing, "backing"), vocalsFile = bringIn (vocals, "vocals");

    if (backingFile == juce::File() || vocalsFile == juce::File())
        return giveUp();

    beginGesture ("Karaoke");
    auto firstNew = numTracks();

    auto* backingTrack = addTrack ("Backing - " + name);
    auto* backingClip = backingTrack != nullptr ? importAudio (numTracks() - 1, backingFile, {}) : nullptr;
    auto* guideTrack = addTrack ("Original vocal - " + name);
    auto* guideClip = guideTrack != nullptr ? importAudio (numTracks() - 1, vocalsFile, {}) : nullptr;

    // Your vocal listens to an input no armed track is using; if they are all taken, it waits for you to pick one.
    juce::StringArray taken;
    for (int i = 0; i < firstNew; ++i)
        if (isArmed (i))
            taken.add (trackInput (i));

    juce::String freeInput;
    for (auto& in : availableInputs())
        if (! taken.contains (in))
        {
            freeInput = in;
            break;
        }

    auto* yours = addTrack ("Your vocal");
    auto index = numTracks() - 1;

    if (yours != nullptr)
        applyChain (index, "Vocal");   // Studio's vocal chain, exactly as on a Studio track

    if (backingClip == nullptr || guideClip == nullptr || yours == nullptr)
    {
        cancelGesture();   // nothing half-made stays behind
        return giveUp();
    }

    if (guideTrack != nullptr)
        guideTrack->setMute (true);   // there to sing along with if you want it: unmute and turn it down

    endGesture();

    if (freeInput.isNotEmpty())
    {
        setTrackInput (index, freeInput);
        setArmed (index, true);
    }

    setMetronome (false);

    // Hearing yourself needs headphones: through a computer's own speakers the mic would howl.
    if (! outputIsBuiltInSpeaker())
        setLiveMonitoring (true);

    return index;
}

bool Session::outputIsBuiltInSpeaker() const
{
    auto& audio = editPtr->engine.getDeviceManager().deviceManager;
    return audio.getCurrentAudioDevice() != nullptr && DirectMonitor::isBuiltInSpeaker (audio.getAudioDeviceSetup().outputDeviceName);
}

te::AudioTrack* Session::addTrack (const juce::String& name, bool connectInput)
{
    // User tracks go after the last user track, before the hidden return tracks.
    auto users = userTracks();
    auto insertPoint = users.isEmpty() ? (returnTrack (0) != nullptr || returnTrack (1) != nullptr
                                              ? te::TrackInsertPoint (nullptr, nullptr)
                                              : te::TrackInsertPoint::getEndOfTracks (*editPtr))
                                       : te::TrackInsertPoint (nullptr, users.getLast());
    auto t = editPtr->insertNewAudioTrack (insertPoint, nullptr, true);

    if (t == nullptr)
        return nullptr;

    t->setName (cleanTrackName (name));

    if (connectInput)
    {
        auto inputs = availableInputs();
        juce::StringArray used;

        for (int i = 0; i < numTracks() - 1; ++i)
            used.add (trackInput (i));

        for (auto& in : inputs)
        {
            if (! used.contains (in))
            {
                setTrackInput (numTracks() - 1, in);
                return t.get();
            }
        }

        if (! inputs.isEmpty())
            setTrackInput (numTracks() - 1, inputs[0]);
    }

    return t.get();
}

//==============================================================================
static constexpr double minClipSeconds = 0.01;

bool Session::beginEdit (const juce::String& name)
{
    if (isRecording())
        return false;

    if (! gestureOpen)
        editPtr->getUndoManager().beginNewTransaction (name);

    return true;
}

void Session::beginGesture (const juce::String& name)
{
    // Always a fresh undo step: a gesture whose end never came (its component went away) can't
    // swallow the ones after it.
    editPtr->getUndoManager().beginNewTransaction (name);
    gestureOpen = true;
}

void Session::endGesture()
{

    // Still inside the gesture's undo step.
    for (auto id : drumsToRewrite)
        for (auto* t : userTracks())
            for (auto* c : t->getClips())
                if (c->itemID == id)
                    writeDrumNotes (*c);

    drumsToRewrite.clear();
    gestureOpen = false;
}

void Session::cancelGesture()
{
    if (gestureOpen)
        editPtr->getUndoManager().undoCurrentTransactionOnly();

    drumsToRewrite.clear();
    gestureOpen = false;
}

int Session::indexOf (const te::Track* t) const
{
    return userTracks().indexOf (dynamic_cast<te::AudioTrack*> (const_cast<te::Track*> (t)));
}

bool Session::moveClip (te::Clip& clip, te::TimePosition newStart, int toTrackIndex)
{
    auto* target = track (toTrackIndex);

    // Patterns only play on drum tracks, and recordings don't belong on them.
    if (target == nullptr || drumPattern (clip).has_value() != isDrumTrack (target) || ! beginEdit ("Move recording"))
        return false;

    if (clip.getClipTrack() != target && ! clip.moveTo (*target))
        return false;

    clip.setStart (te::TimePosition::fromSeconds (juce::jmax (0.0, newStart.inSeconds())), false, true);
    return true;
}

bool Session::trimClipStart (te::Clip& clip, te::TimePosition newStart)
{
    if (! beginEdit ("Trim recording"))
        return false;

    auto pos = clip.getPosition();
    // Can't reveal audio before the file starts, and keep at least 10 ms.
    auto earliest = pos.getStart() - pos.getOffset();
    auto latest = pos.getEnd() - te::TimeDuration::fromSeconds (minClipSeconds);
    auto start = te::TimePosition::fromSeconds (juce::jlimit (juce::jmax (0.0, earliest.inSeconds()), latest.inSeconds(), newStart.inSeconds()));

    clip.setStart (start, true, false);
    return true;
}

bool Session::trimClipEnd (te::Clip& clip, te::TimePosition newEnd)
{
    if (! beginEdit ("Trim recording"))
        return false;

    auto pos = clip.getPosition();
    auto latest = pos.getStart() + clip.getMaximumLength() - pos.getOffset();

    if (drumPattern (clip).has_value())
    {
        // Patterns repeat to fill any length; keep that to 64 bars.
        auto& tempo = editPtr->tempoSequence;
        auto bpb = tempo.getTimeSigAt (pos.getStart()).numerator.get();
        latest = juce::jmin (latest, tempo.toTime (tempo.toBeats (pos.getStart()) + te::BeatDuration::fromBeats (64.0 * bpb)));
    }
    auto earliest = pos.getStart() + te::TimeDuration::fromSeconds (minClipSeconds);
    auto end = te::TimePosition::fromSeconds (juce::jlimit (earliest.inSeconds(), latest.inSeconds(), newEnd.inSeconds()));

    clip.setEnd (end, true);

    // A longer pattern clip repeats its pattern. While dragging, the notes are written once at the end.
    if (drumPattern (clip).has_value())
    {
        if (gestureOpen)
            drumsToRewrite.addIfNotAlreadyThere (clip.itemID);
        else
            writeDrumNotes (clip);
    }

    return true;
}

te::Clip* Session::splitClip (te::Clip& clip, te::TimePosition at)
{
    auto pos = clip.getPosition();

    if (at <= pos.getStart() + te::TimeDuration::fromSeconds (minClipSeconds)
         || at >= pos.getEnd() - te::TimeDuration::fromSeconds (minClipSeconds))
        return nullptr;

    auto* ct = clip.getClipTrack();

    if (ct == nullptr || ! beginEdit ("Split"))
        return nullptr;

    return ct->splitClip (clip, at);
}

bool Session::applyVocalSettings (int trackIndex, const VocalSettings& settings)
{
    auto* t = track (trackIndex);

    if (t == nullptr || isRecording())
        return false;

    beginGesture ("Sound like the record");

    for (auto& [id, values] : settings.effects)
    {
        te::Plugin* fx = nullptr;

        for (auto* p : effectsOn (trackIndex))
            if (p->getPluginType() == effects::pluginTypeFor (id))
                fx = p;

        if (fx == nullptr)
            fx = addEffect (trackIndex, id);

        if (fx == nullptr)
            continue;

        for (auto& [param, value] : values)
            if (auto ap = fx->getAutomatableParameterByID (param))
                ap->setParameter (value, juce::sendNotificationSync);

        if (auto* effect = dynamic_cast<Effect*> (fx))
            effect->setPresetName ("Matched", &editPtr->getUndoManager());
    }

    // Through the saved value, so undo puts the volume back too.
    if (auto* vol = t->getVolumePlugin())
    {
        // The engine never records its volume control for undo, so the saved value is written here
        // (inside this step) and the control told to follow; undo and redo resync it the same way.
        vol->state.setProperty (te::IDs::volume, vol->volume.get(), nullptr);   // a value for undo to return to
        vol->volume.setValue (te::decibelsToVolumeFaderPosition (settings.volumeDb), &editPtr->getUndoManager());

        if (auto param = vol->getAutomatableParameterByID ("volume"))
            param->updateFromAttachedValue();
    }

    endGesture();
    return true;
}

te::Clip* Session::addToSection (te::Clip& clip, te::TimeRange range, const std::function<bool (ChainRef)>& add)
{
    if (isRecording() || dynamic_cast<te::AudioClipBase*> (&clip) == nullptr)
        return nullptr;

    auto whole = clip.getPosition().time;
    auto part = range.getIntersectionWith (whole);

    if (part.getLength() < te::TimeDuration::fromSeconds (minClipSeconds))
        return nullptr;

    // Part of the caller's gesture (several tracks at once) when one is open.
    auto own = ! gestureOpen;
    if (own) beginGesture ("Effect on part of a recording");

    // A cut closer than 10 ms to an end would leave a sliver nobody could see or grab.
    constexpr auto sliver = 0.01;
    auto* section = &clip;

    if ((part.getStart() - whole.getStart()).inSeconds() > sliver)
        section = splitClip (clip, part.getStart());

    if (section != nullptr && (whole.getEnd() - part.getEnd()).inSeconds() > sliver)
        splitClip (*section, part.getEnd());   // the section is the left half

    if (section == nullptr || ! add (ChainRef::section (section->itemID)))
    {
        if (own) cancelGesture();
        return nullptr;
    }

    if (own) endGesture();
    return section;
}

te::Clip* Session::duplicateClip (te::Clip& clip)
{
    if (! beginEdit ("Duplicate"))
        return nullptr;

    auto copy = te::duplicateClip (clip);

    if (copy == nullptr)
        return nullptr;

    copy->setStart (clip.getPosition().getEnd(), false, true);
    return copy.get();
}

bool Session::setClipGainDb (te::Clip& clip, float db)
{
    auto* ac = dynamic_cast<te::AudioClipBase*> (&clip);

    if (ac == nullptr || ! beginEdit ("Clip gain"))
        return false;

    ac->setGainDB (juce::jlimit (-48.0f, 12.0f, db));
    return true;
}

bool Session::setClipFades (te::Clip& clip, te::TimeDuration fadeIn, te::TimeDuration fadeOut)
{
    auto* ac = dynamic_cast<te::AudioClipBase*> (&clip);

    if (ac == nullptr || ! beginEdit ("Fade"))
        return false;

    auto half = clip.getPosition().getLength().inSeconds() * 0.5;
    ac->setFadeIn (te::TimeDuration::fromSeconds (juce::jlimit (0.0, half, fadeIn.inSeconds())));
    ac->setFadeOut (te::TimeDuration::fromSeconds (juce::jlimit (0.0, half, fadeOut.inSeconds())));
    return true;
}

bool Session::setTempo (double bpm)
{
    auto* tempo = editPtr->tempoSequence.getTempo (0);

    if (tempo == nullptr || ! beginEdit ("Tempo"))
        return false;

    // Recorded audio stays where it was played; Tracktion would otherwise move clips with the bars.
    // Drum patterns do the opposite: they keep their bars and beats, so they speed up or slow down.
    std::vector<std::pair<te::Clip::Ptr, te::ClipPosition>> positions;
    std::vector<std::pair<te::Clip::Ptr, std::array<double, 3>>> drumBeats;   // start, end, content beat at start
    auto& tempoSeq = editPtr->tempoSequence;

    for (auto* t : te::getAudioTracks (*editPtr))
        for (auto* c : t->getClips())
        {
            if (drumPattern (*c).has_value())
            {
                auto pos = c->getPosition();
                drumBeats.push_back ({ c, { tempoSeq.toBeats (pos.getStart()).inBeats(), tempoSeq.toBeats (pos.getEnd()).inBeats(),
                                            c->getContentBeatAtTime (pos.getStart()).inBeats() } });
            }
            else
            {
                positions.emplace_back (c, c->getPosition());
            }
        }

    for (auto* m : editPtr->getMarkerManager().getMarkers())
        positions.emplace_back (m, m->getPosition());

    tempo->setBpm (juce::jlimit (30.0, 300.0, bpm));

    for (auto& [clip, pos] : positions)
        clip->setPosition (pos);

    for (auto& [clip, beats] : drumBeats)
    {
        auto start = tempoSeq.toTime (te::BeatPosition::fromBeats (beats[0]));
        auto end = tempoSeq.toTime (te::BeatPosition::fromBeats (beats[1]));
        auto contentStart = tempoSeq.toTime (te::BeatPosition::fromBeats (beats[0] - beats[2]));
        clip->setPosition ({ { start, end }, start - contentStart });
    }

    updateEffectTempo();
    return true;
}

bool Session::setTimeSignature (int numerator, int denominator)
{
    auto* sig = editPtr->tempoSequence.getTimeSig (0);
    auto validDenominator = denominator == 2 || denominator == 4 || denominator == 8 || denominator == 16;

    if (sig == nullptr || numerator < 1 || numerator > 16 || ! validDenominator || ! beginEdit ("Time signature"))
        return false;

    sig->setStringTimeSig (juce::String (numerator) + "/" + juce::String (denominator));
    return true;
}

void Session::setMetronome (bool on)
{
    editPtr->clickTrackEnabled = on;
    editPtr->clickTrackEmphasiseBars = true;
}

bool Session::metronome() const                      { return editPtr->clickTrackEnabled.get(); }
void Session::setMetronomeVolume (float g)           { editPtr->setClickTrackVolume (juce::jlimit (0.2f, 1.0f, g)); }
float Session::metronomeVolume() const               { return editPtr->getClickTrackVolume(); }
void Session::setCountIn (te::Edit::CountIn c)       { editPtr->setCountInMode (c); }
te::Edit::CountIn Session::countIn() const           { return editPtr->getCountInMode(); }

void Session::setLoopRange (te::TimeRange r)   { if (! isRecording()) editPtr->getTransport().setLoopRange (r); }
te::TimeRange Session::loopRange() const        { return editPtr->getTransport().getLoopRange(); }
void Session::setLooping (bool on)
{
    if (isRecording())
        return; // Tracktion ends the take when looping changes

    editPtr->getTransport().looping = on;

    if (on)
        editPtr->recordingPunchInOut = false;
}
bool Session::looping() const                   { return editPtr->getTransport().looping.get(); }
void Session::setPunch (bool on)
{
    if (isRecording())
        return;

    editPtr->recordingPunchInOut = on;

    if (on)
        editPtr->getTransport().looping = false;
}
bool Session::punch() const                     { return editPtr->recordingPunchInOut.get(); }

// Tracktion's own take switching needs a Tracktion Project and removes the take otherwise,
// so takes are switched here by pointing the clip at the take's file. Every take stays on disk
// and in the clip's take list.
namespace
{
    const juce::Identifier currentTakeId ("tracksmithTake");

    juce::ValueTree takesOf (te::Clip& c)   { return c.state.getChildWithName (te::IDs::TAKES); }

    juce::File takeFile (te::Clip& c, int index)
    {
        auto take = takesOf (c).getChild (index);
        return take.isValid() ? te::SourceFileReference::findFileFromString (c.edit, take[te::IDs::source].toString()) : juce::File();
    }
}

int Session::numTakes (te::Clip& c) const
{
    if (dynamic_cast<te::WaveAudioClip*> (&c) == nullptr)
        return 1;

    return juce::jmax (1, takesOf (c).getNumChildren());
}

int Session::currentTake (te::Clip& c) const
{
    if (c.state.hasProperty (currentTakeId))
        return juce::jlimit (0, numTakes (c) - 1, (int) c.state[currentTakeId]);

    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (&c))
        for (int i = 0; i < takesOf (c).getNumChildren(); ++i)
            if (takeFile (c, i) == wc->getOriginalFile())
                return i;

    return 0;
}

bool Session::setCurrentTake (te::Clip& c, int index)
{
    auto* wc = dynamic_cast<te::WaveAudioClip*> (&c);

    if (wc == nullptr || ! juce::isPositiveAndBelow (index, takesOf (c).getNumChildren()))
        return false;

    auto file = takeFile (c, index);

    if (! file.existsAsFile() || ! beginEdit ("Choose take"))
        return false;

    wc->getSourceFileReference().setToFile (file, te::SourceFileReference::PathStyle::alwaysRelative, false);
    c.state.setProperty (currentTakeId, index, &editPtr->getUndoManager());
    return true;
}

namespace
{
    std::unique_ptr<juce::PropertiesFile> latencyStore (te::Engine& engine)
    {
        juce::PropertiesFile::Options o;
        o.storageFormat = juce::PropertiesFile::storeAsXML;
        return std::make_unique<juce::PropertiesFile> (engine.getPropertyStorage().getAppPrefsFolder().getChildFile ("MeasuredLatency.xml"), o);
    }

    bool isRecordedTake (te::Clip& c, const juce::File& audioDir)
    {
        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (&c))
            return wc->getOriginalFile().isAChildOf (audioDir) && wc->getOriginalFile().getFileName().contains ("_Take_");

        return false;
    }
}

void Session::applyMeasuredLatency (const juce::String& deviceName, int roundTripSamples)
{
    auto& dm = editPtr->engine.getDeviceManager();
    auto* device = dm.deviceManager.getCurrentAudioDevice();
    auto rate = device != nullptr ? device->getCurrentSampleRate() : 48000.0;
    setRecordingOffsetMs ((roundTripSamples - dm.getRecordAdjustmentSamples()) * 1000.0 / rate);

    auto store = latencyStore (editPtr->engine);
    store->setValue (deviceName, roundTripSamples);
    store->saveIfNeeded();
}

void Session::setRecordingOffsetMs (double ms)
{
    ms = juce::jlimit (-500.0, 500.0, ms);

    for (auto* d : editPtr->engine.getDeviceManager().getWaveInputDevices())
        d->setRecordAdjustmentMs (ms);

    auto store = latencyStore (editPtr->engine);
    store->setValue ("recordingOffsetMs", ms);
    store->saveIfNeeded();
}

double Session::recordingOffsetMs() const
{
    return latencyStore (editPtr->engine)->getDoubleValue ("recordingOffsetMs", 0.0);
}

std::optional<int> Session::measuredLatency (const juce::String& deviceName) const
{
    auto store = latencyStore (editPtr->engine);

    if (! store->containsKey (deviceName))
        return std::nullopt;

    return store->getIntValue (deviceName);
}

int Session::recordedTakeCount() const
{
    int n = 0;

    for (auto* t : te::getAudioTracks (*editPtr))
        for (auto* c : t->getClips())
            n += isRecordedTake (*c, projectFolder.audioDir()) ? 1 : 0;

    return n;
}

bool Session::shiftRecordedTakes (te::TimeDuration delta)
{
    if (recordedTakeCount() == 0 || ! beginEdit ("Line up recordings"))
        return false;

    for (auto* t : te::getAudioTracks (*editPtr))
        for (auto* c : t->getClips())
            if (isRecordedTake (*c, projectFolder.audioDir()))
            {
                auto pos = c->getPosition();
                auto newStart = (pos.getStart() + delta).inSeconds();

                if (newStart >= 0.0)
                {
                    c->setStart (te::TimePosition::fromSeconds (newStart), false, true);
                }
                else
                {
                    // Can't go before 0: keep the start and play the audio earlier instead.
                    auto cut = te::TimeDuration::fromSeconds (juce::jmin (-newStart, pos.getLength().inSeconds() - minClipSeconds));
                    c->setPosition ({ { te::TimePosition(), pos.getEnd() - (pos.getStart() - te::TimePosition()) - cut }, pos.getOffset() + cut });
                }
            }

    return true;
}

juce::ReferenceCountedArray<te::MarkerClip> Session::sortedMarkers() const
{
    auto list = editPtr->getMarkerManager().getMarkers();
    std::sort (list.begin(), list.end(), [] (auto* a, auto* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
    return list;
}

bool Session::addMarker (te::TimePosition at, const juce::String& name)
{
    if (! beginEdit ("Add marker"))
        return false;

    editPtr->ensureMarkerTrack();
    auto& mm = editPtr->getMarkerManager();
    auto marker = mm.createMarker (mm.getNextUniqueID(), at, te::TimeDuration::fromSeconds (0.5), nullptr);

    if (marker == nullptr)
        return false;

    marker->setName (name);
    return true;
}

bool Session::renameMarker (int index, const juce::String& name)
{
    auto list = sortedMarkers();

    if (! juce::isPositiveAndBelow (index, list.size()) || ! beginEdit ("Rename marker"))
        return false;

    list[index]->setName (name);
    return true;
}

bool Session::deleteMarker (int index)
{
    auto list = sortedMarkers();

    if (! juce::isPositiveAndBelow (index, list.size()) || ! beginEdit ("Delete marker"))
        return false;

    list[index]->removeFromParent();
    return true;
}

juce::Array<std::pair<te::TimePosition, juce::String>> Session::markers() const
{
    juce::Array<std::pair<te::TimePosition, juce::String>> out;

    for (auto* m : sortedMarkers())
        out.add ({ m->getPosition().getStart(), m->getName() });

    return out;
}

void Session::undo()             { if (! isRecording() && ! gestureOpen) editPtr->undo(); afterUndoOrRedo(); }
void Session::redo()             { if (! isRecording() && ! gestureOpen) editPtr->redo(); afterUndoOrRedo(); }

void Session::afterUndoOrRedo()
{
    // Volume controls don't follow the song when undo changes it underneath them.
    for (auto* t : te::getAudioTracks (*editPtr))
        if (auto* vol = t->getVolumePlugin())
            if (auto param = vol->getAutomatableParameterByID ("volume"))
                param->updateFromAttachedValue();

    updateDirectMonitor();
}
bool Session::canUndo() const    { return editPtr->getUndoManager().canUndo(); }
bool Session::canRedo() const    { return editPtr->getUndoManager().canRedo(); }

te::TimePosition Session::snap (te::TimePosition t) const
{
    auto& ts = editPtr->tempoSequence;
    return snapToGrid (t, grid, ts.getBpmAt (t), ts.getTimeSigAt (t).numerator.get());
}

te::TimeDuration Session::nudgeStep (bool fine) const
{
    return fine ? te::TimeDuration::fromSeconds (0.001) : gridStepNow();
}

bool Session::moveClipBy (te::Clip& clip, te::TimeDuration delta)
{
    auto index = indexOf (clip.getTrack());
    return moveClip (clip, clip.getPosition().getStart() + delta, index);
}

te::TimeDuration Session::gridStepNow() const
{
    auto& ts = editPtr->tempoSequence;
    return gridStep (grid, ts.getBpmAt (position()), ts.getTimeSigAt (position()).numerator.get());
}

//==============================================================================
te::AudioTrack* Session::returnTrack (int bus) const
{
    for (auto* t : te::getAudioTracks (*editPtr))
        if (t->state.hasProperty (returnBusId) && (int) t->state[returnBusId] == bus)
            return t;

    return nullptr;
}

void Session::ensureSendBuses()
{
    struct Bus { const char* name; const char* effect; const char* preset; };
    const Bus buses[] = { { "Reverb", "reverb", "Vocal Plate" }, { "Delay", "delay", "Quarter" } };

    for (int bus = 0; bus < 2; ++bus)
    {
        if (returnTrack (bus) != nullptr)
            continue;

        auto t = editPtr->insertNewAudioTrack (te::TrackInsertPoint::getEndOfTracks (*editPtr), nullptr, true);

        if (t == nullptr)
            continue;

        t->setName (buses[bus].name);
        t->state.setProperty (returnBusId, bus, &editPtr->getUndoManager());
        editPtr->setAuxBusName (bus, buses[bus].name);

        auto ret = t->pluginList.insertPlugin (te::createValueTree (te::IDs::PLUGIN, te::IDs::type, te::AuxReturnPlugin::xmlTypeName), 0);
        if (auto* r = dynamic_cast<te::AuxReturnPlugin*> (ret.get()))
            r->busNumber = bus;

        // The bus effect, fully wet: the send level decides how much you hear.
        if (auto fx = editPtr->getPluginCache().createNewPlugin (effects::pluginTypeFor (buses[bus].effect), {}))
        {
            t->pluginList.insertPlugin (fx, 1, nullptr);
            applyPreset (*fx, buses[bus].preset);

            if (auto mix = fx->getAutomatableParameterByID ("mix"))
                mix->setParameter (100.0f, juce::sendNotification);
        }
    }
}

bool Session::setSendLevel (int trackIndex, int bus, float db)
{
    auto* t = track (trackIndex);

    if (t == nullptr || ! juce::isPositiveAndBelow (bus, 2) || ! beginEdit ("Send level"))
        return false;

    ensureSendBuses();
    auto* send = t->getAuxSendPlugin (bus);

    if (send == nullptr)
    {
        // Post-fader: after the track's volume, before its meter.
        auto index = t->pluginList.indexOf (t->getVolumePlugin()) + 1;
        auto created = t->pluginList.insertPlugin (te::AuxSendPlugin::create(), index);
        send = dynamic_cast<te::AuxSendPlugin*> (created.get());

        if (send == nullptr)
            return false;

        send->busNumber = bus;
    }

    send->setGainDb (juce::jlimit (-100.0f, 6.0f, db));
    return true;
}

float Session::sendLevel (int trackIndex, int bus) const
{
    if (auto* t = track (trackIndex))
        if (auto* send = t->getAuxSendPlugin (bus))
            return send->getGainDb();

    return -100.0f;
}

te::PluginList* Session::chainFor (ChainRef ref) const
{
    if (ref.isSection())
    {
        auto* clip = dynamic_cast<te::AudioClipBase*> (te::findClipForID (*editPtr, ref.clip));
        return clip != nullptr && clip->canHaveEffects() ? clip->getPluginList() : nullptr;
    }

    if (ref.track < 0)
        return &editPtr->getMasterPluginList();

    if (auto* t = track (ref.track))
        return &t->pluginList;

    return nullptr;
}

int Session::chainLimit (ChainRef ref) const
{
    auto limits = editPtr->engine.getEngineBehaviour().getEditLimits();
    return ref.isSection() ? limits.maxPluginsOnClip : ref.track < 0 ? limits.maxNumMasterPlugins : limits.maxPluginsOnTrack;
}

bool Session::isUserEffect (te::Plugin* p)
{
    // Everything except the engine's own volume, meter and send/return plumbing.
    return p != nullptr
        && dynamic_cast<te::VolumeAndPanPlugin*> (p) == nullptr
        && dynamic_cast<te::LevelMeterPlugin*> (p) == nullptr
        && dynamic_cast<te::AuxSendPlugin*> (p) == nullptr
        && dynamic_cast<te::AuxReturnPlugin*> (p) == nullptr
        && dynamic_cast<LoudnessMeterPlugin*> (p) == nullptr
        && dynamic_cast<DrumKitPlugin*> (p) == nullptr;
}

juce::Array<te::Plugin*> Session::effectsOn (ChainRef ref) const
{
    juce::Array<te::Plugin*> out;

    if (auto* list = chainFor (ref))
        for (auto* p : *list)
            if (isUserEffect (p))
                out.add (p);

    return out;
}

bool Session::isChainFull (ChainRef ref) const
{
    auto* list = chainFor (ref);
    return list != nullptr && list->size() >= chainLimit (ref);
}

juce::String Session::whyCantAddEffect (ChainRef trackIndex) const
{
    if (isRecording())                return "Effects can't be added while recording.";
    if (chainFor (trackIndex) == nullptr) return "Select a track first.";
    if (isChainFull (trackIndex))     return "This chain is full. Remove an effect to make room.";
    return "That effect couldn't be added.";
}

te::Plugin* Session::addEffect (ChainRef trackIndex, const juce::String& effectId, int position)
{
    if (effects::find (effectId) == nullptr)
        return nullptr;

    return insertUserPlugin (trackIndex, position, "Add effect",
                             [this, effectId] { return editPtr->getPluginCache().createNewPlugin (effects::pluginTypeFor (effectId), {}); });
}

te::Plugin* Session::addPlugin (ChainRef trackIndex, const juce::PluginDescription& desc, int position)
{
    return insertUserPlugin (trackIndex, position, "Add plugin",
                             [this, desc] { return editPtr->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, desc); });
}

bool Session::isPluginMissing (te::Plugin& p)
{
    auto* ext = dynamic_cast<te::ExternalPlugin*> (&p);
    return ext != nullptr && ext->getAudioPluginInstance() == nullptr;
}

juce::String Session::pluginProblem (te::Plugin& p)
{
    auto* ext = dynamic_cast<te::ExternalPlugin*> (&p);

    if (ext == nullptr || ext->getAudioPluginInstance() != nullptr)
        return {};

    if (auto* b = dynamic_cast<TracksmithBehaviour*> (&p.engine.getEngineBehaviour());
        b != nullptr && b->isPluginBlocked && b->isPluginBlocked (ext->desc.createIdentifierString()))
        return p.getName() + " was turned off because it crashed Tracksmith while a song was loading. "
               "Try it again from Audio > Plugins (Try skipped again).";

    if (ext->isMissing())
        return p.getName() + " isn't installed on this Mac. It passes the sound through and keeps its settings.";

    auto error = ext->getLoadError();
    return p.getName() + " couldn't be loaded" + (error.isNotEmpty() ? ": " + error : juce::String (".")) + " It passes the sound through.";
}

te::Plugin* Session::insertUserPlugin (ChainRef trackIndex, int position, const juce::String& undoName, std::function<te::Plugin::Ptr()> create)
{
    auto* list = chainFor (trackIndex);

    if (list == nullptr)
        return nullptr;

    if (list->size() >= chainLimit (trackIndex))
        return nullptr;   // the chain is full

    if (! beginEdit (undoName))
        return nullptr;

    auto plugin = create();

    if (plugin == nullptr)
        return nullptr;

    // User effects go before the engine's volume/pan and meter, so the fader and meter see their output.
    auto existing = effectsOn (trackIndex);
    int index = list->size();

    for (int i = 0; i < list->size(); ++i)
        if (! isUserEffect ((*list)[i]))
        {
            index = i;
            break;
        }

    if (juce::isPositiveAndBelow (position, existing.size()))
        index = list->indexOf (existing[position]);
    else if (! existing.isEmpty())
        index = juce::jmin (index, list->indexOf (existing.getLast()) + 1);

    // On a drum track the kit makes the sound, so effects always come after it.
    for (int i = 0; i < list->size(); ++i)
        if (dynamic_cast<DrumKitPlugin*> ((*list)[i]) != nullptr)
            index = juce::jmax (index, i + 1);

    list->insertPlugin (plugin, index, nullptr);

    // Tracktion turns plugins away when a chain is full.
    if (! list->contains (plugin.get()))
        return nullptr;

    if (auto* fx = dynamic_cast<Effect*> (plugin.get()))
        fx->setBpm (editPtr->tempoSequence.getBpmAt ({}));

    return plugin.get();
}

bool Session::removeEffect (te::Plugin& plugin)
{
    if (! isUserEffect (&plugin) || ! beginEdit ("Remove effect"))
        return false;

    plugin.deleteFromParent();
    return true;
}

bool Session::silence (int trackIndex, te::TimeRange r)
{
    auto* t = track (trackIndex);

    if (t == nullptr || isRecording() || r.isEmpty())
        return false;

    juce::Array<te::Clip*> hit;
    for (auto* c : t->getClips())
        if (c->getPosition().time.overlaps (r))
            hit.add (c);

    if (hit.isEmpty())
        return false;

    // One undo step, unless the caller's gesture (several tracks at once) already holds it.
    auto own = ! gestureOpen;
    if (own) beginGesture ("Silence");

    const auto edge = te::TimeDuration::fromSeconds (minClipSeconds);

    for (auto* c : hit)
    {
        // Cut off what's before the part (kept), then what's after it (kept); what's left goes.
        auto* inside = c;
        auto pos = inside->getPosition();

        if (r.getStart() > pos.getStart() + edge)
        {
            if (r.getStart() >= pos.getEnd() - edge)
                continue;   // only a sliver of this recording is inside the part
            inside = splitClip (*inside, r.getStart());
            if (inside == nullptr)
                continue;
        }

        if (r.getEnd() < inside->getPosition().getEnd() - edge)
        {
            if (r.getEnd() <= inside->getPosition().getStart() + edge)
                continue;
            splitClip (*inside, r.getEnd());
        }

        deleteClip (inside);
    }

    if (own) endGesture();
    return true;
}

bool Session::copyEffects (int from, int to)
{
    auto* source = track (from);
    auto* dest = track (to);

    if (source == nullptr || dest == nullptr || from == to || isRecording())
        return false;

    beginGesture ("Copy effects");

    for (auto* p : effectsOn (to))
        removeEffect (*p);

    for (auto* p : effectsOn (from))
    {
        // A copy with its own identity, so the two takes can be changed apart.
        auto state = p->state.createCopy();
        te::EditItemID::remapIDs (state, nullptr, [this] { return editPtr->createNewItemID(); });
        insertUserPlugin (to, -1, "Copy effects", [this, state] { return editPtr->getPluginCache().createNewPlugin (state); });
    }

    if (auto* a = source->getVolumePlugin())
        if (auto* b = dest->getVolumePlugin())
            b->setVolumeDb (a->getVolumeDb());

    endGesture();
    return true;
}

bool Session::moveEffect (te::Plugin& plugin, int newPosition)
{
    auto* list = plugin.getOwnerList();

    if (list == nullptr || ! isUserEffect (&plugin) || ! beginEdit ("Move effect"))
        return false;

    juce::Array<te::Plugin*> chain;

    for (auto* p : *list)
        if (isUserEffect (p))
            chain.add (p);

    newPosition = juce::jlimit (0, chain.size() - 1, newPosition);

    if (chain.indexOf (&plugin) == newPosition)
        return true;

    te::Plugin::Ptr keep (&plugin);
    auto state = plugin.state;
    auto parent = state.getParent();
    chain.removeFirstMatchingValue (&plugin);
    auto targetIndex = newPosition < chain.size() ? parent.indexOf (chain[newPosition]->state)
                                                  : parent.indexOf (chain.getLast()->state) + 1;
    parent.moveChild (parent.indexOf (state), targetIndex > parent.indexOf (state) ? targetIndex - 1 : targetIndex,
                      &editPtr->getUndoManager());
    return true;
}

bool Session::isEffectBypassed (te::Plugin& plugin) const
{
    if (auto* fx = dynamic_cast<Effect*> (&plugin))
        return fx->isBypassed();

    return ! plugin.isEnabled();
}

bool Session::setEffectBypassed (te::Plugin& plugin, bool bypassed)
{
    if (! beginEdit (bypassed ? "Bypass effect" : "Enable effect"))
        return false;

    if (auto* fx = dynamic_cast<Effect*> (&plugin))
        fx->setBypassed (bypassed, &editPtr->getUndoManager());
    else
        plugin.setEnabled (! bypassed);

    return true;
}

bool Session::applyPreset (te::Plugin& plugin, const juce::String& presetName)
{
    auto* fx = dynamic_cast<Effect*> (&plugin);

    if (fx == nullptr)
        return false;

    for (auto& preset : fx->info().presets)
    {
        if (preset.name != presetName)
            continue;

        if (! beginEdit ("Preset"))
            return false;

        // Start from the defaults so presets don't inherit earlier tweaks.
        for (auto& spec : fx->info().params)
            if (auto param = plugin.getAutomatableParameterByID (spec.id))
                param->setParameter (spec.def, juce::sendNotification);

        for (auto& [id, value] : preset.values)
            if (auto param = plugin.getAutomatableParameterByID (id))
                param->setParameter (value, juce::sendNotification);

        fx->setPresetName (presetName, &editPtr->getUndoManager());
        return true;
    }

    return false;
}

bool Session::applyChain (ChainRef trackIndex, const juce::String& chainName)
{
    for (auto& chain : effects::chains())
    {
        if (chain.name != chainName)
            continue;

        if (chainFor (trackIndex) == nullptr || isRecording())
            return false;

        // Inside a bigger step (karaoke setup) it joins that one; otherwise it is its own step.
        auto ownStep = ! gestureOpen;

        if (ownStep)
            beginGesture ("Add " + chainName + " chain");

        for (auto& [effectId, presetName] : chain.steps)
            if (auto* p = addEffect (trackIndex, effectId))
                applyPreset (*p, presetName);

        if (ownStep)
            endGesture();

        return true;
    }

    return false;
}

void Session::updateEffectTempo()
{
    auto bpm = editPtr->tempoSequence.getBpmAt ({});

    for (auto* p : te::getAllPlugins (*editPtr, false))
        if (auto* fx = dynamic_cast<Effect*> (p))
            fx->setBpm (bpm);
}

LoudnessMeterPlugin* Session::loudnessMeter() const
{
    for (auto* p : editPtr->getMasterPluginList())
        if (auto* m = dynamic_cast<LoudnessMeterPlugin*> (p))
            return m;

    return nullptr;
}

void Session::ensureLoudnessMeter()
{
    if (loudnessMeter() == nullptr)
        editPtr->getMasterPluginList().insertPlugin (editPtr->getPluginCache().createNewPlugin (LoudnessMeterPlugin::xmlTypeName, {}), -1, nullptr);
}

LiveLoudness Session::loudness()
{
    LiveLoudness l;

    if (auto* m = loudnessMeter())
        l = m->collect();

    // The meter sits before the master fader in Tracktion's graph; add the fader so it reads what you hear.
    if (auto vol = editPtr->getMasterVolumePlugin())
    {
        auto db = (double) vol->getVolumeDb();
        l.momentary += db;
        l.shortTerm += db;
        l.integrated += db;
    }

    return l;
}

void Session::resetLoudness()
{
    if (auto* m = loudnessMeter())
        m->resetIntegrated();
}

te::LevelMeterPlugin* Session::masterMeter()
{
    auto& list = editPtr->getMasterPluginList();

    for (auto* p : list)
        if (auto* lm = dynamic_cast<te::LevelMeterPlugin*> (p))
            return lm;

    auto plugin = list.insertPlugin (te::LevelMeterPlugin::create(), -1);
    return dynamic_cast<te::LevelMeterPlugin*> (plugin.get());
}

bool Session::deleteClip (te::Clip* clip)
{
    if (clip == nullptr || ! beginEdit ("Delete recording"))
        return false;

    clip->removeFromParent();
    return true;
}

void Session::renameTrack (int index, const juce::String& name)
{
    if (auto* t = track (index))
        if (beginEdit ("Rename track"))
            t->setName (cleanTrackName (name));
}

void Session::deleteTrack (int index)
{
    if (auto* t = track (index); t != nullptr && beginEdit ("Delete track")) // refused while recording: would discard the take
    {
        if (auto* in = inputFeeding (index))
        {
            in->setRecordingEnabled (t->itemID, false);
            [[maybe_unused]] auto r = in->removeTarget (t->itemID, &editPtr->getUndoManager());
        }

        editPtr->deleteTrack (t);
    }

    updateDirectMonitor();
}

te::WaveAudioClip* Session::importAudio (int trackIndex, const juce::File& source, te::TimePosition start)
{
    auto* t = track (trackIndex);

    if (t == nullptr || ! source.existsAsFile() || ! beginEdit ("Import audio"))
        return nullptr;

    auto file = source;

    if (! source.isAChildOf (projectFolder.audioDir()))
    {
        file = projectFolder.audioDir().getNonexistentChildFile (source.getFileNameWithoutExtension(),
                                                                 source.getFileExtension(), false);
        if (! source.copyFileTo (file))
            return nullptr;
    }

    te::AudioFile audioFile (editPtr->engine, file);

    if (! audioFile.isValid())
    {
        if (file != source)
            file.deleteFile();

        return nullptr;
    }

    auto length = te::TimeDuration::fromSeconds (audioFile.getLength());
    auto clip = t->insertWaveClip (file.getFileNameWithoutExtension(), file,
                                   { { start, start + length }, {} }, false);
    return clip.get();
}

//==============================================================================
void Session::setLive (bool on)
{
    if (! on && isRecording())
        return;   // never cut a take short

    live = on;

    if (on)
    {
        editPtr->getTransport().ensureContextAllocated();
        setLiveMonitoring (liveMonitoringOn);   // input monitoring is shared by every song, so it follows the live one
    }
    else
    {
        stop();
        directMonitor.setHeardInputs ({});
        editPtr->getTransport().freePlaybackContext();
    }
}

void Session::play()
{
    if (canStart && ! canStart())
        return;

    if (! editPtr->getTransport().isPlaying())
        resetLoudness();   // integrated loudness covers this play-through

    editPtr->getTransport().play (false);
    startTimerHz (20);
}

void Session::timerCallback()
{
    auto& transport = editPtr->getTransport();

    if (! transport.isPlaying())
    {
        stopTimer();
        return;
    }

    if (transport.isRecording())
    {
        if (++healthCountdown >= 5) // every 250 ms
        {
            healthCountdown = 0;
            checkRecordingHealth();
        }

        return;
    }

    if (transport.looping.get())
        return;

    auto end = length();

    if (end <= te::TimeDuration())
    {
        if (! metronome())
            transport.stop (false, false);

        return;
    }

    if (position() >= te::TimePosition() + end)
        transport.stop (false, false);
}
void Session::stop()             { stopTransport(); }
void Session::togglePlay()       { if (isPlaying()) stop(); else play(); }
bool Session::isPlaying() const  { return editPtr->getTransport().isPlaying(); }

te::TimePosition Session::position() const
{
    return editPtr->getTransport().getPosition();
}

void Session::setPosition (te::TimePosition t)
{
    if (isRecording())
        return; // Tracktion ends the take on a seek


    editPtr->getTransport().setPosition (t);
}

te::TimeDuration Session::length() const
{
    return editPtr->getLength();
}

bool Session::renderTo (const juce::File& wavFile, double sampleRate, te::TimeDuration tail)
{
    auto end = length() + tail;

    if (length() <= te::TimeDuration())
        return false;

    te::Renderer::Parameters params (*editPtr);
    params.destFile = wavFile;
    params.audioFormat = editPtr->engine.getAudioFileFormatManager().getWavFormat();
    params.bitDepth = 24;
    params.sampleRateForAudio = sampleRate;
    params.time = { te::TimePosition(), te::TimePosition() + end };
    params.tracksToDo = te::toBitSet (te::getAllTracks (*editPtr));
    params.usePlugins = true;
    params.useMasterPlugins = true;

    wavFile.deleteFile();
    return te::Renderer::renderToFile ("Render", params) != juce::File();
}

bool Session::renderRange (te::TimeRange range, double sampleRate, juce::AudioBuffer<float>& out,
                           const juce::Array<te::Track*>* tracks, bool masterPlugins)
{
    if (range.getLength() <= te::TimeDuration() || sampleRate <= 0.0)
        return false;

    auto temp = juce::File::createTempFile (".wav");
    te::Renderer::Parameters params (*editPtr);
    params.destFile = temp;
    params.audioFormat = editPtr->engine.getAudioFileFormatManager().getWavFormat();
    params.bitDepth = 32;
    params.sampleRateForAudio = sampleRate;
    params.time = range;
    params.tracksToDo = te::toBitSet (tracks != nullptr ? *tracks : te::getAllTracks (*editPtr));
    params.usePlugins = true;
    params.useMasterPlugins = masterPlugins;
    params.checkNodesForAudio = false;   // a track with nothing on it renders as silence, not an error

    auto rendered = te::Renderer::renderToFile ("Export", params);

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (rendered != juce::File() ? formats.createReaderFor (temp) : nullptr);
    auto ok = reader != nullptr;

    if (ok)
    {
        auto wanted = (int) std::lround (range.getLength().inSeconds() * sampleRate);
        out.setSize (2, wanted);
        out.clear();
        auto n = (int) juce::jmin ((juce::int64) wanted, reader->lengthInSamples);
        reader->read (&out, 0, n, 0, true, reader->numChannels > 1);

        if (reader->numChannels == 1)
            out.copyFrom (1, 0, out, 0, 0, n);
    }

    reader.reset();
    temp.deleteFile();
    return ok;
}

//==============================================================================
juce::String Session::inputLabel (const juce::String& deviceName, int channelIndex)
{
    auto label = "Input " + juce::String (juce::jmax (0, channelIndex) + 1);
    auto raw = deviceName.trim();

    // Bare numbers and generic "Input n" names say nothing the socket number doesn't.
    auto generic = raw.isEmpty() || raw.containsOnly ("0123456789")
                    || (raw.startsWithIgnoreCase ("input ") && raw.substring (6).trim().containsOnly ("0123456789"));

    return generic ? label : label + " (" + raw + ")";
}

namespace
{
    juce::String labelOf (const te::InputDevice& d)
    {
        auto* wave = dynamic_cast<const te::WaveInputDevice*> (&d);

        if (wave == nullptr || wave->getChannels().getNumChannels() == 0)
            return d.getName();

        return Session::inputLabel (d.getName(), wave->getChannels()[0].indexInDevice);
    }
}

juce::StringArray Session::availableInputs() const
{
    juce::StringArray names;
    auto& dm = editPtr->engine.getDeviceManager();

    for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
        if (auto* d = dm.getWaveInDevice (i); d != nullptr && d->isEnabled())
            names.add (labelOf (*d));

    return names;
}

te::InputDeviceInstance* Session::inputNamed (const juce::String& name) const
{
    editPtr->getTransport().ensureContextAllocated();

    for (auto* in : editPtr->getAllInputDevices())
        if (in->getInputDevice().getDeviceType() == te::InputDevice::waveDevice
             && labelOf (in->getInputDevice()) == name)
            return in;

    return nullptr;
}

te::InputDeviceInstance* Session::inputFeeding (int trackIndex) const
{
    auto* t = track (trackIndex);

    if (t == nullptr)
        return nullptr;

    for (auto* in : editPtr->getAllInputDevices())
        if (in->getTargets().contains (t->itemID))
            return in;

    return nullptr;
}

void Session::setTrackInput (int trackIndex, const juce::String& inputName)
{
    auto* t = track (trackIndex);

    if (t == nullptr || isRecording())
        return;

    if (auto* current = inputFeeding (trackIndex))
    {
        if (labelOf (current->getInputDevice()) == inputName)
            return;

        current->setRecordingEnabled (t->itemID, false);
        [[maybe_unused]] auto r = current->removeTarget (t->itemID, &editPtr->getUndoManager());
    }

    if (inputName.isNotEmpty())
    {
        if (auto* in = inputNamed (inputName))
        {
            [[maybe_unused]] auto r = in->setTarget (t->itemID, false, &editPtr->getUndoManager());
            in->getInputDevice().setMonitorMode (liveMonitoringOn ? te::InputDevice::MonitorMode::automatic
                                                                  : te::InputDevice::MonitorMode::off);
        }
    }

    editPtr->dispatchPendingUpdatesSynchronously();
    updateDirectMonitor();
}

juce::String Session::trackInput (int trackIndex) const
{
    if (auto* in = inputFeeding (trackIndex))
        return labelOf (in->getInputDevice());

    return {};
}

int Session::deviceChannelFor (const juce::String& inputName) const
{
    for (auto* d : editPtr->engine.getDeviceManager().getWaveInputDevices())
        if (labelOf (*d) == inputName && d->getChannels().getNumChannels() > 0)
            return d->getChannels()[0].indexInDevice;

    return -1;
}

float Session::takeInputPeak (int trackIndex)
{
    auto name = trackInput (trackIndex);
    return name.isEmpty() ? 0.0f : inputPeaks.takePeak (deviceChannelFor (name));
}

void Session::setArmed (int trackIndex, bool armed)
{
    if (isRecording())
        return;

    if (auto* in = inputFeeding (trackIndex))
    {
        if (armed)
            for (auto target : in->getTargets())
                if (target != track (trackIndex)->itemID)
                    in->setRecordingEnabled (target, false);

        in->setRecordingEnabled (track (trackIndex)->itemID, armed);
        editPtr->dispatchPendingUpdatesSynchronously();
    }

    updateDirectMonitor();
}

bool Session::isArmed (int trackIndex) const
{
    if (auto* in = inputFeeding (trackIndex))
        return in->isRecordingEnabled (track (trackIndex)->itemID);

    return false;
}

bool Session::anyTrackArmed() const
{
    for (int i = 0; i < numTracks(); ++i)
        if (isArmed (i))
            return true;

    return false;
}

void Session::changeListenerCallback (juce::ChangeBroadcaster*)
{
    // Inputs are recreated when the interface changes; give them the same offset and monitoring.
    auto offset = recordingOffsetMs();

    for (auto* d : editPtr->engine.getDeviceManager().getWaveInputDevices())
    {
        if (std::abs (d->getRecordAdjustmentMs() - offset) > 0.001)
            d->setRecordAdjustmentMs (offset);

        // Monitoring is shared by every song: only the live one sets it.
        auto mode = liveMonitoringOn ? te::InputDevice::MonitorMode::automatic : te::InputDevice::MonitorMode::off;

        if (live && d->getMonitorMode() != mode && ! isRecording())
            d->setMonitorMode (mode);
    }

    updateDirectMonitor();
}

juce::BigInteger Session::directlyHeardInputs() const
{
    juce::BigInteger heard;

    if (! liveMonitoringOn)
        return heard;

    // A computer's own mic straight into its own speakers howls; armed tracks can still be heard there.
    auto& audio = editPtr->engine.getDeviceManager().deviceManager;

    if (audio.getCurrentAudioDevice() != nullptr && DirectMonitor::isBuiltInSpeaker (audio.getAudioDeviceSetup().outputDeviceName))
        return heard;

    // Inputs an armed track listens to are heard through that track (with its effects).
    juce::Array<te::InputDevice*> taken;

    for (auto* in : editPtr->getAllInputDevices())
        for (auto target : in->getTargets())
            if (in->isRecordingEnabled (target))
                taken.addIfNotAlreadyThere (&in->getInputDevice());

    for (auto* wave : editPtr->engine.getDeviceManager().getWaveInputDevices())
        if (wave->isEnabled() && ! taken.contains (wave))
            for (auto& c : wave->getChannels())
                if (c.indexInDevice >= 0)
                    heard.setBit (c.indexInDevice);

    return heard;
}

void Session::updateDirectMonitor()
{
    directMonitor.setHeardInputs (live ? directlyHeardInputs() : juce::BigInteger());
}

void Session::setLiveMonitoring (bool on)
{
    if (isRecording())
        return; // changing monitor mode makes Tracktion restart its transports, which ends the take

    liveMonitoringOn = on;

    if (! live)
        return;   // the inputs' monitoring belongs to the live song; this one's setting applies when it's live

    auto mode = on ? te::InputDevice::MonitorMode::automatic : te::InputDevice::MonitorMode::off;

    for (auto* d : editPtr->engine.getDeviceManager().getWaveInputDevices())
        d->setMonitorMode (mode);

    updateDirectMonitor();
}

void Session::toggleRecord()
{
    auto& transport = editPtr->getTransport();

    if (transport.isRecording())
    {
        stopTransport();
        return;
    }

    if (recordProblem().isNotEmpty() || (canStart && ! canStart()))
        return;

    clipsBeforeTake.clear();

    for (auto* t : te::getAudioTracks (*editPtr))
        for (auto* c : t->getClips())
            clipsBeforeTake.add (c->itemID);

    pauseLatentEffects(); // before recording starts, so the graph is settled first
    transport.record (false);

    // If Tracktion didn't start the take, nothing must stay paused.
    if (! isRecording())
    {
        restorePausedEffects();
        return;
    }

    recordingFiles.clear();
    filesThisTake.clear();
    startTimerHz (20);
}

juce::String Session::recordProblem() const
{
    if (! anyTrackArmed())
        return "Arm a track first: pick its input, then press its red R button.";

    if (looping() && loopRange().getLength() < te::TimeDuration::fromSeconds (2.0))
        return "To record in a loop, make the loop at least 2 seconds long.";

    if (auto free = projectFolder.audioDir().getBytesFreeOnVolume(); free < minimumFreeDiskBytes)
        return "Your disk is almost full (" + juce::String (free / (1024 * 1024)) + " MB left). Free some space before recording.";

    return {};
}

bool Session::isRecording() const
{
    return editPtr->getTransport().isRecording();
}

void Session::stopTransport()
{
    // Never discard: a take that was started is always kept.
    stopRequested = true;
    editPtr->getTransport().stop (false, false);
    stopRequested = false;
}

void Session::noteRecordingFiles()
{
    for (int i = 0; i < numTracks(); ++i)
    {
        auto* t = track (i);

        for (auto* in : editPtr->getEditInputDevices().getDevicesForTargetTrack (*t))
        {
            if (! in->isRecordingActive (t->itemID))
                continue;

            auto file = in->getRecordingFile (t->itemID);

            if (file == juce::File())
                continue;

            auto known = std::any_of (filesThisTake.begin(), filesThisTake.end(), [&] (auto& r) { return r.file == file; });

            if (! known)
                filesThisTake.push_back ({ file, i, in->getPunchInTime (t->itemID) });
        }
    }
}

int Session::keepUnreferencedRecordings (const std::vector<RecordedFile>& files)
{
    juce::Array<juce::File> used;

    for (auto* t : te::getAudioTracks (*editPtr))
    {
        for (auto* c : t->getClips())
        {
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                used.add (wc->getOriginalFile());

            for (auto take : c->state.getChildWithName (te::IDs::TAKES))
                used.add (te::SourceFileReference::findFileFromString (*editPtr, take[te::IDs::source].toString()));
        }
    }

    int added = 0;

    for (auto& r : files)
    {
        if (! r.file.existsAsFile() || used.contains (r.file) || track (r.trackIndex) == nullptr)
            continue;

        repairWavHeader (r.file);

        if (importAudio (r.trackIndex, r.file, te::TimePosition::fromSeconds (juce::jmax (0.0, r.start.inSeconds()))) != nullptr)
            ++added;
    }

    return added;
}

static bool sameContents (const juce::File& a, const juce::File& b)
{
    if (a == b)
        return true;

    if (a.getSize() != b.getSize() || a.getSize() <= 0)
        return false;

    juce::FileInputStream ia (a), ib (b);

    if (! ia.openedOk() || ! ib.openedOk())
        return false;

    juce::HeapBlock<char> ba (1 << 16), bb (1 << 16);

    for (;;)
    {
        auto na = ia.read (ba, 1 << 16);
        auto nb = ib.read (bb, 1 << 16);

        if (na != nb || std::memcmp (ba, bb, (size_t) na) != 0)
            return false;

        if (na == 0)
            return true;
    }
}

int Session::removeStackedDuplicates (bool deleteFiles)
{
    constexpr double tolerance = 0.001;
    auto near = [] (double x, double y) { return std::abs (x - y) < tolerance; };
    juce::Array<juce::File> removedFiles;
    int removed = 0;

    for (auto* t : te::getAudioTracks (*editPtr))
    {
        juce::Array<te::WaveAudioClip*> kept, copies;

        for (auto* c : t->getClips())
        {
            auto* wc = dynamic_cast<te::WaveAudioClip*> (c);

            if (wc == nullptr)
                continue;

            auto pos = wc->getPosition();
            auto file = wc->getOriginalFile();

            auto isCopy = std::any_of (kept.begin(), kept.end(), [&] (te::WaveAudioClip* k)
            {
                auto kp = k->getPosition();
                return near (kp.getStart().inSeconds(), pos.getStart().inSeconds())
                    && near (kp.getLength().inSeconds(), pos.getLength().inSeconds())
                    && near (kp.getOffset().inSeconds(), pos.getOffset().inSeconds())
                    && sameContents (k->getOriginalFile(), file);
            });

            if (! isCopy)
            {
                kept.add (wc);
                continue;
            }

            copies.add (wc);
        }

        for (auto* wc : copies)
        {
            removedFiles.addIfNotAlreadyThere (wc->getOriginalFile());
            wc->removeFromParent();
            ++removed;
        }
    }

    if (deleteFiles && ! removedFiles.isEmpty())
    {
        juce::Array<juce::File> used;

        for (auto* t : te::getAudioTracks (*editPtr))
            for (auto* c : t->getClips())
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    used.add (wc->getOriginalFile());

        for (auto& f : removedFiles)
            if (! used.contains (f) && f.isAChildOf (projectFolder.audioDir()))
                f.deleteFile();
    }

    return removed;
}

void Session::recordingStopped (te::SyncPoint, bool discardRecordings)
{
    noteRecordingFiles();

    // Tracktion can end a take on its own (e.g. when its device list changes); treat that as an interruption.
    if (! stopRequested && pendingInterruption.isEmpty())
        pendingInterruption = diagnoseInterruption();

    juce::ignoreUnused (discardRecordings);
    triggerAsyncUpdate(); // clips are added after this call returns
}

juce::String Session::diagnoseInterruption() const
{
    auto& dm = editPtr->engine.getDeviceManager();

    if (dm.deviceManager.getCurrentAudioDevice() == nullptr)
        return "Your audio interface stopped (it may have been unplugged or turned off).";

    for (int i = 0; i < numTracks(); ++i)
    {
        auto name = trackInput (i);

        if (name.isEmpty() || ! isArmed (i))
            continue;

        bool present = false;

        for (auto* d : dm.getWaveInputDevices())
            present = present || (labelOf (*d) == name && d->isEnabled());

        if (! present)
            return "The input \"" + name + "\" for track \"" + track (i)->getName() + "\" is no longer available.";
    }

    for (auto* d : dm.getWaveInputDevices())
        if (! d->isEnabled())
            return "The input \"" + labelOf (*d) + "\" was turned off.";

    return "The audio engine stopped unexpectedly.";
}

void Session::pauseLatentEffects()
{
    restorePausedEffects();   // anything still paused from a take that never ended properly comes back first

    if (! lowLatencyOn)
        return;

    // Tracktion delays everything, monitoring included, to match the slowest path in the song,
    // so every effect with lookahead sits out the take, wherever it is. Effects only know their
    // delay once prepared, so bring the graph up to date first.
    editPtr->getTransport().ensureContextAllocated (true);

    for (auto* p : te::getAllPlugins (*editPtr, false))
    {
        if (auto* fx = dynamic_cast<Effect*> (p); fx != nullptr && fx->getLatencySeconds() > 0.0)
        {
            fx->setPaused (true);   // not part of the song: no undo step, never saved
            pausedForRecording.add (p);
        }
        else if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p); ext != nullptr && ext->isEnabled() && ext->getLatencySeconds() > 0.0)
        {
            // Third-party plugins can't be paused from inside, so they are switched off and taken out
            // of the graph for the take. No undo step; the marker re-enables them if the song is
            // saved now (autosave) and opened after a crash.
            ext->state.setProperty (pausedForTakeId, true, nullptr);
            ext->state.setProperty (te::IDs::enabled, false, nullptr);
            pausedForRecording.add (p);
        }
    }

    if (! pausedForRecording.isEmpty())
        setBypassedPluginsOutOfGraph (true);

    // Rebuild the playback graph now, while stopped, so it knows those delays are gone.
    if (! pausedForRecording.isEmpty())
        editPtr->getTransport().ensureContextAllocated (true);
}

void Session::setBypassedPluginsOutOfGraph (bool on)
{
    if (auto* b = dynamic_cast<TracksmithBehaviour*> (&editPtr->engine.getEngineBehaviour()))
        b->removeBypassedPlugins = on;
}

void Session::restorePausedEffects()
{
    if (pausedForRecording.isEmpty())
        return;

    for (auto& p : pausedForRecording)
    {
        if (auto* fx = dynamic_cast<Effect*> (p.get()))
            fx->setPaused (false);
        else if (p->state.hasProperty (pausedForTakeId))
        {
            p->state.setProperty (te::IDs::enabled, true, nullptr);
            p->state.removeProperty (pausedForTakeId, nullptr);
            p->reset();   // no stale tail from before the take
        }
    }

    pausedForRecording.clear();
    setBypassedPluginsOutOfGraph (false);
    editPtr->restartPlayback();
}

juce::StringArray Session::pausedEffectNames() const
{
    juce::StringArray names;

    for (auto& p : pausedForRecording)
        names.add (p->getName());

    return names;
}

void Session::handleAsyncUpdate()
{
    if (! isRecording())
        restorePausedEffects();


    // If the engine couldn't turn a take into clips, put the file on its track rather than lose it.
    if (auto kept = keepUnreferencedRecordings (std::exchange (filesThisTake, {})); kept > 0 && onRecordingInterrupted)
    {
        auto note = juce::String (kept) + (kept == 1 ? " take" : " takes")
                    + " couldn't be split into loop passes, so " + (kept == 1 ? "it was" : "they were") + " kept whole on the track.";
        pendingInterruption = pendingInterruption.isEmpty() ? note : pendingInterruption + " " + note;
    }

    // Never keep the same take more than once in the same place: stacked copies just play it louder.
    if (! isRecording())
        removeStackedDuplicates (true);

    // Clipping happens before Tracksmith gets the audio, so the only fix is a lower input level next time.
    int clipped = 0;

    if (! isRecording())
    {
        for (auto* t : te::getAudioTracks (*editPtr))
            for (auto* c : t->getClips())
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c); wc != nullptr && ! clipsBeforeTake.contains (c->itemID))
                    clipped = std::max (clipped, countClippedMoments (wc->getOriginalFile()));

        clipsBeforeTake.clear();
    }

    if (clipped > 0 && onTakeClipped)
        onTakeClipped (clippingAdvice (clipped));

    if (onRecordingStopped)
        onRecordingStopped();

    if (auto reason = std::exchange (pendingInterruption, {}); reason.isNotEmpty() && onRecordingInterrupted)
        onRecordingInterrupted (reason + " Recording stopped, and everything recorded up to that moment was saved.");
}

void Session::stopRecordingBecause (const juce::String& reason)
{
    if (! isRecording())
        return;

    pendingInterruption = reason;
    stopTransport();
}

void Session::checkRecordingHealth()
{
    noteRecordingFiles();

    // 1. Every armed track's input must still exist and be enabled.
    auto& dm = editPtr->engine.getDeviceManager();

    for (int i = 0; i < numTracks(); ++i)
    {
        if (! isArmed (i))
            continue;

        auto name = trackInput (i);
        bool present = false;

        for (auto* d : dm.getWaveInputDevices())
            if (labelOf (*d) == name && d->isEnabled())
                present = true;

        if (! present)
        {
            stopRecordingBecause ("The input \"" + name + "\" for track \"" + track (i)->getName() + "\" is no longer available.");
            return;
        }
    }

    // 2. Enough room on the disk.
    auto freeBytes = projectFolder.audioDir().getBytesFreeOnVolume();

    if (freeBytes < minimumFreeDiskBytes)
    {
        stopRecordingBecause ("Your disk is almost full (" + juce::String (freeBytes / (1024 * 1024)) + " MB left). Free some space to keep recording.");
        return;
    }

    // 3. Takes must keep growing on disk while the transport is past the count-in.
    if (position() < editPtr->getTransport().getTimeWhenStarted())
        return;

    auto now = juce::Time::getMillisecondCounterHiRes() / 1000.0;

    for (auto* t : te::getAudioTracks (*editPtr))
    {
        for (auto* in : editPtr->getEditInputDevices().getDevicesForTargetTrack (*t))
        {
            if (! in->isRecordingActive (t->itemID))
                continue;

            auto file = in->getRecordingFile (t->itemID);
            auto key = file.getFullPathName();
            auto size = file.getSize();
            auto& progress = recordingFiles[key];

            if (progress.lastGrowth == 0.0 || size > progress.size)
            {
                progress = { size, now };
                continue;
            }

            if (now - progress.lastGrowth > 3.0 && ! punch())
            {
                stopRecordingBecause ("Tracksmith couldn't write the recording for \"" + t->getName() + "\" to disk.");
                return;
            }
        }
    }
}

void Session::DeviceStopGuard::audioDeviceStopped()
{
    if (! session.isRecording())
        return;

    static const juce::String reason ("Your audio interface stopped (it may have been unplugged or turned off).");

    // On the message thread (the usual case) this runs before Tracktion's own teardown and keeps the take.
    // From another thread it can only report afterwards.
    if (juce::MessageManager::getInstance()->isThisTheMessageThread())
        session.stopRecordingBecause (reason);
    else
        juce::MessageManager::callAsync ([s = &session, alive = std::weak_ptr<bool> (session.alive)]
        {
            if (alive.lock() != nullptr)
                s->stopRecordingBecause (reason);
        });
}

//==============================================================================
bool Session::save()
{
    if (! te::EditFileOperations (*editPtr).writeToFile (projectFolder.editFile(), false))
        return false;

    editPtr->resetChangedStatus();
    dirty = false;
    return true;
}

bool Session::hasUnsavedChanges() const
{
    return dirty;
}
}
