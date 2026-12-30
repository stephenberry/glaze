#include <stddef.h>
#include <stdlib.h>

#include "ei_malloc.h"

void * ei_malloc(long size)
{
	return malloc(size);
}

void * ei_realloc(void * orig, long size)
{
	return realloc(orig, size);
}

void ei_free(void * ptr)
{
	free(ptr);
}