#include "Permissions.h"

#if ! defined (__APPLE__)
namespace ts
{
bool hasMicrophonePermission() { return true; }

void requestMicrophonePermission (std::function<void (bool)> callback)
{
    if (callback)
        callback (true);
}
}
#endif
