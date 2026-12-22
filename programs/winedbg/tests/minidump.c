/*
 * winedbg minidump tests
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

#define MDMP_SIGNATURE  0x504D444DU  /* "MDMP" */
#define MDMP_VERSION    0x0000A793U

static void put_u16(BYTE *buf, WORD v)  { buf[0]=(BYTE)v; buf[1]=(BYTE)(v>>8); }

static void put_u32(BYTE *buf, DWORD v)
{
    buf[0]=(BYTE)v; buf[1]=(BYTE)(v>>8);
    buf[2]=(BYTE)(v>>16); buf[3]=(BYTE)(v>>24);
}

static void put_u64(BYTE *buf, UINT64 v)
{
    put_u32(buf,(DWORD)v); put_u32(buf+4,(DWORD)(v>>32));
}

static BOOL write_temp_file(const BYTE *buf, DWORD len, char *path_out)
{
    char tmp_dir[MAX_PATH];
    HANDLE hf;
    DWORD written;
    BOOL success;
    DWORD length;

    length = GetTempPathA(ARRAY_SIZE(tmp_dir), tmp_dir);
    if (!length || length >= ARRAY_SIZE(tmp_dir) || !GetTempFileNameA(tmp_dir, "wdb", 0, path_out))
        return FALSE;
    hf = CreateFileA(path_out, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                     FILE_ATTRIBUTE_NORMAL, NULL);
    success = hf != INVALID_HANDLE_VALUE && WriteFile(hf, buf, len, &written, NULL) && written == len;
    if (hf != INVALID_HANDLE_VALUE) CloseHandle(hf);
    if (!success) DeleteFileA(path_out);
    return success;
}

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
    { CloseHandle(stdin_r); CloseHandle(stdin_w); return NULL; }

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

    if (commands) { DWORD wr; WriteFile(stdin_w, commands, (DWORD)strlen(commands), &wr, NULL); }
    CloseHandle(stdin_w);

    out_buf = HeapAlloc(GetProcessHeap(), 0, cap + 1);
    if (!out_buf) { TerminateProcess(pi.hProcess, 1); goto cleanup; }

    for (;;)
    {
        char tmp[1024]; DWORD rd;
        if (!ReadFile(stdout_r, tmp, sizeof(tmp), &rd, NULL) || !rd) break;
        if (rd > cap - out_size)
        {
            char *nb;
            if (cap > MAXDWORD / 2 || !(nb = HeapReAlloc(GetProcessHeap(), 0, out_buf, cap * 2 + 1)))
            {
                ok(0, "Failed to grow debugger output buffer.\n");
                HeapFree(GetProcessHeap(), 0, out_buf);
                TerminateProcess(pi.hProcess, 1);
                out_buf = NULL;
                goto cleanup;
            }
            cap *= 2;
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
 * test_memory64_read - verify winedbg can read memory from a minidump that
 * uses Memory64ListStream.
 *
 * Synthetic minidump layout (152 bytes):
 *
 *   Offset  Size  Contents
 *   ------  ----  --------
 *        0    32  MINIDUMP_HEADER
 *       32    12  MINIDUMP_DIRECTORY[0] - SystemInfoStream (AMD64 / Win10)
 *       44    12  MINIDUMP_DIRECTORY[1] - Memory64ListStream
 *       56    56  MINIDUMP_SYSTEM_INFO
 *      112     8  MINIDUMP_MEMORY64_LIST.NumberOfMemoryRanges = 1
 *      120     8  MINIDUMP_MEMORY64_LIST.BaseRva = 144
 *      128    16  MINIDUMP_MEMORY_DESCRIPTOR64[0] (addr=0x12340000, size=8)
 *      144     8  Raw memory: DE AD BE EF 12 34 56 78
 *
 * The dump has NO MemoryListStream, so any successful read must use the
 * Memory64ListStream path added by the fix.
 */

#define TEST_MEM_ADDR    0x12340000ULL
#define MEM64_DUMP_SIZE  152

static void build_memory64_dump(BYTE *out)
{
    static const BYTE pattern[] = { 0xDE, 0xAD, 0xBE, 0xEF, 0x12, 0x34, 0x56, 0x78 };

    memset(out, 0, MEM64_DUMP_SIZE);

    put_u32(out+ 0, MDMP_SIGNATURE);
    put_u32(out+ 4, MDMP_VERSION|(1u<<16));
    put_u32(out+ 8, 2);   put_u32(out+12, 32);   put_u64(out+24, 1);

    put_u32(out+32, SystemInfoStream);   put_u32(out+36, 56);  put_u32(out+40, 56);
    put_u32(out+44, Memory64ListStream); put_u32(out+48, 32);  put_u32(out+52, 112);

    /* MINIDUMP_SYSTEM_INFO: AMD64 / Win10 */
    put_u16(out+56, 9);  put_u16(out+58, 6);
    out[62]=1; out[63]=1;
    put_u32(out+64, 10); put_u32(out+68, 0); put_u32(out+72, 19041);
    put_u32(out+76, 2);

    /* MINIDUMP_MEMORY64_LIST */
    put_u64(out+112, 1); put_u64(out+120, 144);

    /* MINIDUMP_MEMORY_DESCRIPTOR64[0] */
    put_u64(out+128, TEST_MEM_ADDR); put_u64(out+136, 8);

    memcpy(out+144, pattern, sizeof(pattern));
}

static void test_memory64_read(void)
{
    BYTE dump_buf[MEM64_DUMP_SIZE];
    char dump_path[MAX_PATH], cmd[64], *output;

    build_memory64_dump(dump_buf);

    if (!write_temp_file(dump_buf, MEM64_DUMP_SIZE, dump_path))
    { skip("Could not write temp minidump (%lu)\n", GetLastError()); return; }

    snprintf(cmd, sizeof(cmd), "x /8bx 0x%I64x\nquit\n", TEST_MEM_ADDR);
    output = run_winedbg(dump_path, cmd, NULL);
    DeleteFileA(dump_path);

    if (!output) { skip("Could not launch winedbg (%lu)\n", GetLastError()); return; }

    ok(strstr(output, "de") != NULL, "Expected 0xde in output\n");
    ok(strstr(output, "ad") != NULL, "Expected 0xad in output\n");
    ok(strstr(output, "be") != NULL, "Expected 0xbe in output\n");
    ok(strstr(output, "ef") != NULL, "Expected 0xef in output\n");
    ok(strstr(output, "12340000") != NULL, "Expected address 0x12340000 in output\n");

    HeapFree(GetProcessHeap(), 0, output);
}

/*
 * test_incompatible_machine - verify winedbg exits with a non-zero status and
 * does NOT enter the interactive prompt when the minidump machine type is
 * incompatible with the host.
 *
 * Synthetic minidump (100 bytes): one stream, SystemInfoStream with
 * ProcessorArchitecture=ARM (5).  ARM is not mapped to a machine constant in
 * minidump_do_reload(), leaving machine=IMAGE_FILE_MACHINE_UNKNOWN, which
 * triggers the incompatibility check on all host CPUs.
 *
 * Before the fix minidump_do_reload() returned FALSE (== start_ok == 0), so
 * winedbg silently continued into the interactive loop.  After the fix it
 * returns start_error_init and main() exits with -1.
 */

#define INCOMPAT_DUMP_SIZE 100

static void build_incompatible_dump(BYTE *out, WORD proc_arch)
{
    memset(out, 0, INCOMPAT_DUMP_SIZE);

    put_u32(out+ 0, MDMP_SIGNATURE);
    put_u32(out+ 4, MDMP_VERSION|(1u<<16));
    put_u32(out+ 8, 1); put_u32(out+12, 32); put_u64(out+24, 1);

    put_u32(out+32, SystemInfoStream); put_u32(out+36, 56); put_u32(out+40, 44);

    put_u16(out+44, proc_arch); put_u16(out+46, 6);
    out[50]=1; out[51]=1;
    put_u32(out+52, 10); put_u32(out+56, 0); put_u32(out+60, 19041);
    put_u32(out+64, 2);
}

static void test_incompatible_machine(void)
{
    BYTE dump_buf[INCOMPAT_DUMP_SIZE];
    char dump_path[MAX_PATH], *output;
    DWORD exit_code = 0;

    build_incompatible_dump(dump_buf, 5 /* PROCESSOR_ARCHITECTURE_ARM */);

    if (!write_temp_file(dump_buf, INCOMPAT_DUMP_SIZE, dump_path))
    { skip("Could not write temp minidump (%lu)\n", GetLastError()); return; }

    output = run_winedbg(dump_path, "quit\n", &exit_code);
    DeleteFileA(dump_path);

    if (!output) { skip("Could not launch winedbg (%lu)\n", GetLastError()); return; }

    ok(strstr(output, "incompatible") != NULL || strstr(output, "Cannot reload") != NULL,
       "Expected incompatible-machine error; got:\n%s\n", output);
    ok(exit_code != 0,
       "winedbg should exit non-zero for incompatible machine (got %lu)\n", exit_code);
    ok(strstr(output, "Wine-dbg>") == NULL,
       "winedbg must not reach interactive prompt for incompatible machine\n");

    HeapFree(GetProcessHeap(), 0, output);
}

START_TEST(minidump)
{
    test_memory64_read();
    test_incompatible_machine();
}
