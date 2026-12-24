#pragma once
#include <cstdint>

namespace input {
struct Pad;
}

// The capture camera, for screenshots and video: F4 in flight lets go of the camera where it is and hides the HUD. The
// world keeps moving, and the controller (or keyboard and mouse) flies the camera instead of the plane.
namespace capture {
bool Active();
// GameInfo::message: F4 turns it on and off
bool Message(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result);
// GameInfo::pad: takes the controls for the camera while it is on, so the plane flies on with its sticks let go
void Pad(int port, input::Pad& pad);
}  // namespace capture
