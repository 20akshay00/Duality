// Socket helpers for the DSi side of the link (docs/learning/remote-run.html). Built with DL_LINK only.
//
// Every socket is non-blocking. dswifi runs its IP stack (lwIP) in a cooperative thread on the
// ARM9, which runs only while this thread yields: so when a socket has nothing to give or no room
// to take, these functions call cothread_yield() and try again, until done or the deadline.

#pragma once

#include <nds/ndstypes.h>

namespace dsi_link {

void setNonBlocking(int socketId);

// Receives exactly `size` bytes. The deadline restarts whenever a byte arrives. False on timeout,
// a network error, or the PC closing the connection.
bool receiveExactly(int socketId, void *destination, u32 size, int timeoutSeconds);

// Sends all `size` bytes within `timeoutSeconds`. False if they didn't all go.
bool sendAll(int socketId, const void *bytes, u32 size, int timeoutSeconds);

// sendAll of a NUL-terminated line (the caller includes the '\n').
bool sendText(int socketId, const char *text);

} // namespace dsi_link
