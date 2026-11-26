#include "Session.h"

namespace ts
{
namespace
{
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

    auto edit = makeEdit (engine, state, file);

    if (edit == nullptr)
        return {};

    edit->resetChangedStatus();

    return std::unique_ptr<Session> (new Session (folder, std::move (edit)));
}

Session::Session (const ProjectFolder& f, std::unique_ptr<te::Edit> e)
    : projectFolder (f), editPtr (std::move (e))
{
}

Session::~Session() = default;

//==============================================================================
int Session::numTracks() const
{
    return te::getAudioTracks (*editPtr).size();
}

te::AudioTrack* Session::track (int index) const
{
    return te::getAudioTracks (*editPtr)[index];
}

te::AudioTrack* Session::addTrack (const juce::String& name)
{
    auto t = editPtr->insertNewAudioTrack (te::TrackInsertPoint::getEndOfTracks (*editPtr), nullptr, true);

    if (t != nullptr)
        t->setName (name);

    return t.get();
}

te::WaveAudioClip* Session::importAudio (int trackIndex, const juce::File& source, te::TimePosition start)
{
    auto* t = track (trackIndex);

    if (t == nullptr || ! source.existsAsFile())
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
void Session::play()             { editPtr->getTransport().play (false); }
void Session::stop()             { editPtr->getTransport().stop (false, false); }
void Session::togglePlay()       { if (isPlaying()) stop(); else play(); }
bool Session::isPlaying() const  { return editPtr->getTransport().isPlaying(); }

te::TimePosition Session::position() const
{
    return editPtr->getTransport().getPosition();
}

void Session::setPosition (te::TimePosition t)
{
    editPtr->getTransport().setPosition (t);
}

te::TimeDuration Session::length() const
{
    return editPtr->getLength();
}

bool Session::renderTo (const juce::File& wavFile, double sampleRate)
{
    auto end = length();

    if (end <= te::TimeDuration())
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

//==============================================================================
bool Session::save()
{
    if (! te::EditFileOperations (*editPtr).writeToFile (projectFolder.editFile(), false))
        return false;

    editPtr->resetChangedStatus();
    return true;
}

bool Session::hasUnsavedChanges() const
{
    return editPtr->hasChangedSinceSaved();
}
}
