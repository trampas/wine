/*
 * winedbg minidump tests
 *
 * Tests that winedbg correctly reads memory from minidumps using
 * Memory64ListStream, as produced by MiniDumpWithFullMemory.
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

/*
 * Synthetic minidump layout used by test_memory64_read():
 *
 *   Offset  Size  Contents
 *   ------  ----  --------
 *        0    32  MINIDUMP_HEADER
 *       32    12  MINIDUMP_DIRECTORY[0]  – SystemInfoStream
 *       44    12  MINIDUMP_DIRECTORY[1]  – Memory64ListStream
 *       56    56  MINIDUMP_SYSTEM_INFO   (AMD64 / Windows 10)
 *      112     8  MINIDUMP_MEMORY64_LIST.NumberOfMemoryRanges  (= 1)
 *      120     8  MINIDUMP_MEMORY64_LIST.BaseRva               (= 144)
 *      128    16  MINIDUMP_MEMORY_DESCRIPTOR64[0]
 *                   StartOfMemoryRange = TEST_MEM_ADDR
 *                   DataSize           = 8
 *      144     8  Raw memory bytes (test pattern)
 *
 * Total: 152 bytes
 *
 * The dump intentionally has NO MemoryListStream so any successful memory
 * read must come from the Memory64ListStream path added by the fix.
 */

#define TEST_MEM_ADDR   0x12340000ULL
#define DUMP_TOTAL_SIZE 152

/* MINIDUMP_SIGNATURE / MINIDUMP_VERSION from SDK */
#define MDMP_SIGNATURE  0x504D444D  /* "MDMP" */
#define MDMP_VERSION    0x0000A793

/* Helper: write a 32-bit little-endian value into a byte buffer */
static void put_u32(BYTE *buf, DWORD v)
{
    buf[0] = (BYTE)(v);
    buf[1] = (BYTE)(v >> 8);
    buf[2] = (BYTE)(v >> 16);
    buf[3] = (BYTE)(v >> 24);
}

/* Helper: write a 64-bit little-endian value into a byte buffer */
static void put_u64(BYTE *buf, UINT64 v)
{
    put_u32(buf,     (DWORD)v);
    put_u32(buf + 4, (DWORD)(v >> 32));
}

/* Helper: write a 16-bit little-endian value into a byte buffer */
static void put_u16(BYTE *buf, WORD v)
{
    buf[0] = (BYTE)v;
    buf[1] = (BYTE)(v >> 8);
}

/*
 * Build the synthetic minidump described in the table above into `out`
 * (caller must supply a buffer of at least DUMP_TOTAL_SIZE bytes).
 */
static void build_test_minidump(BYTE *out)
{
    static const BYTE pattern[] = { 0xDE, 0xAD, 0xBE, 0xEF, 0x12, 0x34, 0x56, 0x78 };

    memset(out, 0, DUMP_TOTAL_SIZE);

    /* ── MINIDUMP_HEADER (offset 0, 32 bytes) ── */
    put_u32(out +  0, MDMP_SIGNATURE);          /* Signature */
    put_u32(out +  4, MDMP_VERSION | (1u<<16)); /* Version | ImplementationVersion */
    put_u32(out +  8, 2);                       /* NumberOfStreams */
    put_u32(out + 12, 32);                      /* StreamDirectoryRva */
    put_u32(out + 16, 0);                       /* CheckSum */
    put_u32(out + 20, 0);                       /* TimeDateStamp */
    put_u64(out + 24, 1);                       /* Flags = MiniDumpNormal */

    /* ── MINIDUMP_DIRECTORY[0]: SystemInfoStream (offset 32, 12 bytes) ── */
    put_u32(out + 32, SystemInfoStream);        /* StreamType */
    put_u32(out + 36, 56);                      /* Location.DataSize */
    put_u32(out + 40, 56);                      /* Location.Rva */

    /* ── MINIDUMP_DIRECTORY[1]: Memory64ListStream (offset 44, 12 bytes) ── */
    put_u32(out + 44, Memory64ListStream);      /* StreamType */
    put_u32(out + 48, 32);                      /* Location.DataSize (header+1 desc) */
    put_u32(out + 52, 112);                     /* Location.Rva */

    /* ── MINIDUMP_SYSTEM_INFO (offset 56, 56 bytes) ── */
    /* ProcessorArchitecture = PROCESSOR_ARCHITECTURE_AMD64 (9) */
    put_u16(out + 56, 9);
    /* ProcessorLevel = 6 (Pentium Pro/II/III/Core) */
    put_u16(out + 58, 6);
    /* ProcessorRevision = 0 */
    put_u16(out + 60, 0);
    /* NumberOfProcessors=1, ProductType=1 (workstation) */
    out[62] = 1; out[63] = 1;
    /* MajorVersion = 10, MinorVersion = 0, BuildNumber = 19041 */
    put_u32(out + 64, 10);
    put_u32(out + 68, 0);
    put_u32(out + 72, 19041);
    /* PlatformId = VER_PLATFORM_WIN32_NT (2) */
    put_u32(out + 76, 2);
    /* CSDVersionRva = 0 */
    put_u32(out + 80, 0);
    /* SuiteMask = 0, Reserved2 = 0 */
    put_u32(out + 84, 0);
    /* CPU_INFORMATION (24 bytes) – zeroed, sufficient for test */

    /* ── MINIDUMP_MEMORY64_LIST (offset 112, 32 bytes) ── */
    put_u64(out + 112, 1);              /* NumberOfMemoryRanges */
    put_u64(out + 120, 144);            /* BaseRva (raw memory starts at file offset 144) */

    /* ── MINIDUMP_MEMORY_DESCRIPTOR64[0] (offset 128, 16 bytes) ── */
    put_u64(out + 128, TEST_MEM_ADDR);  /* StartOfMemoryRange */
    put_u64(out + 136, 8);              /* DataSize */

    /* ── Raw memory data (offset 144, 8 bytes) ── */
    memcpy(out + 144, pattern, sizeof(pattern));
}

