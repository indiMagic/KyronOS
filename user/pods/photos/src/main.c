/* Photos: a picture kept in the Pod's flash, copied into the frame. */
#include "pg.h"

extern const pg_image_t photo;

int pod_main(void)
{
    pg_image(0, 0, &photo, 2); /* 400 x 216 shown at 800 x 432 */
    pg_show();
    for (;;) {
        (void)pg_frame(100);
    }
}
