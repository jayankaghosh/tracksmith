#include "AudioEngine.h"
#include "AudioRoutes.h"

namespace ts::mobile
{
std::unique_ptr<LiveChain> LiveChain::build (const Chain& chain, double rate, int maxBlock)
{
    auto live = std::make_unique<LiveChain>();

    for (auto& spec : chain)
    {
        auto* info = effects::find (spec.effectId);

        if (info == nullptr || ! info->create)
            continue;

        Step step;
        step.processor = info->create();
        step.processor->prepare (rate, juce::jmax (1, maxBlock), 2);
        step.numValues = (int) info->params.size();
        step.values.reset (new std::atomic<float>[(size_t) juce::jmax (1, step.numValues)]);
        step.block.resize ((size_t) juce::jmax (1, step.numValues));

        for (int i = 0; i < step.numValues; ++i)
            step.values[(size_t) i].store (i < (int) spec.values.size() ? spec.values[(size_t) i] : info->params[(size_t) i].def);

        step.bypassed = spec.bypassed;
        step.latency = (int) std::lround (step.processor->latencySeconds() * rate);

        if (! step.bypassed)
            live->latency += step.latency;

        live->steps.push_back (std::move (step));
    }

    return live;
}

void LiveChain::process (juce::AudioBuffer<float>& buffer, int numSamples, double rate, bool liveOnly) noexcept
{
    ProcessContext context;
    context.sampleRate = rate;

    for (auto& step : steps)
    {
        if (step.bypassed || (liveOnly && step.latency > 0))
            continue;

        for (int i = 0; i < step.numValues; ++i)
            step.block[(size_t) i] = step.values[(size_t) i].load (std::memory_order_relaxed);

        step.processor->process (buffer, 0, numSamples, step.block.data(), context);
    }
}

//==============================================================================
AudioEngine::AudioEngine()
{
    readThread.startThread (juce::Thread::Priority::high);
    writeThread.startThread (juce::Thread::Priority::high);
}

AudioEngine::~AudioEngine()
{
    stopRecording();
    close();
    unload();
    readThread.stopThread (2000);
    writeThread.stopThread (4000);
}

juce::String AudioEngine::open()
{
    if (device != nullptr)
        return {};

    rescan();
    devices.setCurrentAudioDeviceType ("Android Oboe", true);
    auto error = devices.initialise (1, 2, nullptr, false);

    if (error.isNotEmpty())
        return error;

    connections = routes::connectedSignature();

    // A device picked earlier that has gone since: back to automatic.
    if (auto* type = devices.getCurrentDeviceTypeObject())
    {
        if (! type->getDeviceNames (false).contains (wantedOutput))
            wantedOutput = {};

        if (! type->getDeviceNames (true).contains (wantedInput))
            wantedInput = {};
    }

    // A Bluetooth mic records only once the phone's call mode is on, so that comes before its stream opens.
    auto in = routes::parse (wantedInput), out = routes::parse (wantedOutput);
    auto call = routes::needsCallMode (in.type, true) ? in.type : routes::needsCallMode (out.type, false) ? out.type : 0;

    if (call != callDevice)
    {
        routes::setCallDevice (call);
        callDevice = call;
    }

    if (wantedOutput.isNotEmpty() || wantedInput.isNotEmpty())
    {
        auto setup = devices.getAudioDeviceSetup();

        if (wantedOutput.isNotEmpty())
            setup.outputDeviceName = wantedOutput;

        if (wantedInput.isNotEmpty())
            setup.inputDeviceName = wantedInput;

        setup.useDefaultInputChannels = setup.useDefaultOutputChannels = true;

        if (error = devices.setAudioDeviceSetup (setup, true); error.isNotEmpty())
            return error;
    }

    // Latency first: the smallest buffer the phone offers (the timer steps it up if it glitches).
    if (auto* d = devices.getCurrentAudioDevice())
    {
        auto sizes = d->getAvailableBufferSizes();

        if (! sizes.isEmpty() && sizes[0] != d->getCurrentBufferSizeSamples())
        {
            auto setup = devices.getAudioDeviceSetup();
            setup.bufferSize = sizes[0];
            devices.setAudioDeviceSetup (setup, true);
        }
    }

    devices.addAudioCallback (this);
    startTimer (2000);
    return device != nullptr ? juce::String() : juce::String ("The audio device didn't start.");
}

void AudioEngine::close()
{
    stopTimer();
    devices.removeAudioCallback (this);
    devices.closeAudioDevice();
    device = nullptr;

    // Never leave the phone in call mode behind the app.
    if (callDevice != 0)
    {
        routes::setCallDevice (0);
        callDevice = 0;
    }
}

void AudioEngine::rescan()
{
    // JUCE reads Oboe's device list once, when it's made: a fresh one sees what's connected now.
    for (auto* type : devices.getAvailableDeviceTypes())
    {
        if (type->getTypeName() == "Android Oboe")
        {
            devices.removeAudioDeviceType (type);
            break;
        }
    }

    devices.addAudioDeviceType (std::unique_ptr<juce::AudioIODeviceType> (juce::AudioIODeviceType::createAudioIODeviceType_Oboe()));
}

std::vector<AudioEngine::Choice> AudioEngine::choices (bool inputs)
{
    std::vector<Choice> list { { {}, "Automatic" } };

    // An open device's list is fresh (it reopens when anything changes); a closed one's may be old.
    if (device == nullptr)
        rescan();

    for (auto* type : devices.getAvailableDeviceTypes())
    {
        if (type->getTypeName() != "Android Oboe")
            continue;

        for (auto& name : type->getDeviceNames (inputs))
        {
            auto parsed = routes::parse (name);
            auto label = routes::label (parsed);

            // A phone lists several built-in mics under one name: one entry is enough.
            if (parsed.type != 0 && std::none_of (list.begin(), list.end(), [&] (const Choice& c) { return c.label == label; }))
                list.push_back ({ name, label });
        }
    }

    return list;
}

void AudioEngine::choose (const juce::String& output, const juce::String& input)
{
    wantedOutput = output;
    wantedInput = input;

    if (recording.load())
        reopenPending = true;
    else
        reopen();
}

void AudioEngine::reopen()
{
    reopenPending = false;

    if (device == nullptr)
        return;   // open() uses the choice when the device next opens

    close();
    open();
}

void AudioEngine::checkConnections()
{
    auto now = routes::connectedSignature();
    auto changed = now != connections;
    connections = now;

    if (! changed && ! reopenPending)
        return;

    if (recording.load())
    {
        // Never break a take: automatic keeps going where Android moves the sound, and a picked device
        // that's gone ends the take, kept. The new devices are taken up once it's over.
        for (auto& [name, asInput] : { std::pair { wantedOutput, false }, std::pair { wantedInput, true } })
        {
            if (name.isNotEmpty() && ! routes::isConnected (routes::parse (name), asInput))
            {
                stopByItself (routes::label (routes::parse (name)) + " was disconnected, so the take was saved.");
                break;
            }
        }

        reopenPending = true;
        return;
    }

    reopen();

    if (onDevicesChanged)
        onDevicesChanged();
}

juce::String AudioEngine::describe() const
{
    if (device == nullptr)
        return "Audio off";

    auto r = device->getCurrentSampleRate();
    auto block = device->getCurrentBufferSizeSamples();
    auto roundTrip = device->getInputLatencyInSamples() + device->getOutputLatencyInSamples();

    return juce::String (r / 1000.0, 1) + " kHz · " + juce::String (block) + " samples ("
         + juce::String (1000.0 * block / r, 1) + " ms) · round trip " + juce::String (juce::roundToInt (1000.0 * roundTrip / r)) + " ms";
}

//==============================================================================
std::unique_ptr<AudioEngine::Source> AudioEngine::makeSource (const juce::File& f, double startSeconds)
{
    juce::WavAudioFormat wav;
    auto stream = f.createInputStream();

    if (stream == nullptr)
        return {};

    auto* reader = wav.createReaderFor (stream.release(), true);

    if (reader == nullptr)
        return {};

    auto s = std::make_unique<Source>();
    s->reader = std::make_unique<juce::BufferingAudioReader> (reader, readThread, (int) (reader->sampleRate * 6));
    s->reader->setReadTimeout (0);   // the audio thread never waits for the disk: unread audio plays as silence
    s->start = (juce::int64) std::llround (startSeconds * rate.load());
    return s;
}

void AudioEngine::load (const Song& song)
{
    stopRecording();
    pause();

    // shortcut: a song made at another rate (another phone) asks the device for that rate, which
    // Oboe resamples when the phone can't run it natively, rather than converting the files.
    if (device != nullptr && std::abs (device->getCurrentSampleRate() - song.sampleRate) > 1.0)
    {
        auto setup = devices.getAudioDeviceSetup();
        setup.sampleRate = song.sampleRate;
        devices.setAudioDeviceSetup (setup, true);
    }

    std::unique_ptr<Source> newMusic, newOriginal;
    std::vector<std::unique_ptr<Source>> newTracks;

    if (song.hasBacking())
        newMusic = makeSource (song.backingFile(), 0.0);

    if (song.vocalsFile().existsAsFile())
        newOriginal = makeSource (song.vocalsFile(), 0.0);

    for (auto& tr : song.tracks)
    {
        auto s = makeSource (song.fileOf (tr), tr.start);

        if (s == nullptr)
            s = std::make_unique<Source>();   // keeps indices in step with the song

        s->gain = gainOf (tr.volumeDb);
        s->on = tr.on;
        s->chain = LiveChain::build (tr.chain, rate.load(), juce::jmax (maxBlock, 4096));
        newTracks.push_back (std::move (s));
    }

    auto newVoice = LiveChain::build (song.voiceChain, rate.load(), juce::jmax (maxBlock, 4096));

    {
        const juce::ScopedLock sl (sourcesLock);
        std::swap (music, newMusic);
        std::swap (original, newOriginal);
        std::swap (tracks, newTracks);
        std::swap (voiceChain, newVoice);
        lengthSamples = (juce::int64) std::llround (song.lengthSeconds * rate.load());
        playhead = 0;
        endReached = false;
    }

    setMusicDb (song.musicDb);
    setOriginalDb (song.originalDb);
    setVoiceDb (song.voiceDb);
    setClick (song.click && song.kind == Song::Kind::studio, song.bpm);
}

void AudioEngine::unload()
{
    stopRecording();
    pause();
    const juce::ScopedLock sl (sourcesLock);
    music.reset();
    original.reset();
    tracks.clear();
}

void AudioEngine::play()
{
    if (lengthSamples.load() > 0 && playhead.load() >= lengthSamples.load())
        playhead = 0;

    endReached = false;
    playing = true;
}

void AudioEngine::pause()
{
    playing = false;
}

void AudioEngine::seek (double seconds)
{
    if (! recording.load())
        playhead = juce::jlimit ((juce::int64) 0, juce::jmax ((juce::int64) 0, lengthSamples.load()),
                                 (juce::int64) std::llround (seconds * rate.load()));
}

void AudioEngine::swapChain (std::unique_ptr<LiveChain>& slot, std::unique_ptr<LiveChain> fresh)
{
    {
        const juce::ScopedLock sl (sourcesLock);
        std::swap (slot, fresh);
    }
    // the old chain is freed here, on the message thread
}

void AudioEngine::setVoiceChain (const Chain& chain)
{
    swapChain (voiceChain, LiveChain::build (chain, rate.load(), juce::jmax (maxBlock, 4096)));
}

void AudioEngine::setTrack (int index, bool on, float db)
{
    if (juce::isPositiveAndBelow (index, (int) tracks.size()))
    {
        tracks[(size_t) index]->on = on;
        tracks[(size_t) index]->gain = gainOf (db);
    }
}

void AudioEngine::setTrackChain (int index, const Chain& chain)
{
    if (juce::isPositiveAndBelow (index, (int) tracks.size()))
    {
        swapChain (tracks[(size_t) index]->chain, LiveChain::build (chain, rate.load(), juce::jmax (maxBlock, 4096)));
    }
}

void AudioEngine::setValue (int track, int step, int param, float value)
{
    LiveChain* chain = track < 0 ? voiceChain.get()
                     : juce::isPositiveAndBelow (track, (int) tracks.size()) ? tracks[(size_t) track]->chain.get() : nullptr;

    if (chain != nullptr && juce::isPositiveAndBelow (step, (int) chain->steps.size())
        && juce::isPositiveAndBelow (param, chain->steps[(size_t) step].numValues))
        chain->steps[(size_t) step].values[(size_t) param].store (value);
}

//==============================================================================
bool AudioEngine::startRecording (const juce::File& file, juce::String& error)
{
    if (device == nullptr)
    {
        error = "The microphone isn't open.";
        return false;
    }

    stopRecording();
    file.getParentDirectory().createDirectory();
    file.deleteFile();

    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());
    juce::WavAudioFormat wav;
    auto w = stream == nullptr ? nullptr
           : wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (rate.load())
                                                                         .withNumChannels (1).withBitsPerSample (24));

    if (w == nullptr)
    {
        error = "The take couldn't be created (is the phone's storage full?).";
        return false;
    }

    // Ten seconds of room between the audio thread and the disk.
    auto threaded = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (w.release(), writeThread, (int) (rate.load() * 10));

    // What the singer hears left the speaker one output latency ago and their voice reaches us one
    // input latency late: the take is placed that much earlier, so it sits where it was sung.
    latencyCompensation = device->getInputLatencyInSamples() + device->getOutputLatencyInSamples();

    {
        const juce::ScopedLock sl (writerLock);
        writer = std::move (threaded);
        takeFile = file;
        recordStart = -1;
        recordedSamples = 0;
        writeFailed = false;
    }

    endReached = false;
    recording = true;
    armPending = true;
    playing = true;
    return true;
}

