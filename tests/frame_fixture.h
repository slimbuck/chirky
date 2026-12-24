#ifndef CHIRKY_TEST_FRAME_FIXTURE_H
#define CHIRKY_TEST_FRAME_FIXTURE_H
/* What the fixture module (tests/frame_module.c) counts for the host test
   that drives it (tests/host_runtime.c). */
struct frame_fixture { unsigned inits, updates, renders; };
/* Set in the environment by the exit handler the fixture registers when it
   starts: the mark that unloading the module ran it. */
#define FRAME_FIXTURE_ENDED "CHIRKY_FRAME_FIXTURE_ENDED"
#endif
