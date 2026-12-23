#pragma once
// Backward-compatible forwarding header for macOS callers.
#include "platform.hpp"

#if defined(__APPLE__)
namespace lg {
// Main thread only. Request sleep at the end of a settled frame. Input and
// window changes resume ticks. Async producers must pass false to wake the host.
// Optional nextWakeSeconds (> 0) schedules a coalesced one-shot wake (e.g. 2Hz caret blink).
void setMacDisplayLinkIdle(PlatformApp& app, bool idle, double nextWakeSeconds = 0.0);
}
#endif
