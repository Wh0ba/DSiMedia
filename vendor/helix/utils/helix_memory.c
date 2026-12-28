/* Allocator bridge for DSiMedia, uses normal C heap. */
#include <stdlib.h>
#include "helix_memory.h"
void *helix_malloc(int size) {return size>0 ? malloc((size_t)size):NULL;}
void helix_free(void *p) {free(p);}
