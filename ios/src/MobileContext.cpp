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
}
