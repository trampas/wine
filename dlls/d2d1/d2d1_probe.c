/*
 * Direct2D draw-boundary probe (Bug 135 / advpcb-reimpl Phase 0)
 *
 * PE-side. Enabled with WINE_D2D_PROBE=1; writes a snapshot to
 * WINE_D2D_PROBE_OUT (default C:\windows\temp\wine_d2d_probe.txt), per-PID
 * so a short-lived helper process can't clobber the GUI process's data.
 *
 * The hot path per draw call is: one atomic counter bump + one hashed insert
 * of the caller return-address into a fixed table, under one uncontended CS.
 * Overhead is independent of what is being drawn, so it is usable as a metric.
 *
 * The return-address table is the payload: at dump time each distinct caller
 * is resolved to module+offset via GetModuleHandleExW(FROM_ADDRESS). A bucket
 * resolving to Advpcb.dll/X2.EXE => the PCB canvas draws through d2d1 and that
 * offset is the render-entry function. A bucket resolving to d2d1.dll itself
 * is an internal re-delegation (e.g. FillRectangle -> FillGeometry). A bucket
 * in wpfgfx / PresentationCore => WPF chrome, not the canvas.
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COBJMACROS
#include "windef.h"
#include "winbase.h"
#include "wine/debug.h"

#include "d2d1_probe.h"

WINE_DEFAULT_DEBUG_CHANNEL(d2d);

int d2d_probe_on = 0;

static CRITICAL_SECTION probe_cs;
static CRITICAL_SECTION_DEBUG probe_cs_debug =
{
    0, 0, &probe_cs,
    { &probe_cs_debug.ProcessLocksList, &probe_cs_debug.ProcessLocksList },
    0, 0, { (DWORD_PTR)(__FILE__ ": d2d_probe_cs") }
};
static CRITICAL_SECTION probe_cs = { &probe_cs_debug, -1, 0, 0, 0, 0 };

static char out_path[1024] = "C:\\windows\\temp\\wine_d2d_probe.txt";

static const char *method_name[D2D_PM_COUNT] =
{
    "FillGeometry", "DrawGeometry", "FillRectangle", "DrawRectangle",
    "DrawLine", "FillMesh", "DrawBitmap", "DrawImage", "DrawGlyphRun",
};

static LONG64 method_count[D2D_PM_COUNT];

/* caller return-address table (open addressing, power-of-two capacity) */
#define RA_CAP 2048
struct ra_slot
{
    void   *ra;     /* caller return address, NULL == empty */
    LONG64  count;
    LONG64  by_method[D2D_PM_COUNT];
};
static struct ra_slot ra_tab[RA_CAP];
static int ra_used;
static LONG64 ra_overflow;   /* hits dropped because the table was full */

static DWORD last_dump_tick;

static unsigned int ra_hash( const void *p )
{
    uintptr_t x = (uintptr_t)p;
    x ^= x >> 33; x *= 0xff51afd7ed558ccdull; x ^= x >> 33;
    return (unsigned int)(x & (RA_CAP - 1));
}

/* must hold probe_cs */
static struct ra_slot *ra_find_or_add( void *ra )
{
    unsigned int i = ra_hash( ra );
    unsigned int probes = 0;

    while (probes < RA_CAP)
    {
        if (!ra_tab[i].ra)
        {
            if (ra_used >= RA_CAP - 1) return NULL;   /* keep one empty sentinel */
            ra_tab[i].ra = ra;
            ra_used++;
            return &ra_tab[i];
        }
        if (ra_tab[i].ra == ra) return &ra_tab[i];
        i = (i + 1) & (RA_CAP - 1);
        probes++;
    }
    return NULL;
}

static void resolve( void *ra, char *mod, size_t modlen, uintptr_t *off )
{
    HMODULE h = NULL;
    WCHAR wpath[MAX_PATH];
    const WCHAR *base;
    int i;

    mod[0] = 0;
    *off = (uintptr_t)ra;
    if (!GetModuleHandleExW( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                             GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             (const WCHAR *)ra, &h ) || !h)
    {
        snprintf( mod, modlen, "?" );
        return;
    }
    *off = (uintptr_t)ra - (uintptr_t)h;
    if (!GetModuleFileNameW( h, wpath, MAX_PATH )) { snprintf( mod, modlen, "?" ); return; }
    base = wpath;
    for (i = 0; wpath[i]; i++) if (wpath[i] == '\\' || wpath[i] == '/') base = wpath + i + 1;
    /* narrow the basename (ASCII module names) */
    for (i = 0; base[i] && (size_t)i < modlen - 1; i++) mod[i] = (char)base[i];
    mod[i] = 0;
}

