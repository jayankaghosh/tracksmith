#include "TestHelpers.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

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
        if (auto* r = runner.getResult (i))
            failures += r->failures;

    std::cout << (failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED: " + std::to_string (failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
