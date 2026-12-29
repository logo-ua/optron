/* encoder entry points that libtiff references but a viewer never calls; keeps the zstd compressor out of the DLL */
#include <stddef.h>
void* ZSTD_createCStream(void) { return 0; }
size_t ZSTD_freeCStream(void* s) { (void)s; return 0; }
size_t ZSTD_initCStream(void* s, int l) { (void)s; (void)l; return (size_t)-1; }
size_t ZSTD_compressStream(void* s, void* o, void* i) { (void)s; (void)o; (void)i; return (size_t)-1; }
size_t ZSTD_endStream(void* s, void* o) { (void)s; (void)o; return (size_t)-1; }
int ZSTD_maxCLevel(void) { return 0; }
