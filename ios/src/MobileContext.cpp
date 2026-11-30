#include "MobileContext.h"
#include "core/ThreadPriority.h"

namespace ts::ios
{
std::shared_ptr<Job> Job::run (std::function<void (Job&)> work, std::function<void (Job&)> then)
{
    auto job = std::make_shared<Job>();

    std::thread ([job, work = std::move (work), then = std::move (then)]
    {
        runBelowAudio();

        try { work (*job); }
        catch (const std::exception& e) { job->error = e.what(); }
        catch (...) { job->error = "Something went wrong."; }

        job->done = true;
        juce::MessageManager::callAsync ([job, then] { if (then) then (*job); });
    }).detach();

    return job;
}

void handOver (Session* leaving, Session* arriving)
{
    if (leaving == arriving)
        return;

    if (leaving != nullptr)
    {
        if (leaving->isRecording())
            leaving->toggleRecord();   // keeps the take

        leaving->stop();
        leaving->save();
        leaving->setLive (false);
    }

    if (arriving != nullptr)
        arriving->setLive (true);
}

juce::PopupMenu microphoneMenu (MobileContext& context, bool recording)
{
    juce::PopupMenu menu;
    auto chosen = context.audio.chosenMicrophone();

    for (auto& mic : context.audio.microphones())
    {
        auto label = mic.bluetooth ? mic.name + " mic (call quality)" : mic.name;
        menu.addItem (label, ! recording, mic.id == chosen, [&context, mic]
        {
            context.audio.chooseMicrophone (mic.id);

            if (context.toast)
                context.toast (mic.bluetooth ? "The " + mic.name + " mic records at telephone quality (16 kHz) and adds delay. "
                                               "For a good take, sing into the iPhone or a wired headset."
                                             : "Recording from " + mic.name + ".");
        });
    }

    return menu;
}

void followMicrophone (Session& session)
{
    if (session.isRecording())
        return;

    auto inputs = session.availableInputs();

    if (inputs.isEmpty())
        return;

    for (int i = 0; i < session.numTracks(); ++i)
        if (session.isArmed (i) && ! inputs.contains (session.trackInput (i)))
        {
            session.setTrackInput (i, inputs[0]);
            session.setArmed (i, true);
        }
}
}
