/*
 * winedbg minidump tests
 *
 * Tests that winedbg correctly rejects minidumps whose machine type is
 * incompatible with the host CPU and does not enter the interactive loop.
 *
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

#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define WIN32_LEAN_AND_MEAN
#include "windows.h"
#include "dbghelp.h"
#include "wine/test.h"

/* MINIDUMP_SIGNATURE / MINIDUMP_VERSION from SDK */
#define MDMP_SIGNATURE  0x504D444D  /* "MDMP" */
#define MDMP_VERSION    0x0000A793

/* Helper: write a 32-bit little-endian value */
static void put_u32(BYTE *buf, DWORD v)
{
    buf[0] = (BYTE)v; buf[1] = (BYTE)(v>>8);
    buf[2] = (BYTE)(v>>16); buf[3] = (BYTE)(v>>24);
}

/* Helper: write a 64-bit little-endian value */
static void put_u64(BYTE *buf, UINT64 v)
{
    put_u32(buf, (DWORD)v); put_u32(buf+4, (DWORD)(v>>32));
}

/* Helper: write a 16-bit little-endian value */
static void put_u16(BYTE *buf, WORD v) { buf[0]=(BYTE)v; buf[1]=(BYTE)(v>>8); }

/*
 * Minimal synthetic minidump layout (108 bytes):
 *
 *   Offset  Size  Contents
 *   ------  ----  --------
 *        0    32  MINIDUMP_HEADER  (NumberOfStreams=1, DirectoryRva=32)
 *       32    12  MINIDUMP_DIRECTORY[0]  – SystemInfoStream
 *       44    56  MINIDUMP_SYSTEM_INFO   (ProcessorArchitecture = ARM = 5)
 *
 * ProcessorArchitecture=ARM is handled by winedbg's switch() with
 *   case PROCESSOR_ARCHITECTURE_ARM: str="ARM"; break;
 * which does NOT set `machine`, leaving it as IMAGE_FILE_MACHINE_UNKNOWN.
 * minidump_do_reload() must therefore return start_error_init and exit.
 */
#define INCOMPAT_DUMP_SIZE 100

static void build_incompatible_dump(BYTE *out, WORD proc_arch)
{
    memset(out, 0, INCOMPAT_DUMP_SIZE);

    /* MINIDUMP_HEADER */
    put_u32(out +  0, MDMP_SIGNATURE);
    put_u32(out +  4, MDMP_VERSION | (1u<<16));
    put_u32(out +  8, 1);    /* NumberOfStreams */
    put_u32(out + 12, 32);   /* StreamDirectoryRva */
    put_u64(out + 24, 1);    /* Flags = MiniDumpNormal */

    /* MINIDUMP_DIRECTORY[0]: SystemInfoStream (type 7) */
    put_u32(out + 32, 7);    /* SystemInfoStream */
    put_u32(out + 36, 56);   /* DataSize */
    put_u32(out + 40, 44);   /* Rva */

    /* MINIDUMP_SYSTEM_INFO at offset 44 */
    put_u16(out + 44, proc_arch); /* ProcessorArchitecture */
    put_u16(out + 46, 6);         /* ProcessorLevel */
    /* MajorVersion=10 MinorVersion=0 BuildNumber=19041 PlatformId=2 */
    put_u32(out + 52, 10);
    put_u32(out + 56, 0);
    put_u32(out + 60, 19041);
    put_u32(out + 64, 2);
    out[50] = 1; out[51] = 1;  /* NumberOfProcessors, ProductType */
}

static BOOL write_temp_file(const BYTE *buf, DWORD len, char *path_out)
{
    char tmp_dir[MAX_PATH];
    HANDLE hf;
    DWORD written;
    BOOL ok;

    GetTempPathA(MAX_PATH, tmp_dir);
    GetTempFileNameA(tmp_dir, "wdb", 0, path_out);

    hf = CreateFileA(path_out, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                     FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf == INVALID_HANDLE_VALUE) return FALSE;
    ok = WriteFile(hf, buf, len, &written, NULL) && written == len;
    CloseHandle(hf);
    return ok;
}

/*
 * Run winedbg against `dump_path`, feed `commands` on stdin, capture
 * stdout+stderr, return combined output (caller must HeapFree).
 * `exit_code_out` receives the process exit code.
 */
