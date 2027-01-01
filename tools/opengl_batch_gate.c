/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Position-independent x86 stdcall helper. The ICD emits a small per-entry
   thunk passing this helper the original arguments and its thread's queue.
   For a function that takes a pointer to a vertex, a colour or the like the
   thunk passes that pointer as the arguments, so the values of now are kept.
   Every other pointer stays as it is: only setters, immediate vertices and
   client-array pointer declarations may use this queue (src/opengl_batch.h). */
typedef unsigned U;
struct Command { U slot, args[4]; };
struct Queue { U count, flush, reserved[2]; struct Command commands[512]; };
void __stdcall Neo98GlRecord(struct Queue *q, U slot, U count, const U *args)
{
    U next = q->count;
    if (next >= 512)
    {
        ((void (__stdcall *)(void))q->flush)();
        next = q->count;
        if (next >= 512) return;
    }
    q->commands[next].slot = slot;
    for (U i = 0; i < count && i < 4; ++i) q->commands[next].args[i] = args[i];
    q->count = next + 1;
}
