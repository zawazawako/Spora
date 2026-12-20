#include "HazeDiffuser.h"

// All HazeDiffuser behaviour is implemented inline in the header (the class holds
// std::vector delay-line buffers allocated in prepare(), same as RingBuffer, plus
// scalar state - no logic needs a separate translation unit). This .cpp exists purely
// so HazeDiffuser has its own object file, matching the on-disk layout of the other
// engine/ modules (e.g. AgeChain.cpp) and the CMakeLists.txt source list.
