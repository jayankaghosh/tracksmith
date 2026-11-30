#include "TestHelpers.h"
#include "plugins/ScanWorker.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    // Started by the plugin scanner as its child process: scan until told to stop, never run tests.
    {
        juce::StringArray args;
        for (int i = 1; i < argc; ++i) args.add (argv[i]);
        auto commandLine = args.joinIntoString (" ");

        if (ts::isPluginScanWorkerCommandLine (commandLine))
        {
            if (! ts::startPluginScanWorker (commandLine))
                return 1;

            // A command-line program's plain dispatch loop doesn't deliver JUCE's async messages on
            // macOS; pumping it in slices does. The worker exits itself when the scanner disconnects.
            for (;;)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        }
    }

   #if JUCE_WINDOWS
    // JUCE logs to the debugger on Windows; CI only sees the console.
    struct ConsoleLogger : juce::Logger
    {
        void logMessage (const juce::String& m) override { std::cout << m << std::endl; }
    } consoleLogger;
    juce::Logger::setCurrentLogger (&consoleLogger);
   #endif

    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);

    // "--only Name1,Name2" runs just those test groups; a single argument names a category.
    if (argc > 2 && juce::String (argv[1]) == "--only")
    {
        auto names = juce::StringArray::fromTokens (argv[2], ",", {});
        juce::Array<juce::UnitTest*> chosen;

        for (auto* t : juce::UnitTest::getAllTests())
            if (names.contains (t->getName()))
                chosen.add (t);

        runner.runTests (chosen);
    }
    else if (argc > 1)
        runner.runTestsInCategory (argv[1]);
    else
        runner.runTestsInCategory ("Tracksmith");

    ts::test::engineHolder().reset();

    int failures = 0;

    for (int i = 0; i < runner.getNumResults(); ++i)
        if (auto* r = runner.getResult (i); r != nullptr && r->failures > 0)
        {
            failures += r->failures;
            std::cout << "FAILED: " << r->unitTestName << " / " << r->subcategoryName << std::endl;

            for (auto& m : r->messages)
                std::cout << "    " << m << std::endl;
        }

    std::cout << (failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED: " + std::to_string (failures)) << std::endl;

   #if JUCE_WINDOWS
    juce::Logger::setCurrentLogger (nullptr);
   #endif
    return failures == 0 ? 0 : 1;
}
