/* Stack test: recurses until its own stack runs out and must be stopped. */
#include "embrin/kgate.h"

static int down(int depth)
{
    volatile char frame[256];

    frame[0] = (char)depth;
    return down(depth + 1) + frame[0];
}

int pod_main(void)
{
    static const char text[] = "Using up my stack";
    (void)kg_log(text, sizeof text - 1);
    return down(0);
}
