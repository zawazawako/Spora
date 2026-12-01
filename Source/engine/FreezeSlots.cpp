#include "FreezeSlots.h"

// All FreezeSlots behaviour is implemented inline in the header: the class only
// holds RingBuffer members and scalar state (allocation happens inside RingBuffer's
// own prepare(), called from FreezeSlots::prepare()), so there is nothing left to
// define here. This translation unit exists so FreezeSlots has its own object file,
// matching the on-disk layout of the other engine/ modules (e.g. AgeChain) and the
// CMakeLists.txt source list.
