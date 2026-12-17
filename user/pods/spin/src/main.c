/* Watchdog test: never makes another call and must be stopped (KRN-05). */
#include "embrin/kgate.h"

int pod_main(void)
{
    static const char text[] = "Looping forever";
    (void)kg_log(text, sizeof text - 1);
    for (;;) {
    }
}
