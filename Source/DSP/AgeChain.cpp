#include "AgeChain.h"

// All AgeChain behaviour is implemented inline in the header: the class only holds
// scalar state (no buffers, no allocation), so there is nothing left to define here.
// This translation unit exists so AgeChain has its own object file, matching the
// on-disk layout of the other engine/ modules and the CMakeLists.txt source list.
