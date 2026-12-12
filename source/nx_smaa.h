#ifndef NX_SMAA_H
#define NX_SMAA_H

#include <stdint.h>

/* Periodically checks loaded PostProcessLayer instances and enables SMAA safely. */
void nx_smaa_tick(uint64_t frame_no);

#endif
