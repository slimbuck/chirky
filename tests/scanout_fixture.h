#ifndef CHIRKY_TEST_SCANOUT_FIXTURE_H
#define CHIRKY_TEST_SCANOUT_FIXTURE_H
/* State shared by the fixture module (tests/scanout_module.c) and the host
   test that drives it (tests/host_runtime.c). */
#include "chirky_scanout.h"
#include <stdbool.h>

#define SCANOUT_FIXTURE_EXPORTED 3 /* The last slot is deliberately never created. */

struct scanout_fixture {
    struct chirky_scanout *offer;
    int request;                 /* Stored into offer->request by every update(). */
    unsigned connects, inits, updates, renders;
    bool connected_before_init;
    int width, height, left, top, initial_request;
    int fds[CHIRKY_SCANOUT_SLOTS];
    uint32_t pitch[CHIRKY_SCANOUT_SLOTS];
    uint64_t modifier[CHIRKY_SCANOUT_SLOTS];
    int out_of_range_fd, missing_output_fd;
};
#endif
