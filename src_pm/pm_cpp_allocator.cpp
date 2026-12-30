#include <stddef.h>

extern "C" {
#include "allocator.h"
}

/* Keep DX-Ball's recovered heap adapters internal to this executable
   (no -rdynamic, version script keeps all symbols local). */
void *operator new(size_t bytes)
{
    return dxball_allocate_with_handler((DxBallUInt)bytes, 1);
}

void operator delete(void *memory) noexcept
{
    dxball_heap_release(memory);
}

void operator delete(void *memory, size_t) noexcept
{
    dxball_heap_release(memory);
}