/* must hold probe_cs */
static void dump_locked(void)
{
    FILE *f = fopen( out_path, "w" );
    int order[RA_CAP], n = 0, i, j;
    LONG64 total = 0;

    if (!f) return;

    fprintf( f, "# Wine d2d1 draw-boundary probe (Bug 135 / advpcb-reimpl Phase 0)\n" );
    fprintf( f, "# Per-method call counts and caller (return-address) attribution.\n" );
    fprintf( f, "# A caller in Advpcb.dll/X2.EXE => the PCB canvas draws via d2d1 (render entry).\n" );
    fprintf( f, "# A caller in d2d1.dll => internal re-delegation.  wpfgfx*/PresentationCore => WPF chrome.\n\n" );

    fprintf( f, "## per-method totals\n" );
    for (i = 0; i < D2D_PM_COUNT; i++)
    {
        fprintf( f, "  %-14s %lld\n", method_name[i], (long long)method_count[i] );
        total += method_count[i];
    }
    fprintf( f, "  %-14s %lld\n", "TOTAL", (long long)total );
    if (ra_overflow) fprintf( f, "  (caller table full; %lld hits unattributed)\n", (long long)ra_overflow );

    /* collect populated slots, sort by count desc (simple selection on indices) */
    for (i = 0; i < RA_CAP; i++) if (ra_tab[i].ra) order[n++] = i;
    for (i = 0; i < n; i++)
        for (j = i + 1; j < n; j++)
            if (ra_tab[order[j]].count > ra_tab[order[i]].count)
            { int t = order[i]; order[i] = order[j]; order[j] = t; }

    fprintf( f, "\n## callers by draw volume (%d distinct return addresses)\n", n );
    for (i = 0; i < n; i++)
    {
        struct ra_slot *s = &ra_tab[order[i]];
        char mod[64];
        uintptr_t off;
        int m;

        resolve( s->ra, mod, sizeof(mod), &off );
        fprintf( f, "  %8lld  %-20s +0x%-10lx ", (long long)s->count, mod, (unsigned long)off );
        for (m = 0; m < D2D_PM_COUNT; m++)
            if (s->by_method[m]) fprintf( f, "%s=%lld ", method_name[m], (long long)s->by_method[m] );
        fprintf( f, "\n" );
    }

    fclose( f );
}

void d2d_probe_hit( enum d2d_probe_method method, void *ret_addr )
{
    struct ra_slot *s;
    DWORD tick;

    if (!d2d_probe_on || method >= D2D_PM_COUNT) return;

    EnterCriticalSection( &probe_cs );
    method_count[method]++;
    if ((s = ra_find_or_add( ret_addr )))
    {
        s->count++;
        s->by_method[method]++;
    }
    else ra_overflow++;

    tick = GetTickCount();
    if (tick - last_dump_tick >= 2000)
    {
        last_dump_tick = tick;
        dump_locked();
    }
    LeaveCriticalSection( &probe_cs );
}

void d2d_probe_init(void)
{
    const char *e = getenv( "WINE_D2D_PROBE" );
    const char *p = getenv( "WINE_D2D_PROBE_OUT" );
    char base[1024];
    size_t n;

    if (!e || !*e || !strcmp( e, "0" )) return;
    d2d_probe_on = 1;

    snprintf( base, sizeof(base), "%s", (p && *p) ? p : out_path );
    n = strlen( base );
    if (n > 4 && !strcmp( base + n - 4, ".txt" )) base[n - 4] = 0;
    snprintf( out_path, sizeof(out_path), "%s.%lu.txt", base, GetCurrentProcessId() );

    /* Write the snapshot immediately so the file's mere existence proves the
     * probe activated (env seen, this instrumented d2d1 loaded) — independent
     * of whether any draw call ever lands. Zero counts after canvas
     * interaction then means the canvas does NOT draw through these methods. */
    EnterCriticalSection( &probe_cs );
    dump_locked();
    LeaveCriticalSection( &probe_cs );

    ERR( "d2d-probe: ENABLED, snapshot -> %s\n", out_path );
}

void d2d_probe_fini(void)
{
    if (!d2d_probe_on) return;
    EnterCriticalSection( &probe_cs );
    dump_locked();
    LeaveCriticalSection( &probe_cs );
    ERR( "d2d-probe: final snapshot written to %s\n", out_path );
}
