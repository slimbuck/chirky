#ifndef CHIRKY_TEST_FRAME_FIXTURE_H
#define CHIRKY_TEST_FRAME_FIXTURE_H
/* What the fixture module (tests/frame_module.c) counts for the host test
   that drives it (tests/host_runtime.c). */
struct frame_fixture { unsigned inits, updates, renders; };
#endif