std::optional<AudioEngine::Recorded> AudioEngine::stopRecording()
{
    if (! recording.exchange (false))
        return {};

    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> finished;
    Recorded r;

    {
        const juce::ScopedLock sl (writerLock);
        std::swap (finished, writer);
        r.file = takeFile;
        r.start = (double) (recordStart.load() - latencyCompensation) / rate.load();
        r.seconds = (double) recordedSamples.load() / rate.load();
    }

    finished.reset();   // flushes what's left and writes the WAV header
    playing = false;

    if (r.seconds <= 0.0)
    {
        r.file.deleteFile();
        return {};
    }

    return r;
}

void AudioEngine::stopByItself (const juce::String& reason)
{
    juce::MessageManager::callAsync ([this, reason]
    {
        if (onStoppedByItself)
            onStoppedByItself (reason);
    });
}

//==============================================================================
void AudioEngine::audioDeviceAboutToStart (juce::AudioIODevice* d)
{
    device = d;
    rate = d->getCurrentSampleRate();
    maxBlock = juce::jmax (d->getCurrentBufferSizeSamples(), 4096);
    scratch.setSize (2, maxBlock);
    voice.setSize (2, maxBlock);
    lastXruns = d->getXRunCount();
}

void AudioEngine::audioDeviceStopped()
{
    if (recording.load())
        stopByItself ("The audio device stopped, so the take was saved.");
}

