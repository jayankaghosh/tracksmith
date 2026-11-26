#include "TestHelpers.h"
#include "core/Snap.h"

namespace te = tracktion;

namespace ts
{
struct SnapTests : juce::UnitTest
{
    SnapTests() : juce::UnitTest ("Snap", "Tracksmith") {}

    static double snap (double s, GridSize g) { return snapToGrid (te::TimePosition::fromSeconds (s), g, 120.0, 4).inSeconds(); }

    void runTest() override
    {
        beginTest ("snaps to the nearest line at 120 bpm 4/4");
        expectWithinAbsoluteError (snap (1.1, GridSize::beat), 1.0, 1e-9);
        expectWithinAbsoluteError (snap (1.3, GridSize::beat), 1.5, 1e-9);
        expectWithinAbsoluteError (snap (1.3, GridSize::bar), 2.0, 1e-9);
        expectWithinAbsoluteError (snap (1.3, GridSize::off), 1.3, 1e-9);
        expectWithinAbsoluteError (snap (0.06, GridSize::eighth), 0.0625, 1e-9);
        expectWithinAbsoluteError (snap (-0.2, GridSize::beat), 0.0, 1e-9);

        beginTest ("grid step");
        expectWithinAbsoluteError (gridStep (GridSize::bar, 120.0, 4).inSeconds(), 2.0, 1e-9);
        expectWithinAbsoluteError (gridStep (GridSize::half, 120.0, 4).inSeconds(), 0.25, 1e-9);
        expectWithinAbsoluteError (gridStep (GridSize::off, 120.0, 4).inSeconds(), 0.01, 1e-9);
    }
};

static SnapTests snapTests;
}
