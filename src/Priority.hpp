#pragma once
// The bot's thinking threads (levels Medium and Hard, the autopilot) run a little below normal priority: when the computer is busy, the
// window's own thread keeps its frames and the bot takes a few milliseconds longer. Does nothing outside Windows.
namespace cw {

void lowerThreadPriority();   // applies to the calling thread

} // namespace cw
