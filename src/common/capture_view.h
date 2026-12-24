#pragma once
#include <cstdint>

namespace capture {
// a view about to be turned into matrices (0x2D410): the capture camera's place written into it, if it is the one held
void Hold(uint8_t* base, uint32_t view);
}  // namespace capture
