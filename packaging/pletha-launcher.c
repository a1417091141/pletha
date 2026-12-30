/* pletha.exe launcher: runs the bundled Python on the pletha driver
 * script sitting next to this executable. Layout:
 *   pletha.exe  pletha  pletha-mcp  pletha-gui  vendor/  python/
 * If argv[0] contains "mcp" or "gui", the matching script runs. */
#include <windows.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    char exe[MAX_PATH];
    GetModuleFileNameA(NULL, exe, MAX_PATH);
    char *slash = strrchr(exe, '\\');
    if (slash) *slash = '\0';
    const char *script = "pletha";
    if (argc > 0 && strstr(argv[0], "mcp")) script = "pletha-mcp";
    if (argc > 0 && strstr(argv[0], "gui")) script = "pletha-gui";
    /* Build: "<dir>\python\python.exe" "<dir>\<script>" args... */
    char cmd[32768];
    int n = snprintf(cmd, sizeof(cmd), "\"%s\\python\\python.exe\" \"%s\\%s\"",
                     exe, exe, script);
    for (int i = 1; i < argc && n < (int)sizeof(cmd) - 2; i++) {
        n += snprintf(cmd + n, sizeof(cmd) - n, " \"%s\"", argv[i]);
    }
    STARTUPINFOA si = {sizeof(si)};
    PROCESS_INFORMATION pi;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL,
                        &si, &pi)) {
        fprintf(stderr, "pletha: cannot start bundled python (%lu)\n",
                GetLastError());
        return 1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    return (int)code;
}
