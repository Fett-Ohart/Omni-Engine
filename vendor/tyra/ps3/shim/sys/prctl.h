/* TyraX PS3 target: Linux code names its threads through this; a PS3 thread
 * keeps the name it was started with. */
#pragma once
#define PR_SET_NAME 15
#define prctl(...) 0
