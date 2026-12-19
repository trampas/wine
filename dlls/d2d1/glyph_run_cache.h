/*
 * Copyright 2026 Trampas Stern
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#ifndef __WINE_D2D1_GLYPH_RUN_CACHE_H
#define __WINE_D2D1_GLYPH_RUN_CACHE_H

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define D2D_GLYPH_RUN_CACHE_MAX_SIZE 4096
#define D2D_GLYPH_RUN_CACHE_DEFAULT_SIZE 256

static inline size_t d2d_glyph_run_cache_parse_size(const char *enabled, const char *size_env)
{
    char *end;
    unsigned long value;

    if (enabled && !strcmp(enabled, "0"))
        return 0;

    if (!size_env || !*size_env)
        return D2D_GLYPH_RUN_CACHE_DEFAULT_SIZE;

    errno = 0;
    value = strtoul(size_env, &end, 10);
    if (end == size_env || *end || errno || value > D2D_GLYPH_RUN_CACHE_MAX_SIZE)
        return D2D_GLYPH_RUN_CACHE_DEFAULT_SIZE;

    return value;
}

#endif /* __WINE_D2D1_GLYPH_RUN_CACHE_H */
