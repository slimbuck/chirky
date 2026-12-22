/* The direct-presentation header must stand alone in C and in C++: this file
   includes nothing before it. `make test` compiles it both ways, syntax only.
   The layout checks freeze version 1, which modules already in use were built
   against; a change here needs a new export name, not an edit. */
#include "chirky_scanout.h"

#include <stddef.h>

#ifdef __cplusplus
#define LAYOUT(condition) static_assert(condition, #condition)
#else
#define LAYOUT(condition) _Static_assert(condition, #condition)
#endif

LAYOUT(offsetof(struct chirky_scanout, context) == 0);
LAYOUT(offsetof(struct chirky_scanout, export_fd) == sizeof(void *));
LAYOUT(offsetof(struct chirky_scanout, width) == 2 * sizeof(void *));
LAYOUT(offsetof(struct chirky_scanout, height) == 2 * sizeof(void *) + sizeof(int));
LAYOUT(offsetof(struct chirky_scanout, left) == 2 * sizeof(void *) + 2 * sizeof(int));
LAYOUT(offsetof(struct chirky_scanout, top) == 2 * sizeof(void *) + 3 * sizeof(int));
LAYOUT(offsetof(struct chirky_scanout, request) == 2 * sizeof(void *) + 4 * sizeof(int));
LAYOUT(CHIRKY_SCANOUT_SLOTS == 4 && CHIRKY_SCANOUT_NONE == -1);

/* What a module writes: the definition picks up C linkage and default
   visibility from the header's declaration, in either language. */
void chirky_scanout_v1(struct chirky_scanout *scanout)
{
    uint32_t pitch = 0;
    uint64_t modifier = 0;
    int fd = scanout->export_fd(scanout->context, 0, &pitch, &modifier);
    scanout->request = fd < 0 ? CHIRKY_SCANOUT_NONE : 0;
}

/* What the host does with the symbol it finds. */
chirky_scanout_fn chirky_scanout_header_connect(void);
chirky_scanout_fn chirky_scanout_header_connect(void) { return chirky_scanout_v1; }
