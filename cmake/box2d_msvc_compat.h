// Box2D 3.2.0 swaps values with __typeof__, which MSVC only knows since Visual Studio 2022 17.9 (compiler 19.39).
// This is included before Box2D's dynamic_tree.c on older versions, and does the same without it.
#include "core.h"
#include <string.h>

#undef B2_SWAP
#define B2_SWAP(x, y)                      \
    do {                                   \
        unsigned char swapTemp[sizeof(x)]; \
        memcpy(swapTemp, &(x), sizeof(x)); \
        memcpy(&(x), &(y), sizeof(x));     \
        memcpy(&(y), swapTemp, sizeof(x)); \
    } while (0)