void AudioEngine::audioDeviceError (const juce::String& message)
{
    if (recording.load())
        stopByItself ("The audio device had a problem (" + message + "), so the take was saved.");
}

void AudioEngine::audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut,
                                                    int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    for (int ch = 0; ch < numOut; ++ch)
        if (out[ch] != nullptr)
            juce::FloatVectorOperations::clear (out[ch], numSamples);

    if (numOut < 1 || numSamples > maxBlock)
        return;

    auto* outL = out[0];
    auto* outR = numOut > 1 && out[1] != nullptr ? out[1] : nullptr;
    const float* mic = numIn > 0 ? in[0] : nullptr;
    const auto r = rate.load();

    if (mic != nullptr)
    {
        auto peak = juce::FloatVectorOperations::findMaximum (mic, numSamples);
        peak = juce::jmax (peak, -juce::FloatVectorOperations::findMinimum (mic, numSamples));

        if (peak > inputPeak.load (std::memory_order_relaxed))
            inputPeak.store (peak, std::memory_order_relaxed);
    }

    // The take: the dry mic, straight to the writer's FIFO.
    if (recording.load() && mic != nullptr)
    {
        const juce::ScopedTryLock tl (writerLock);

        if (tl.isLocked() && writer != nullptr)
        {
            if (armPending.exchange (false))
                recordStart = playhead.load();

            if (writer->write (&mic, numSamples))
                recordedSamples += numSamples;
            else if (! writeFailed.exchange (true))
                stopByItself ("The phone couldn't save the take fast enough, so it was stopped and kept up to here.");
        }
    }

    const juce::ScopedTryLock sources (sourcesLock);

    if (! sources.isLocked())
        return;   // a song is being loaded or a chain swapped: one quiet block

    auto pos = playhead.load();
    const bool isPlaying = playing.load();

    auto addSource = [&] (Source* s, float gain, bool mono)
    {
        if (s == nullptr || s->reader == nullptr || ! s->on.load() || gain <= 0.0f)
            return;

        auto latency = s->chain != nullptr ? s->chain->latency : 0;
        auto readPos = pos - s->start + latency;   // read ahead by the chain's delay, so it lands in time

        if (readPos + numSamples <= 0 || readPos >= s->reader->lengthInSamples + latency)
            return;

        scratch.clear (0, numSamples);
        s->reader->read (&scratch, 0, numSamples, readPos, true, true);

        if (mono)
            scratch.copyFrom (1, 0, scratch, 0, 0, numSamples);

        if (s->chain != nullptr)
            s->chain->process (scratch, numSamples, r, false);

        juce::FloatVectorOperations::addWithMultiply (outL, scratch.getReadPointer (0), gain, numSamples);

        if (outR != nullptr)
            juce::FloatVectorOperations::addWithMultiply (outR, scratch.getReadPointer (1), gain, numSamples);
    };

    if (isPlaying)
    {
        addSource (music.get(), musicGain.load(), false);
        addSource (original.get(), originalGain.load(), false);

        for (auto& t : tracks)
            addSource (t.get(), t->gain.load(), true);

        if (clickOn.load())
        {
            auto beat = 60.0 / juce::jmax (30.0, clickBpm.load()) * r;

            for (int i = 0; i < numSamples; ++i)
            {
                auto sample = (double) (pos + i);
                auto inBeat = std::fmod (sample, beat);
                auto first = std::fmod (sample, beat * 4.0) < beat;

                if (inBeat < r * 0.03)
                {
                    auto env = (float) (1.0 - inBeat / (r * 0.03));
                    auto v = 0.35f * env * (float) std::sin (juce::MathConstants<double>::twoPi * (first ? 1500.0 : 1000.0) * inBeat / r);
                    outL[i] += v;

                    if (outR != nullptr)
                        outR[i] += v;
                }
            }
        }
    }

    // The live voice, through its effects (leaving out any that would delay it).
    if (monitoring.load() && mic != nullptr)
    {
        voice.copyFrom (0, 0, mic, numSamples);
        voice.copyFrom (1, 0, mic, numSamples);

        if (voiceChain != nullptr)
            voiceChain->process (voice, numSamples, r, true);

        auto g = voiceGain.load();
        juce::FloatVectorOperations::addWithMultiply (outL, voice.getReadPointer (0), g, numSamples);

        if (outR != nullptr)
            juce::FloatVectorOperations::addWithMultiply (outR, voice.getReadPointer (1), g, numSamples);
    }

    for (int ch = 0; ch < juce::jmin (numOut, 2); ++ch)
        if (out[ch] != nullptr)
            juce::FloatVectorOperations::clip (out[ch], out[ch], -1.0f, 1.0f, numSamples);

    if (isPlaying)
    {
        pos += numSamples;
        playhead.store (pos);

        // The music has ended: stop, keeping the take (studio songs without music run on).
        auto len = lengthSamples.load();

        if (len > 0 && music != nullptr && pos >= len + (juce::int64) (r * 2.0) && ! endReached.exchange (true))
        {
            playing = false;

            if (recording.load())
                stopByItself ("The song ended.");
        }
    }
}

void AudioEngine::timerCallback()
{
    checkConnections();

    // Glitches mean the buffer is too small for this phone: one step bigger, between takes only.
    if (device == nullptr || recording.load())
        return;

    auto xruns = device->getXRunCount();

    if (xruns > lastXruns + 2)
    {
        auto sizes = device->getAvailableBufferSizes();
        auto next = sizes.indexOf (device->getCurrentBufferSizeSamples()) + 1;

        if (juce::isPositiveAndBelow (next, sizes.size()))
        {
            auto setup = devices.getAudioDeviceSetup();
            setup.bufferSize = sizes[next];
            devices.setAudioDeviceSetup (setup, true);
        }
    }

    if (device != nullptr)
        lastXruns = device->getXRunCount();
}
}
