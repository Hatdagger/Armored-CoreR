/* No mission specs built in: for builds without CMake (the Xbox core's
 * Makefile), where cmake/acr_embed_specs.cmake doesn't run. CMake builds
 * use the generated acr_gen1_mspec_data.c instead. */
#include <stddef.h>

const struct { const char *name; const char *text; size_t len; } acr_gen1_mspec_files[] = { { NULL, NULL, 0 } };
const int acr_gen1_mspec_file_count = 0;
