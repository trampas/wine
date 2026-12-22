/*
 * Tests for start.exe
 *
 * Copyright 2026 the Wine project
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

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "wine/test.h"

/* Spawn start.exe with a constructed command line and return its exit code.
 * Returns 0xFFFFFFFF on failure to launch. We do NOT inherit handles —
 * we just want to verify start.exe terminates cleanly and report its exit
 * status. */
static DWORD run_start_exe(const char *args)
{
    char cmdline[1024];
    STARTUPINFOA si = { sizeof(si) };
    PROCESS_INFORMATION pi;
    DWORD exit_code = 0xFFFFFFFF;

    snprintf(cmdline, sizeof(cmdline), "start.exe %s", args);

    /* CREATE_NO_WINDOW so the test doesn't pop a console on Windows. */
    if (!CreateProcessA(NULL, cmdline, NULL, NULL, FALSE,
                        CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
        return 0xFFFFFFFF;

    /* start.exe should terminate quickly when invoked with a URL — it just
     * fires off ShellExecuteEx and exits, it does not wait for the browser. */
    if (WaitForSingleObject(pi.hProcess, 30000) == WAIT_OBJECT_0)
        GetExitCodeProcess(pi.hProcess, &exit_code);
    else
        TerminateProcess(pi.hProcess, 1);

    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return exit_code;
}

/* Regression test: a long URL (longer than MAX_PATH) must not crash start.exe.
 *
 * History: prior to the fix in programs/start/start.c::search_path, an input
 * containing '/' or ':' (which every URL does) skipped the MAX_PATH length
 * check that the same-named-file branch performs, then later overflowed
 * stemofsearch[MAX_PATH] via an unbounded lstrcpyW. Real-world impact:
 * Altium Designer 26's Sign In flow spawns
 *
 *     start.exe https://auth.altium.com/connect/authorize?<...OAuth params...>
 *
 * which is roughly 280-310 chars (well over MAX_PATH = 260). start.exe
 * segfaulted with STATUS_ACCESS_VIOLATION (0xC0000005), the browser never
 * launched, and the Altium sign-in dialog hung silently.
 *
 * The fix rejects search_path() with WINE_WARN when the input is too long;
 * start.exe then falls back to plain ShellExecuteExW which handles arbitrary
 * URL lengths fine. */
static void test_long_url_does_not_crash(void)
{
    char url[600];
    DWORD exit_code;
    size_t i;

    /* Build a 500-char URL of the same general shape as Altium's OAuth URL.
     * Anything past ~270 chars used to crash start.exe; we use 500 to be
     * unambiguously past the buffer boundary. */
    strcpy(url, "https://example.invalid/path?");
    for (i = strlen(url); i < 499; i++)
        url[i] = 'x';
    url[i] = 0;

    exit_code = run_start_exe(url);

    /* The single thing we care about is that start.exe did NOT segfault.
     * The URL won't actually open in a browser (example.invalid never
     * resolves), but start.exe should hand it to ShellExecuteExW and exit
     * cleanly with a non-crash code. */
    ok(exit_code != STATUS_ACCESS_VIOLATION,
       "start.exe crashed with STATUS_ACCESS_VIOLATION on long URL — "
       "search_path() buffer overflow regression (programs/start/start.c)\n");
    ok(exit_code != 0xFFFFFFFF, "failed to launch start.exe at all\n");
}

/* Sanity check: a short URL works (proves the test harness, not just the
 * absence of crashes on long URLs). */
static void test_short_url_works(void)
{
    DWORD exit_code = run_start_exe("https://example.invalid/");
    ok(exit_code != STATUS_ACCESS_VIOLATION,
       "start.exe crashed on a short URL — completely broken\n");
    ok(exit_code != 0xFFFFFFFF, "failed to launch start.exe\n");
}

static void test_search_path(void)
{
    char system[MAX_PATH], path[2 * MAX_PATH + 64], ext[MAX_PATH + 32];
    char *old_path, *old_ext;
    DWORD len, code;

    len = GetSystemDirectoryA(system, ARRAY_SIZE(system));
    if (!len || len >= ARRAY_SIZE(system)) return;
    old_path = getenv("PATH");
    old_ext = getenv("PATHEXT");

    /* Empty and oversized entries must not prevent a later valid match. */
    memset(path, 'a', MAX_PATH + 1);
    snprintf(path + MAX_PATH + 1, sizeof(path) - MAX_PATH - 1, ";;\"\";\"%s\";", system);
    memset(ext, 'b', MAX_PATH + 1);
    strcpy(ext + MAX_PATH + 1, ";.EXE");
    SetEnvironmentVariableA("PATH", path);
    SetEnvironmentVariableA("PATHEXT", ext);
    code = run_start_exe("/wait cmd /c exit 37");
    SetEnvironmentVariableA("PATH", old_path);
    SetEnvironmentVariableA("PATHEXT", old_ext);
    ok(code == 37, "Expected child exit code 37, got %#lx.\n", code);
}

START_TEST(start)
{
    test_search_path();
    test_short_url_works();
    test_long_url_does_not_crash();
}