static char *run_winedbg(const char *dump_path, const char *commands,
                         DWORD *exit_code_out)
{
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE stdin_r, stdin_w, stdout_r, stdout_w;
    PROCESS_INFORMATION pi;
    STARTUPINFOA si;
    char cmdline[MAX_PATH + 64];
    char *out_buf;
    DWORD out_size = 0, cap = 4096;

    if (!CreatePipe(&stdin_r,  &stdin_w,  &sa, 0)) return NULL;
    if (!CreatePipe(&stdout_r, &stdout_w, &sa, 0))
    {
        CloseHandle(stdin_r); CloseHandle(stdin_w);
        return NULL;
    }
    SetHandleInformation(stdin_w,  HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(stdout_r, HANDLE_FLAG_INHERIT, 0);

    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags    = STARTF_USESTDHANDLES;
    si.hStdInput  = stdin_r;
    si.hStdOutput = stdout_w;
    si.hStdError  = stdout_w;

    snprintf(cmdline, sizeof(cmdline), "winedbg.exe \"%s\"", dump_path);

    if (!CreateProcessA(NULL, cmdline, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi))
    {
        CloseHandle(stdin_r);  CloseHandle(stdin_w);
        CloseHandle(stdout_r); CloseHandle(stdout_w);
        return NULL;
    }
    CloseHandle(stdin_r);
    CloseHandle(stdout_w);

    if (commands)
    {
        DWORD wr;
        WriteFile(stdin_w, commands, (DWORD)strlen(commands), &wr, NULL);
    }
    CloseHandle(stdin_w);

    out_buf = HeapAlloc(GetProcessHeap(), 0, cap + 1);
    if (!out_buf) { TerminateProcess(pi.hProcess, 1); goto cleanup; }

    for (;;)
    {
        char tmp[1024];
        DWORD rd;
        if (!ReadFile(stdout_r, tmp, sizeof(tmp), &rd, NULL) || !rd) break;
        if (out_size + rd + 1 > cap)
        {
            cap = out_size + rd + 4096;
            char *nb = HeapReAlloc(GetProcessHeap(), 0, out_buf, cap + 1);
            if (!nb) break;
            out_buf = nb;
        }
        memcpy(out_buf + out_size, tmp, rd);
        out_size += rd;
    }
    if (out_buf) out_buf[out_size] = '\0';

    WaitForSingleObject(pi.hProcess, 10000);
    if (exit_code_out) GetExitCodeProcess(pi.hProcess, exit_code_out);

cleanup:
    CloseHandle(stdout_r);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return out_buf;
}

/*
 * test_incompatible_machine – verify that winedbg exits with an error (does
 * NOT enter the interactive prompt) when a minidump's machine type is
 * incompatible with the host CPU.
 *
 * Before the fix, minidump_do_reload() returned FALSE (== 0 == start_ok),
 * causing winedbg to continue as if the dump loaded successfully and enter
 * the interactive loop.  After the fix it returns start_error_init, which
 * causes main() to return -1 immediately.
 *
 * We use ProcessorArchitecture = PROCESSOR_ARCHITECTURE_ARM (5).  On AMD64
 * hosts winedbg maps this to machine = IMAGE_FILE_MACHINE_UNKNOWN (because
 * ARM is not in the if/elif chain that sets `machine`), which triggers the
 * incompatibility check on all supported host CPUs.
 */
static void test_incompatible_machine(void)
{
    BYTE dump_buf[INCOMPAT_DUMP_SIZE];
    char dump_path[MAX_PATH];
    char *output;
    DWORD exit_code = 0;

    /* PROCESSOR_ARCHITECTURE_ARM = 5 — leaves machine = IMAGE_FILE_MACHINE_UNKNOWN */
    build_incompatible_dump(dump_buf, 5 /* PROCESSOR_ARCHITECTURE_ARM */);

    if (!write_temp_file(dump_buf, INCOMPAT_DUMP_SIZE, dump_path))
    {
        skip("Could not write temporary minidump file (%lu)\n", GetLastError());
        return;
    }

    /* Pass "quit\n" so winedbg exits promptly even if it unexpectedly
     * enters interactive mode (which would cause it to hang on EOF). */
    output = run_winedbg(dump_path, "quit\n", &exit_code);
    DeleteFileA(dump_path);

    if (!output)
    {
        skip("Could not launch winedbg (%lu)\n", GetLastError());
        return;
    }

    /* The error message must always be printed regardless of fix state. */
    ok(strstr(output, "incompatible") != NULL ||
       strstr(output, "Cannot reload") != NULL,
       "Expected incompatible-machine error in winedbg output; got:\n%s\n", output);

    /* With the fix: winedbg exits with a non-zero / -1 code and must NOT
     * reach the interactive "Wine-dbg>" prompt. */
    ok(exit_code != 0,
       "winedbg should exit non-zero for incompatible machine, got exit code %lu\n",
       exit_code);
    ok(strstr(output, "Wine-dbg>") == NULL,
       "winedbg must not reach interactive prompt for incompatible machine\n");

    HeapFree(GetProcessHeap(), 0, output);
}

START_TEST(minidump)
{
    test_incompatible_machine();
}
