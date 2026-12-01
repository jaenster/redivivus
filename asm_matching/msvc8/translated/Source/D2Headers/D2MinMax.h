#pragma once

// The original's min/max macros: the chosen argument is evaluated a second time, which is why a
// call inside D2_MIN appears twice in the asm (ITEM_GetMaxSockCount in ITEMPROP_SetSockets).
#ifndef D2_MIN
#define D2_MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef D2_MAX
#define D2_MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
