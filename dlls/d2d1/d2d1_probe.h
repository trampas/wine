/*
 * Direct2D draw-boundary probe (Bug 135 / advpcb-reimpl Phase 0)
 *
 * Opt-in (WINE_D2D_PROBE=1). Answers two questions the static RE could not:
 *   1. Does the live PCB canvas actually draw through d2d1 (vs WPF chrome only,
 *      vs raw d3d11)?  -> per-method call counts.
 *   2. WHICH Altium function emits the draw stream?  -> caller return-address
 *      bucketed by module+offset (the render-entry seam for the rewrite).
 *
 * See d2d1_probe.c. Constant, data-independent overhead so it is usable as a
 * metric, not just a one-shot.
 */
#ifndef __WINE_D2D1_PROBE_H
#define __WINE_D2D1_PROBE_H

enum d2d_probe_method
{
    D2D_PM_FILL_GEOMETRY = 0,
    D2D_PM_DRAW_GEOMETRY,
    D2D_PM_FILL_RECTANGLE,
    D2D_PM_DRAW_RECTANGLE,
    D2D_PM_DRAW_LINE,
    D2D_PM_FILL_MESH,
    D2D_PM_DRAW_BITMAP,
    D2D_PM_DRAW_IMAGE,
    D2D_PM_DRAW_GLYPH_RUN,
    D2D_PM_COUNT
};

extern int d2d_probe_on;

void d2d_probe_init(void);
void d2d_probe_fini(void);
void d2d_probe_hit( enum d2d_probe_method method, void *ret_addr );

/* Called at the top of an instrumented draw method. __builtin_return_address(0)
 * is the Altium (or d2d1-internal) caller of the vtable method. */
#define D2D_PROBE_HIT(m) \
    do { if (d2d_probe_on) d2d_probe_hit( (m), __builtin_return_address(0) ); } while (0)

#endif /* __WINE_D2D1_PROBE_H */
