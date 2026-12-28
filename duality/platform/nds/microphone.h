// The microphone's start, for the other parts of this folder that wait for the ARM7 on the same channel.

#pragma once

namespace platform {

// Waits until the ARM7 has answered the microphone's last request, if one is open (microphone.cpp). Called
// before any libnds sound call that waits for a reply of its own, which would take this one for it.
void waitForMicrophone();

} // namespace platform
