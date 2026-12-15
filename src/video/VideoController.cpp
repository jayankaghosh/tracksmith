#include "VideoController.h"
#include "Proxy.h"
#include "core/ThreadPriority.h"

namespace ts
{
namespace
{
    enum Stage { proxyStage, faceStage, syncStage, cameraStage };
    const juce::String refusedNote = "Another song is recording. Stop it there first.";
}

VideoController::VideoController (te::Engine& e, ActiveSong& a, const juce::File& lib)
    : engine (e), activeSong (a), library (lib)
{
}

VideoController::~VideoController()
{
    close();
}

//==============================================================================
juce::Result VideoController::importVideo (const juce::File& video, const juce::File& song)
{
    juce::String error;
    auto info = probeVideo (video, error);

    if (! info)
        return juce::Result::fail (error.isNotEmpty() ? error : "Tracksmith can't read " + video.getFileName() + ".");

    if (info->width <= 0 || info->fps <= 0)
        return juce::Result::fail ("There's no picture in " + video.getFileName() + ".");

    close();
    proj = {};
    proj.video = video;
    proj.song = song.existsAsFile() ? song : juce::File();
    proj.info = *info;
    proj.orientation = info->width >= info->height ? Orientation::landscape : Orientation::portrait;
    proj.format = formatsFor (proj.orientation, proj.info).front().id;
    proj.folder = newProjectFolder (video.getFileNameWithoutExtension(), library);

    if (auto r = saveProject (proj); r.failed())
        return r;

    return start();
}

juce::Result VideoController::open (const juce::File& folder)
{
    auto loaded = loadProject (folder);

    if (! loaded)
        return juce::Result::fail ("Tracksmith can't open the video project in " + folder.getFullPathName() + ".");

    close();
    proj = *loaded;
    return start();
}

juce::Result VideoController::start()
{
    ProjectFolder sound;
    auto root = proj.folder.getChildFile (juce::String ("Sound") + ProjectFolder::folderExtension);

    if (auto r = root.isDirectory() ? ProjectFolder::open (root, sound) : ProjectFolder::create (proj.folder, "Sound", sound); r.failed())
        return r;

    session = Session::open (engine, sound);

    if (session == nullptr)
        return juce::Result::fail ("Tracksmith couldn't open the sound of this video.");

    if (session->numTracks() == 0)
        session->addTrack ("Song");

    session->canStart = [this]
    {
        if (session != nullptr && activeSong.requestStart (*session))
        {
            if (note == refusedNote)
                note = {};

            return true;
        }

        note = refusedNote;
        sendChangeMessage();
        return false;
    };
    activeSong.focus (*session);

    if (auto found = loadFaces (facesFile()))
        faces = std::move (*found);

    refollow();

    if (songClip() == nullptr)
        addSound();

    // A moved or deleted source keeps the project usable from its preview copy; only export needs it.
    auto missing = ! proj.video.existsAsFile();

    if (missing)
        note = "Tracksmith can't find " + proj.video.getFileName() + ". Put it back to export.";

    if (proxyFile().existsAsFile() ? faces.empty() && FaceFinder::available() : ! missing)
        startHeavyJob();

    startTimerHz (20);
    sendChangeMessage();
    return juce::Result::ok();
}

void VideoController::close()
{
    stopTimer();
    finish (heavy);
    finish (light);

    if (session != nullptr)
    {
        session->stop();
        save();
        activeSong.forget (*session);
    }

    session = nullptr;
    faces.clear();
    path = {};
    note = {};
    saveAt = 0;
}

//==============================================================================
std::unique_ptr<VideoController::Job> VideoController::run (int stage, std::function<void (Job&)> work)
{
    auto job = std::make_unique<Job>();
    job->stage = stage;
    auto* j = job.get();

    job->thread = std::thread ([j, work = std::move (work)]
    {
        runBelowAudio();

        try { work (*j); }
        catch (...) { j->result = juce::Result::fail ("Something went wrong."); }

        j->done = true;
    });

    return job;
}

void VideoController::finish (std::unique_ptr<Job>& job)
{
    if (job == nullptr)
        return;

    job->stop = true;   // every job checks it between frames or reads, and kills its ffmpeg
    job->thread.join();
    job = nullptr;
}

void VideoController::startHeavyJob()
{
    finish (heavy);
    heavy = run (proxyFile().existsAsFile() ? faceStage : proxyStage,
                 [video = proj.video, info = proj.info, proxy = proxyFile(), cache = facesFile()] (Job& j)
    {
        auto keepGoing = [&j] (float p) { j.progress = p; return ! j.stop.load(); };

        if (! proxy.existsAsFile())
        {
            j.result = makeProxy (video, info, proxy, keepGoing);

            if (j.stop)
                return;
        }

        if (! FaceFinder::available())
            return;

        j.progress = 0;
        j.stage = faceStage;
        // The preview copy is smaller, upright and in ordinary colour: quicker to read than the original.
        j.faces = findFacesInVideo (proxy.existsAsFile() ? proxy : video, info, keepGoing);

        if (j.faces)
            saveFaces (cache, *j.faces);
    });
}

juce::File VideoController::cameraWav() const
{
    // In the sound's Audio folder already, so importAudio uses it where it is.
    return proj.folder.getChildFile (juce::String ("Sound") + ProjectFolder::folderExtension)
               .getChildFile (ProjectFolder::audioDirName).getChildFile ("camera.wav");
}

void VideoController::addSound()
{
    finish (light);

    if (proj.song != juce::File())
    {
        if (session->importAudio (0, proj.song, {}) == nullptr)
        {
            note = "Tracksmith can't read " + proj.song.getFileName() + ".";
            return;
        }

        placeSong();
        syncAgain();
        return;
    }

    if (cameraWav().existsAsFile())
    {
        session->importAudio (0, cameraWav(), {});
        placeSong();
        return;
    }

    if (! proj.info.hasAudio || ! proj.video.existsAsFile())
        return;

    light = run (cameraStage, [video = proj.video, wav = cameraWav(), partial = proj.folder.getChildFile ("camera.partial.wav")] (Job& j)
    {
        FfmpegJob ffmpeg;

        // Progress lines keep output coming, so a stop is noticed while it works.
        if (! ffmpeg.start ({ "-v", "error", "-nostats", "-progress", "pipe:1", "-y", "-i", video.getFullPathName(),
                              "-vn", "-ac", "2", "-ar", "48000", "-c:a", "pcm_s16le", partial.getFullPathName() }, false))
        {
            j.result = juce::Result::fail ("Tracksmith couldn't read the camera's sound.");
            return;
        }

        char buffer[512];

        while (ffmpeg.readSome (buffer, sizeof (buffer)) > 0)
            if (j.stop)
            {
                ffmpeg.kill();
                break;
            }

        if (! j.stop && ffmpeg.finishedOk() && partial.moveFileTo (wav))
            return;

        partial.deleteFile();

        if (! j.stop)
            j.result = juce::Result::fail ("Tracksmith couldn't read the camera's sound.");
    });
}

void VideoController::heavyDone (Job& j)
{
    if (j.result.failed())
        note = j.result.getErrorMessage();
    else if (! FaceFinder::available())
        note = TS_HAVE_ONNXRUNTIME ? "Face follow needs the face finder: open Setup and install Video tools"
                                   : "Face follow needs the vocal remover's runtime";

    if (j.faces)
    {
        faces = std::move (*j.faces);
        refollow();
    }
}

void VideoController::lightDone (Job& j)
{
    if (j.result.failed())
    {
        note = j.result.getErrorMessage();
        return;
    }

    if (j.stage == cameraStage)
    {
        if (session->importAudio (0, cameraWav(), {}) != nullptr)
            placeSong();
        return;
    }

    if (j.sync)
    {
        proj.songOffset = j.sync->offset;
        note = {};
        placeSong();
        changed();
    }
    else
    {
        note = "Couldn't match the song to the camera's sound, so it starts with the video.";
    }
}

void VideoController::timerCallback()
{
    for (auto* job : { &heavy, &light })
        if (*job != nullptr && (*job)->done)
        {
            auto done = std::move (*job);
            done->thread.join();
            &heavy == job ? heavyDone (*done) : lightDone (*done);
            sendChangeMessage();
        }

    if (busy())
        sendChangeMessage();   // progress

    if (saveAt > 0 && juce::Time::getMillisecondCounterHiRes() >= saveAt)
        save();

    // The song plays to the end of the trimmed video and stops there.
    if (session != nullptr && session->isPlaying() && position() >= trimEnd())
        pause();
}

juce::String VideoController::status() const
{
    if (light != nullptr)
        return light->stage == syncStage ? "Lining up your song..." : "Getting the camera's sound...";

    if (heavy != nullptr)
        return juce::String (heavy->stage == proxyStage ? "Getting the preview ready... " : "Finding your face... ")
             + juce::String (juce::roundToInt (heavy->progress * 100)) + "%";

    return note;
}

//==============================================================================
te::WaveAudioClip* VideoController::songClip() const
{
    auto* t = session != nullptr && session->numTracks() > 0 ? session->track (0) : nullptr;
    return t != nullptr && ! t->getClips().isEmpty() ? dynamic_cast<te::WaveAudioClip*> (t->getClips()[0]) : nullptr;
}

void VideoController::placeSong()
{
    auto* clip = songClip();

    if (clip == nullptr)
        return;

    // Song time 0 plays at video time `offset` (the camera's own sound at 0); video time is timeline time.
    auto offset = proj.song == juce::File() ? 0.0 : proj.songOffset;
    auto length = clip->getSourceLength().inSeconds();
    auto start = juce::jmax (0.0, offset);
    auto cut = juce::jmin (start - offset, juce::jmax (0.0, length - 0.01));
    clip->setPosition ({ { te::TimePosition::fromSeconds (start), te::TimePosition::fromSeconds (start + length - cut) },
                         te::TimeDuration::fromSeconds (cut) });

    session->trimClipStart (*clip, te::TimePosition::fromSeconds (proj.trimStart));
    session->trimClipEnd (*clip, te::TimePosition::fromSeconds (trimEnd()));
    auto [in, out] = proj.effectiveFades();
    session->setClipFades (*clip, te::TimeDuration::fromSeconds (in), te::TimeDuration::fromSeconds (out));
}

void VideoController::refollow()
{
    // Before the face pass (or where faces can't be found): one frame with no face, a centred path.
    path = followFace (faces.empty() ? std::vector<std::vector<Face>> (1) : faces, proj.face,
                       proj.info.fps, proj.info.width, proj.info.height);
}

void VideoController::changed()
{
    saveAt = juce::Time::getMillisecondCounterHiRes() + 1000;
    sendChangeMessage();
}

void VideoController::save()
{
    saveAt = 0;

    if (session == nullptr)
        return;

    if (auto r = saveProject (proj); r.failed())
        note = r.getErrorMessage();

    session->save();
}

//==============================================================================
void VideoController::setSong (const juce::File& song)
{
    if (session == nullptr)
        return;

    finish (light);

    if (auto* clip = songClip())
        session->deleteClip (clip);

    proj.song = song.existsAsFile() ? song : juce::File();
    proj.songOffset = 0;
    addSound();
    changed();
}

void VideoController::setSongOffset (double seconds)
{
    if (light != nullptr && light->stage == syncStage)
        finish (light);   // the user's nudge wins over a sync still running

    proj.songOffset = seconds;
    placeSong();
    changed();
}

void VideoController::syncAgain()
{
    if (session == nullptr || proj.song == juce::File())
        return;

    finish (light);
    light = run (syncStage, [video = proj.video, song = proj.song] (Job& j)
    {
        j.sync = syncSongToVideo (video, song, [&j] { return j.stop.load(); });
    });
}

void VideoController::setTrim (double start, double end)
{
    auto duration = proj.info.duration;
    proj.trimStart = juce::jlimit (0.0, juce::jmax (0.0, duration - 0.1), start);
    proj.trimEnd = end < 0 ? -1.0 : juce::jlimit (proj.trimStart + 0.1, duration, end);
    placeSong();
    changed();
}

void VideoController::setFades (double in, double out)
{
    proj.fadeIn = juce::jmax (0.0, in);
    proj.fadeOut = juce::jmax (0.0, out);
    placeSong();
    changed();
}

void VideoController::setOrientation (Orientation o)
{
    if (proj.orientation == o)
        return;

    proj.orientation = o;
    setFormat (formatsFor (o, proj.info).front().id);
}

void VideoController::setFormat (const juce::String& id)
{
    if (id == proj.format)
        return;

    proj.format = id;
    proj.format = proj.outputFormat().id;   // one this orientation offers
    proj.framing = 0;                       // every format starts at 1.0x
    changed();
}

void VideoController::setFraming (float framing)
{
    proj.framing = juce::jlimit (0.0f, 1.0f, framing);
    changed();
}

void VideoController::markFace (double time, float x, float y)
{
    proj.face = { time, x, y };
    refollow();   // the faces found stay: only who is followed changes
    changed();
}

void VideoController::setLook (const LookSettings& look)
{
    proj.look = look;
    changed();
}

CropRect VideoController::cropAt (double videoSeconds) const
{
    return projectCrop (proj, path, (int) std::lround (videoSeconds * proj.info.fps));
}

//==============================================================================
void VideoController::play()
{
    if (session == nullptr)
        return;

    if (position() < proj.trimStart || position() >= trimEnd() - 0.01)
        seek (proj.trimStart);

    session->play();
}

void VideoController::pause()
{
    if (session != nullptr)
        session->stop();
}

void VideoController::seek (double videoSeconds)
{
    if (session != nullptr)
        session->setPosition (te::TimePosition::fromSeconds (videoSeconds));
}

bool VideoController::isPlaying() const
{
    return session != nullptr && session->isPlaying();
}

double VideoController::position() const
{
    return session != nullptr ? session->position().inSeconds() : 0.0;
}

void VideoController::windowActivated()
{
    if (session != nullptr)
        activeSong.focus (*session);
}
}
