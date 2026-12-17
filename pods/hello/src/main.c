/* Example Pod: logs a greeting a few times, then returns to Home. */
#include <string.h>

#include "kyron/kgate.h"

static void say(const char *text)
{
    (void)kg_log(text, (uint32_t)strlen(text));
}

int pod_main(void)
{
    say("Hello from a Pod");
    for (int i = 0; i < 5; i++) {
        kg_sleep_ms(1000);
        say("Pod is running");
    }
    return 0;
}
