// The forwarding unit is small enough to be header-only (see ForwardingUnit.h).
// This translation unit exists so the build mirrors the module layout and to
// document the selection rule:
//
//   if (EX/MA.RegWrite && EX/MA.Rd != 0 && EX/MA.Rd == RR/EX.Rs && !EX/MA.isLoad) ForwardA = 10
//   else if (MA/WR.RegWrite && MA/WR.Rd != 0 && MA/WR.Rd == RR/EX.Rs)            ForwardA = 01
//   else                                                                           ForwardA = 00
//   (same for ForwardB with Rt)
//
// Checking EX/MA first gives priority to the most recent producer when two
// in-flight instructions write the same register.
#include "ForwardingUnit.h"