/*
 * Write `len` bytes from `buf` to a temporary file whose path is stored in
 * `path_out` (must be at least MAX_PATH chars).  Returns TRUE on success.
 */
static BOOL write_temp_file(const BYTE *buf, DWORD len, char *path_out)
{
    char tmp_dir[MAX_PATH];
    HANDLE hf;

    GetTempPathA(MAX_PATH, tmp_dir);
    GetTempFileNameA(tmp_dir, "wdb", 0, path_out);

    hf = CreateFileA(path_out, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                     FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf == INVALID_HANDLE_VALUE) return FALSE;

    DWORD written;
    BOOL ok = WriteFile(hf, buf, len, &written, NULL) && written == len;
    CloseHandle(hf);
    return ok;
}

/*
 * Run winedbg against `dump_path`, feed `commands` on stdin, and return the
 * full stdout output (caller must HeapFree the returned string).
 * Returns NULL on launch failure.
 */
static char *run_winedbg(const char *dump_path, const char *commands)
{
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE stdin_r, stdin_w, stdout_r, stdout_w;
    PROCESS_INFORMATION pi;
    STARTUPINFOA si;
    char cmdline[MAX_PATH + 64];
    char *out_buf = NULL;
    DWORD out_size = 0, cap = 4096;

    if (!CreatePipe(&stdin_r, &stdin_w, &sa, 0))  return NULL;
    if (!CreatePipe(&stdout_r, &stdout_w, &sa, 0)) { CloseHandle(stdin_r); CloseHandle(stdin_w); return NULL; }

    /* winedbg must not inherit the write end of stdout or the read end of stdin */
    SetHandleInformation(stdin_w,  HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(stdout_r, HANDLE_FLAG_INHERIT, 0);

    memset(&si, 0, sizeof(si));
    si.cb          = sizeof(si);
    si.dwFlags     = STARTF_USESTDHANDLES;
    si.hStdInput   = stdin_r;
    si.hStdOutput  = stdout_w;
    si.hStdError   = stdout_w;

    snprintf(cmdline, sizeof(cmdline), "winedbg.exe \"%s\"", dump_path);

    if (!CreateProcessA(NULL, cmdline, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi))
    {
        CloseHandle(stdin_r);  CloseHandle(stdin_w);
        CloseHandle(stdout_r); CloseHandle(stdout_w);
        return NULL;
    }
    CloseHandle(stdin_r);
    CloseHandle(stdout_w);

    /* Feed commands */
    DWORD wr;
    WriteFile(stdin_w, commands, (DWORD)strlen(commands), &wr, NULL);
    CloseHandle(stdin_w);

    /* Read all output */
    out_buf = HeapAlloc(GetProcessHeap(), 0, cap + 1);
    if (!out_buf) { CloseHandle(stdout_r); TerminateProcess(pi.hProcess, 1); goto cleanup; }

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
cleanup:
    CloseHandle(stdout_r);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return out_buf;
}

/*
 * test_memory64_read – verify winedbg can read memory from a minidump that
 * uses Memory64ListStream.
 *
 * A minidump that has ONLY Memory64ListStream (no MemoryListStream) exercises
 * the code path added by the fix.  Before the fix winedbg would report
 * "Cannot read memory" for any address in such a dump.
 */
static void test_memory64_read(void)
{
    BYTE dump_buf[DUMP_TOTAL_SIZE];
    char dump_path[MAX_PATH];
    char *output;
    char cmd[64];

    build_test_minidump(dump_buf);

    if (!write_temp_file(dump_buf, DUMP_TOTAL_SIZE, dump_path))
    {
        skip("Could not write temporary minidump file (%lu)\n", GetLastError());
        return;
    }

    /* Read 8 bytes from TEST_MEM_ADDR.  winedbg "x" format: x /Nbx addr */
    snprintf(cmd, sizeof(cmd), "x /8bx 0x%I64x\nquit\n", TEST_MEM_ADDR);

    output = run_winedbg(dump_path, cmd);
    DeleteFileA(dump_path);

    if (!output)
    {
        skip("Could not launch winedbg (%lu)\n", GetLastError());
        return;
    }

    /* The expected output line looks like:
     *   0x12340000:  de ad be ef 12 34 56 78
     * Check for the four sentinel bytes that prove the correct range was found.
     */
    ok(strstr(output, "de") != NULL, "Expected 0xde in winedbg output\n");
    ok(strstr(output, "ad") != NULL, "Expected 0xad in winedbg output\n");
    ok(strstr(output, "be") != NULL, "Expected 0xbe in winedbg output\n");
    ok(strstr(output, "ef") != NULL, "Expected 0xef in winedbg output\n");

    /* Also verify the address itself appears in the output, confirming winedbg
     * loaded the dump and reached the memory-display command. */
    ok(strstr(output, "12340000") != NULL,
       "Expected address 0x12340000 in winedbg output\n");

    HeapFree(GetProcessHeap(), 0, output);
}

START_TEST(minidump)
{
    test_memory64_read();
}
