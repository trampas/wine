/* Measure CreateProcess separately from the child's work and exit. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int compare_times(const void *a, const void *b)
{
    double lhs = *(const double *)a, rhs = *(const double *)b;
    return (lhs > rhs) - (lhs < rhs);
}

int main(int argc, char **argv)
{
    char path[MAX_PATH], cwd[MAX_PATH], command[MAX_PATH + 32], value[32];
    LARGE_INTEGER freq, start, stop;
    STARTUPINFOA si = {0};
    PROCESS_INFORMATION pi;
    double times[13];
    unsigned int i, mb;
    DWORD code, len;

    if (argc > 1)
    {
        if (argc != 3 || strcmp(argv[1], "child") || strcmp(argv[2], "two words")) return 1;
        if (!GetCurrentDirectoryA(sizeof(cwd), cwd) || lstrcmpiA(cwd, "C:\\windows")) return 2;
        return !GetEnvironmentVariableA("SPAWN_CHECK", value, sizeof(value)) || strcmp(value, "ok");
    }
    si.cb = sizeof(si);
    len = GetModuleFileNameA(NULL, path, sizeof(path));
    if (!len || len == sizeof(path) || !SetEnvironmentVariableA("SPAWN_CHECK", "ok")) return 3;
    QueryPerformanceFrequency(&freq);

    for (mb = 0; mb <= 512; mb += 512)
    {
        SIZE_T size = (SIZE_T)mb * 1024 * 1024, offset;
        volatile char *pages = NULL;

        if (size)
        {
            pages = VirtualAlloc(NULL, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!pages) return 4;
            for (offset = 0; offset < size; offset += 4096) pages[offset] = 1;
        }
        for (i = 0; i < ARRAYSIZE(times); ++i)
        {
            snprintf(command, sizeof(command), "\"%s\" child \"two words\"", path);
            QueryPerformanceCounter(&start);
            if (!CreateProcessA(NULL, command, NULL, NULL, FALSE, CREATE_SUSPENDED,
                    NULL, "C:\\windows", &si, &pi)) return 5;
            QueryPerformanceCounter(&stop);
            times[i] = 1000.0 * (stop.QuadPart - start.QuadPart) / freq.QuadPart;
            if (ResumeThread(pi.hThread) != 1 || WaitForSingleObject(pi.hProcess, 5000) != WAIT_OBJECT_0
                    || !GetExitCodeProcess(pi.hProcess, &code) || code) return 6;
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        if (pages) VirtualFree((void *)pages, 0, MEM_RELEASE);
        qsort(times, ARRAYSIZE(times), sizeof(*times), compare_times);
        printf("%u MiB parent, median %.3f ms over %u launches\n", mb,
                times[ARRAYSIZE(times) / 2], (unsigned int)ARRAYSIZE(times));
    }
    return 0;
}
