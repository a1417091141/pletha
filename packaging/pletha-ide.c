/* Pletha IDE: native Win32 GUI (no web). Pure C, Unicode.
   Build: zig cc -target x86_64-windows-gnu -O2 -s -o PlethaIDE.exe \
          pletha-ide.c -Wl,--subsystem,windows -lcomctl32 -lcomdlg32 -lshell32
   Expects pletha.exe in the same directory. */
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
#include <shellapi.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define ID_NEW 101
#define ID_OPEN 102
#define ID_SAVE 103
#define ID_SAVEAS 104
#define ID_EXIT 105
#define ID_CHECK 106
#define ID_BUILD 107
#define ID_RUN 108
#define ID_ABOUT 109
#define ID_EXAMPLES 110
#define ID_INSERT 111
#define ID_RELEASE 112
#define ID_GUIPROG 113
#define ID_EDITOR 114
#define ID_OUTPUT 115
#define ID_STATUS 116
#define WM_APP_DONE (WM_APP + 1)
#define ID_SIDEBAR 120
#define ID_TAB 121
#define ID_GUTTER 122
#define ID_PANELHDR 123
#define ID_SIDEHDR 124
#define ID_ACT1 125
#define ID_ACT2 126
#define ID_ACT3 127
#define ID_ACT4 128
#define TIMER_HL 1
#define TIMER_POS 2

static HWND g_main, g_editor, g_output, g_status;
static HWND g_examples, g_insert, g_release, g_guiprog;
static HWND g_sidebar, g_tab, g_gutter, g_panelhdr, g_sidehdr;
static HWND g_act[4];
static int g_sidebar_on = 1;
static HFONT g_mono, g_ui;
static void highlight(void);
static wchar_t g_exedir[MAX_PATH];
static wchar_t g_curfile[MAX_PATH] = L"";
static wchar_t g_example_paths[128][MAX_PATH];
static int g_example_count = 0;
static volatile LONG g_busy = 0;
/* VS Code-like dark theme */
#define COL_BG      RGB(30,30,30)
#define COL_BAR     RGB(37,37,38)
#define COL_PANEL   RGB(24,24,24)
#define COL_TEXT    RGB(212,212,212)
#define COL_DIM     RGB(150,150,150)
#define COL_ACCENT  RGB(0,122,204)
#define COL_GREEN   RGB(78,201,176)
static HBRUSH br_bg, br_bar, br_panel, br_accent;

static const wchar_t *TEMPLATES[] = {
    L"@lang c\nint ple_from_c(int x) {\n    return x + 1;\n}\n@end\n\n",
    L"@lang cpp\n#include <cstdio>\nint ple_from_cpp(int x) {\n    return x * 2;\n}\nint main() {\n    std::printf(\"hello from C++\\n\");\n    return 0;\n}\n@end\n\n",
    L"@lang python\ndef ple_from_python(x):\n    return x + 1\n@end\n\n",
    L"@lang js\nfunction ple_from_js(x) {\n    return x + 1;\n}\n@end\n\n",
    L"@lang lua\nfunction ple_from_lua(x)\n    return x + 1\nend\n@end\n\n",
    L"@lang zig\nexport fn ple_from_zig(x: i32) i32 {\n    return x + 1;\n}\n@end\n\n",
    L"@lang rust\n#[no_mangle]\npub extern \"C\" fn ple_from_rust(x: i32) -> i32 {\n    x + 1\n}\n@end\n\n",
    L"@lang go\n//export ple_from_go\nfunc ple_from_go(x C.int) C.int {\n    return x + 1\n}\n@end\n\n",
    L"@lang csharp\nusing System.Runtime.InteropServices;\npublic static class PlethaExports {\n    [UnmanagedCallersOnly(EntryPoint = \"ple_from_csharp\")]\n    public static int FromCSharp(int x) => x + 1;\n}\n@end\n\n",
};
static const wchar_t *TEMPLATE_NAMES[] = {
    L"插入 C", L"插入 C++", L"插入 Python", L"插入 JS", L"插入 Lua",
    L"插入 Zig", L"插入 Rust", L"插入 Go", L"插入 C#",
};

static const wchar_t *DEFAULT_SRC =
    L"// Pletha: 多种语言写在一个文件里，编译成一个程序\n"
    L"@lang c\n"
    L"int ple_add(int a, int b) { return a + b; }\n"
    L"@end\n\n"
    L"@lang python\n"
    L"def ple_square(x):\n"
    L"    return x * x\n"
    L"@end\n\n"
    L"@lang cpp\n"
    L"#include <cstdio>\n"
    L"int main() {\n"
    L"    std::printf(\"C: 20 + 22 = %d\\n\", ple_add(20, 22));\n"
    L"    std::printf(\"Python: 9 squared = %d\\n\", ple_square(9));\n"
    L"    return 0;\n"
    L"}\n"
    L"@end\n";

/* ---------- helpers ---------- */
static char *wide_to_utf8(const wchar_t *w, int *out_len) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *buf = malloc(n > 0 ? n : 1);
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w, -1, buf, n, NULL, NULL);
    if (out_len) *out_len = n > 0 ? n - 1 : 0;
    return buf;
}
static wchar_t *utf8_to_wide(const char *s, int len) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, len, NULL, 0);
    wchar_t *buf = malloc((n + 1) * sizeof(wchar_t));
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s, len, buf, n);
    buf[n] = 0;
    return buf;
}
/* EDIT controls want CRLF */
static wchar_t *to_crlf(const wchar_t *w) {
    size_t cap = wcslen(w) * 2 + 2, j = 0;
    wchar_t *out = malloc(cap * sizeof(wchar_t));
    for (size_t i = 0; w[i]; i++) {
        if (w[i] == L'\n' && (i == 0 || w[i-1] != L'\r')) out[j++] = L'\r';
        out[j++] = w[i];
    }
    out[j] = 0;
    return out;
}
static void set_status(const wchar_t *s) { SetWindowTextW(g_status, s); }
static void set_output(const wchar_t *s) {
    wchar_t *c = to_crlf(s);
    SetWindowTextW(g_output, c);
    free(c);
    SendMessageW(g_output, EM_SETSEL, (WPARAM)-1, (LPARAM)-1);
    SendMessageW(g_output, EM_SCROLLCARET, 0, 0);
}
static void update_title(void) {
    wchar_t t[MAX_PATH + 32];
    if (g_curfile[0]) {
        const wchar_t *base = wcsrchr(g_curfile, L'\\');
        wsprintfW(t, L"Pletha IDE - %s", base ? base + 1 : g_curfile);
    } else {
        lstrcpyW(t, L"Pletha IDE - 未命名.ple");
    }
    SetWindowTextW(g_main, t);
    if (g_tab) {
        wchar_t tab[MAX_PATH + 16];
        const wchar_t *base = g_curfile[0] ? wcsrchr(g_curfile, L'\\') : NULL;
        wsprintfW(tab, L"  %s   \u00d7", g_curfile[0] ? (base ? base + 1 : g_curfile) : L"\u672a\u547d\u540d.ple");
        SetWindowTextW(g_tab, tab);
    }
}
static int write_file_utf8(const wchar_t *path, const wchar_t *text) {
    int len; char *u = wide_to_utf8(text, &len);
    /* strip CR so .ple stays LF */
    char *clean = malloc(len + 1); int j = 0;
    for (int i = 0; i < len; i++) if (u[i] != '\r') clean[j++] = u[i];
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    int ok = 0;
    if (h != INVALID_HANDLE_VALUE) {
        DWORD wr; ok = WriteFile(h, clean, j, &wr, NULL) && (int)wr == j;
        CloseHandle(h);
    }
    free(u); free(clean);
    return ok;
}
static wchar_t *read_file_utf8(const wchar_t *path) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                           OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    DWORD size = GetFileSize(h, NULL);
    char *buf = malloc(size + 1); DWORD rd = 0;
    ReadFile(h, buf, size, &rd, NULL);
    CloseHandle(h);
    buf[rd] = 0;
    const char *p = buf; int len = rd;
    if (len >= 3 && (unsigned char)p[0] == 0xEF &&
        (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) {
        p += 3; len -= 3;
    }
    wchar_t *w = utf8_to_wide(p, len);
    free(buf);
    return w;
}
static void load_into_editor(const wchar_t *path) {
    wchar_t *w = read_file_utf8(path);
    if (!w) { set_status(L"打开失败"); return; }
    wchar_t *c = to_crlf(w);
    SetWindowTextW(g_editor, c);
    free(w); free(c);
    lstrcpynW(g_curfile, path, MAX_PATH);
    update_title();
    wchar_t s[MAX_PATH + 16];
    wsprintfW(s, L"已打开 %s", path);
    set_status(s);
    highlight();
}

/* ---------- build/run worker ---------- */
typedef struct {
    int action; /* 0 check, 1 build, 2 run */
    int release, guiprog;
    wchar_t *source;
} Job;
typedef struct {
    wchar_t *text;
    wchar_t status[256];
} Result;

/* run cmdline in exe dir, capture stdout+stderr (UTF-8), return wide text */
static wchar_t *capture(const wchar_t *cmdline, DWORD *exit_code) {
    SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE};
    HANDLE rd, wr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) { *exit_code = 1; return _wcsdup(L"管道创建失败"); }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si = {0};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr; si.hStdError = wr;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi = {0};
    wchar_t cmd[4096];
    lstrcpynW(cmd, cmdline, 4096);
    BOOL ok = CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW,
                             NULL, g_exedir, &si, &pi);
    CloseHandle(wr);
    if (!ok) {
        CloseHandle(rd);
        *exit_code = GetLastError();
        wchar_t msg[512];
        wsprintfW(msg, L"启动失败 (错误 %lu): %s\n请确认 pletha.exe 在本程序同目录。",
                  GetLastError(), cmdline);
        return _wcsdup(msg);
    }
    size_t cap = 65536, len = 0;
    char *buf = malloc(cap);
    char chunk[4096]; DWORD n;
    while (ReadFile(rd, chunk, sizeof(chunk), &n, NULL) && n > 0) {
        if (len + n + 1 > cap) { cap *= 2; buf = realloc(buf, cap); }
        memcpy(buf + len, chunk, n); len += n;
    }
    CloseHandle(rd);
    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, exit_code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    buf[len] = 0;
    wchar_t *w = utf8_to_wide(buf, (int)len);
    free(buf);
    return w;
}

static DWORD WINAPI worker(LPVOID arg) {
    Job *job = arg;
    Result *res = calloc(1, sizeof(Result));
    wchar_t src[MAX_PATH], app[MAX_PATH], cmd[4096];
    wsprintfW(src, L"%s\\ide_main.ple", g_exedir);
    wsprintfW(app, L"%s\\ide_app.exe", g_exedir);
    write_file_utf8(src, job->source);

    if (job->action == 0) {
        wsprintfW(cmd, L"\"%s\\pletha.exe\" ide_main.ple --check --auto-deps", g_exedir);
    } else {
        wsprintfW(cmd, L"\"%s\\pletha.exe\" ide_main.ple --auto-deps -o ide_app.exe%s%s",
                  g_exedir, job->release ? L" --release" : L"",
                  job->guiprog ? L" --gui" : L"");
    }
    DWORD code = 1;
    wchar_t *out = capture(cmd, &code);
    if (code != 0) {
        res->text = out;
        wsprintfW(res->status, L"失败 (退出码 %lu)", code);
        goto done;
    }
    if (job->action == 0) {
        res->text = out;
        lstrcpyW(res->status, L"检查通过 ✓");
        goto done;
    }
    {
        WIN32_FILE_ATTRIBUTE_DATA fad;
        double kb = 0;
        if (GetFileAttributesExW(app, GetFileExInfoStandard, &fad))
            kb = ((double)fad.nFileSizeHigh * 4294967296.0 + fad.nFileSizeLow) / 1024.0;
        if (job->action == 1) {
            res->text = out;
            wsprintfW(res->status, L"编译成功 ✓ ide_app.exe (%.1f KB)", kb);
            goto done;
        }
        /* run */
        if (job->guiprog) {
            ShellExecuteW(NULL, L"open", app, NULL, g_exedir, SW_SHOWNORMAL);
            res->text = out;
            wsprintfW(res->status, L"编译成功 ✓ GUI 程序已启动 (%.1f KB)", kb);
            goto done;
        }
        wchar_t runcmd[MAX_PATH + 8];
        wsprintfW(runcmd, L"\"%s\"", app);
        DWORD rcode = 0;
        wchar_t *rout = capture(runcmd, &rcode);
        size_t need = wcslen(out) + wcslen(rout) + 64;
        res->text = malloc(need * sizeof(wchar_t));
        wsprintfW(res->text, L"%s\n--- 运行输出 (退出码 %lu) ---\n%s", out, rcode, rout);
        free(out); free(rout);
        wsprintfW(res->status, L"编译并运行完成 ✓ (%.1f KB, 退出码 %lu)", kb, rcode);
    }
done:
    free(job->source); free(job);
    PostMessageW(g_main, WM_APP_DONE, 0, (LPARAM)res);
    return 0;
}

static void start_job(int action) {
    if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) {
        set_status(L"正在编译，请稍候…");
        return;
    }
    int len = GetWindowTextLengthW(g_editor);
    wchar_t *src = malloc((len + 1) * sizeof(wchar_t));
    GetWindowTextW(g_editor, src, len + 1);
    Job *job = calloc(1, sizeof(Job));
    job->action = action;
    job->release = SendMessageW(g_release, BM_GETCHECK, 0, 0) == BST_CHECKED;
    job->guiprog = SendMessageW(g_guiprog, BM_GETCHECK, 0, 0) == BST_CHECKED;
    job->source = src;
    set_status(action == 0 ? L"检查中…" : L"编译中…");
    set_output(L"");
    HANDLE th = CreateThread(NULL, 0, worker, job, 0, NULL);
    if (th) CloseHandle(th);
    else { InterlockedExchange(&g_busy, 0); free(src); free(job); }
}

/* ---------- file actions ---------- */
static const wchar_t FILTER[] = L"Pletha 源码 (*.ple)\0*.ple\0所有文件 (*.*)\0*.*\0";
static void do_open(void) {
    wchar_t path[MAX_PATH] = L"";
    OPENFILENAMEW ofn = {0};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_main;
    ofn.lpstrFilter = FILTER;
    ofn.lpstrFile = path; ofn.nMaxFile = MAX_PATH;
    ofn.lpstrInitialDir = g_exedir;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) load_into_editor(path);
}
static int do_save_as(void) {
    wchar_t path[MAX_PATH] = L"main.ple";
    OPENFILENAMEW ofn = {0};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_main;
    ofn.lpstrFilter = FILTER;
    ofn.lpstrFile = path; ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"ple";
    ofn.lpstrInitialDir = g_exedir;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&ofn)) return 0;
    lstrcpynW(g_curfile, path, MAX_PATH);
    return 1;
}
static void do_save(void) {
    if (!g_curfile[0] && !do_save_as()) return;
    int len = GetWindowTextLengthW(g_editor);
    wchar_t *src = malloc((len + 1) * sizeof(wchar_t));
    GetWindowTextW(g_editor, src, len + 1);
    if (write_file_utf8(g_curfile, src)) {
        wchar_t s[MAX_PATH + 16];
        wsprintfW(s, L"已保存 %s", g_curfile);
        set_status(s);
        update_title();
    } else set_status(L"保存失败");
    free(src);
}
static void do_new(void) {
    wchar_t *c = to_crlf(DEFAULT_SRC);
    SetWindowTextW(g_editor, c);
    free(c);
    g_curfile[0] = 0;
    update_title();
    set_status(L"新建文件");
    highlight();
}


/* ---- syntax highlight (RichEdit) ---- */
static void hl_range(int a, int b, COLORREF col, int bold) {
    CHARRANGE cr = {a, b};
    SendMessageW(g_editor, EM_EXSETSEL, 0, (LPARAM)&cr);
    CHARFORMAT2W cf = {0};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR | CFM_BOLD;
    cf.crTextColor = col;
    cf.dwEffects = bold ? CFE_BOLD : 0;
    SendMessageW(g_editor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
}
static int is_word(wchar_t c){ return (c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||(c>=L'0'&&c<=L'9')||c==L'_'; }
static void highlight(void) {
    int len = GetWindowTextLengthW(g_editor);
    if (len <= 0 || len > 400000) return;
    wchar_t *t = malloc((len + 1) * sizeof(wchar_t));
    GetWindowTextW(g_editor, t, len + 1);
    CHARRANGE sel; SendMessageW(g_editor, EM_EXGETSEL, 0, (LPARAM)&sel);
    SendMessageW(g_editor, WM_SETREDRAW, FALSE, 0);
    hl_range(0, len, RGB(212,212,212), 0);
    static const wchar_t *KW[] = {L"int",L"void",L"return",L"if",L"else",L"for",
      L"while",L"def",L"function",L"local",L"end",L"fn",L"pub",L"extern",L"func",
      L"class",L"static",L"const",L"let",L"var",L"import",L"from",L"include",
      L"double",L"bool",L"string",L"export",L"new",L"public",L"using",L"namespace",NULL};
    int i = 0;
    while (i < len) {
        wchar_t c = t[i];
        if (c == L'@' && i + 1 < len && is_word(t[i+1])) {
            int j = i + 1; while (j < len && is_word(t[j])) j++;
            hl_range(i, j, RGB(197,134,192), 1);
            /* language name after @lang */
            int k = j; while (k < len && t[k] == L' ') k++;
            int m = k; while (m < len && (is_word(t[m]) || t[m] == L'#' || t[m] == L'+')) m++;
            if (m > k) hl_range(k, m, RGB(78,201,176), 1);
            i = j; continue;
        }
        if ((c == L'/' && i + 1 < len && t[i+1] == L'/') || c == L'#') {
            int j = i; while (j < len && t[j] != L'\n') j++;
            if (c == L'#' && !(i + 1 < len && (t[i+1] == L' ' || t[i+1] == L'i' || t[i+1] == L'['))) { i++; continue; }
            hl_range(i, j, RGB(106,153,85), 0); i = j; continue;
        }
        if (c == L'"' || c == L'\'') {
            int j = i + 1;
            while (j < len && t[j] != c && t[j] != L'\n') { if (t[j] == L'\\') j++; j++; }
            if (j < len && t[j] == c) j++;
            hl_range(i, j, RGB(206,145,120), 0); i = j; continue;
        }
        if (c >= L'0' && c <= L'9') {
            int j = i; while (j < len && (is_word(t[j]) || t[j] == L'.')) j++;
            hl_range(i, j, RGB(181,206,168), 0); i = j; continue;
        }
        if (is_word(c) && !(c >= L'0' && c <= L'9')) {
            int j = i; while (j < len && is_word(t[j])) j++;
            int wlen = j - i;
            if (wlen > 4 && !wcsncmp(t + i, L"ple_", 4))
                hl_range(i, j, RGB(220,220,170), 0);
            else {
                for (int k = 0; KW[k]; k++)
                    if ((int)wcslen(KW[k]) == wlen && !wcsncmp(t + i, KW[k], wlen)) {
                        hl_range(i, j, RGB(86,156,214), 0); break;
                    }
            }
            i = j; continue;
        }
        i++;
    }
    SendMessageW(g_editor, EM_EXSETSEL, 0, (LPARAM)&sel);
    SendMessageW(g_editor, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_editor, NULL, FALSE);
    free(t);
}
static LRESULT CALLBACK GutterProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; HDC dc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);
        FillRect(dc, &rc, br_bg);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(133,133,133));
        SelectObject(dc, g_mono);
        int first = (int)SendMessageW(g_editor, EM_GETFIRSTVISIBLELINE, 0, 0);
        TEXTMETRICW tm; GetTextMetricsW(dc, &tm);
        int lh = tm.tmHeight + 2;
        for (int y = 2, ln = first + 1; y < rc.bottom; y += lh, ln++) {
            wchar_t num[16]; wsprintfW(num, L"%d", ln);
            RECT r = {0, y, rc.right - 8, y + lh};
            DrawTextW(dc, num, -1, &r, DT_RIGHT | DT_TOP);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* ---------- examples ---------- */
static void scan_examples(void) {
    g_example_count = 0;
    const wchar_t *patterns[2] = {L"%s\\examples\\*.ple", L"%s\\*.ple"};
    for (int p = 0; p < 2; p++) {
        wchar_t pat[MAX_PATH];
        wsprintfW(pat, patterns[p], g_exedir);
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(pat, &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (g_example_count >= 128) break;
            if (p == 0)
                wsprintfW(g_example_paths[g_example_count], L"%s\\examples\\%s",
                          g_exedir, fd.cFileName);
            else
                wsprintfW(g_example_paths[g_example_count], L"%s\\%s",
                          g_exedir, fd.cFileName);
            SendMessageW(g_examples, CB_ADDSTRING, 0, (LPARAM)fd.cFileName);
            if (g_sidebar) {
                wchar_t item[MAX_PATH + 8];
                wsprintfW(item, L"  %s", fd.cFileName);
                SendMessageW(g_sidebar, LB_ADDSTRING, 0, (LPARAM)item);
            }
            g_example_count++;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (g_example_count == 0)
        SendMessageW(g_examples, CB_ADDSTRING, 0, (LPARAM)L"(无示例)");
}

/* ---------- window ---------- */
static HWND mk_button(HWND parent, const wchar_t *text, int id, HINSTANCE hi) {
    return CreateWindowW(L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                         0, 0, 10, 10, parent, (HMENU)(INT_PTR)id, hi, NULL);
}
static void layout(HWND hwnd) {
    RECT rc; GetClientRect(hwnd, &rc);
    int W = rc.right, H = rc.bottom;
    const int status_h = 24, act_w = 48;
    int side_w = g_sidebar_on ? 220 : 0;
    int x0 = act_w + side_w;
    /* activity bar */
    for (int i = 0; i < 4; i++)
        if (g_act[i]) MoveWindow(g_act[i], 0, i * 52, act_w, 52, TRUE);
    /* sidebar */
    if (g_sidehdr) MoveWindow(g_sidehdr, act_w, 0, side_w, 34, TRUE);
    if (g_sidebar) MoveWindow(g_sidebar, act_w, 34, side_w, H - status_h - 34, TRUE);
    /* tab bar + toolbar row */
    if (g_tab) MoveWindow(g_tab, x0, 0, 220, 35, TRUE);
    int x = x0 + 228, y = 4;
    /* concise: only insert + run + options in the tab row;
       new/open/save/check/build live in menus + shortcuts */
    MoveWindow(GetDlgItem(hwnd, ID_NEW), -500, -500, 10, 10, FALSE);
    MoveWindow(GetDlgItem(hwnd, ID_OPEN), -500, -500, 10, 10, FALSE);
    MoveWindow(GetDlgItem(hwnd, ID_SAVE), -500, -500, 10, 10, FALSE);
    MoveWindow(GetDlgItem(hwnd, ID_CHECK), -500, -500, 10, 10, FALSE);
    MoveWindow(GetDlgItem(hwnd, ID_BUILD), -500, -500, 10, 10, FALSE);
    struct { HWND h; int w; } items[] = {
        {g_insert, 104}, {GetDlgItem(hwnd, ID_RUN), 76},
        {g_release, 72}, {g_guiprog, 88},
    };
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
        if (!items[i].h) continue;
        int h = items[i].h == g_insert ? 220 : 27;
        MoveWindow(items[i].h, x, y, items[i].w, h, TRUE);
        x += items[i].w + 6;
    }
    if (g_examples) MoveWindow(g_examples, -500, -500, 10, 10, FALSE);
    int ed_top = 35, panel_h = (H - status_h - ed_top) * 32 / 100;
    int ed_h = H - status_h - ed_top - panel_h - 28;
    if (g_gutter) MoveWindow(g_gutter, x0, ed_top, 52, ed_h, TRUE);
    MoveWindow(g_editor, x0 + 52, ed_top, W - x0 - 52, ed_h, TRUE);
    if (g_panelhdr) MoveWindow(g_panelhdr, x0, ed_top + ed_h, W - x0, 28, TRUE);
    MoveWindow(g_output, x0, ed_top + ed_h + 28, W - x0, panel_h, TRUE);
    MoveWindow(g_status, 0, H - status_h, W, status_h, TRUE);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hi = ((CREATESTRUCTW *)lp)->hInstance;
        g_ui = CreateFontW(-14,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,
            CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
        br_bg = CreateSolidBrush(COL_BG);
        br_bar = CreateSolidBrush(COL_BAR);
        br_panel = CreateSolidBrush(COL_PANEL);
        br_accent = CreateSolidBrush(COL_ACCENT);
        /* dark title bar (Win10 1809+/Win11) */
        HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
        if (dwm) {
            typedef HRESULT (WINAPI *PFN)(HWND,DWORD,LPCVOID,DWORD);
            PFN set_attr = (PFN)GetProcAddress(dwm, "DwmSetWindowAttribute");
            if (set_attr) { BOOL dark = TRUE; set_attr(hwnd, 20, &dark, sizeof(dark)); }
        }
        g_mono = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0,
            DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH,
            L"Cascadia Code");
        struct { const wchar_t *t; int id; } btns[] = {
            {L"新建", ID_NEW}, {L"打开", ID_OPEN}, {L"保存", ID_SAVE},
            {L"检查", ID_CHECK}, {L"编译", ID_BUILD}, {L"▶ 运行", ID_RUN},
        };
        for (size_t i = 0; i < sizeof(btns) / sizeof(btns[0]); i++) {
            HWND b = mk_button(hwnd, btns[i].t, btns[i].id, hi);
            SendMessageW(b, WM_SETFONT, (WPARAM)g_ui, TRUE);
        }
        g_examples = CreateWindowW(L"COMBOBOX", L"示例",
            WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
            0, 0, 10, 200, hwnd, (HMENU)ID_EXAMPLES, hi, NULL);
        g_insert = CreateWindowW(L"COMBOBOX", L"插入语言",
            WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
            0, 0, 10, 200, hwnd, (HMENU)ID_INSERT, hi, NULL);
        for (int i = 0; i < 9; i++)
            SendMessageW(g_insert, CB_ADDSTRING, 0, (LPARAM)TEMPLATE_NAMES[i]);
        g_release = CreateWindowW(L"BUTTON", L"release",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
            0, 0, 10, 10, hwnd, (HMENU)ID_RELEASE, hi, NULL);
        SendMessageW(g_release, BM_SETCHECK, BST_CHECKED, 0);
        g_guiprog = CreateWindowW(L"BUTTON", L"GUI 程序",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
            0, 0, 10, 10, hwnd, (HMENU)ID_GUIPROG, hi, NULL);
        HWND ctrls[] = {g_examples, g_insert, g_release, g_guiprog};
        for (int i = 0; i < 4; i++)
            SendMessageW(ctrls[i], WM_SETFONT, (WPARAM)g_ui, TRUE);

        LoadLibraryW(L"msftedit.dll");
        g_editor = CreateWindowExW(0, L"RICHEDIT50W", L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
            ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN,
            0, 0, 10, 10, hwnd, (HMENU)ID_EDITOR, hi, NULL);
        SendMessageW(g_editor, WM_SETFONT, (WPARAM)g_mono, TRUE);
        SendMessageW(g_editor, EM_SETLIMITTEXT, 0, 0);
        g_output = CreateWindowExW(0, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL |
            ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
            0, 0, 10, 10, hwnd, (HMENU)ID_OUTPUT, hi, NULL);
        SendMessageW(g_output, WM_SETFONT, (WPARAM)g_mono, TRUE);
        g_status = CreateWindowW(L"STATIC", L"  Pletha · 就绪",
            WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
            0, 0, 10, 10, hwnd, (HMENU)ID_STATUS, hi, NULL);
        SendMessageW(g_status, WM_SETFONT, (WPARAM)g_ui, TRUE);

        /* VS Code chrome: activity bar, sidebar, tab, gutter, panel */
        const wchar_t *icons[4] = {L"\U0001F5C2", L"\U0001F50D", L"\u25B6", L"\U0001F9E9"};
        for (int i = 0; i < 4; i++) {
            g_act[i] = CreateWindowW(L"BUTTON", icons[i],
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10,
                hwnd, (HMENU)(INT_PTR)(ID_ACT1 + i), hi, NULL);
            HFONT ic = CreateFontW(-22,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,
                CLEARTYPE_QUALITY,0,L"Segoe UI Symbol");
            SendMessageW(g_act[i], WM_SETFONT, (WPARAM)ic, TRUE);
        }
        g_sidehdr = CreateWindowW(L"STATIC", L"  \u8d44\u6e90\u7ba1\u7406\u5668",
            WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
            0, 0, 10, 10, hwnd, (HMENU)ID_SIDEHDR, hi, NULL);
        SendMessageW(g_sidehdr, WM_SETFONT, (WPARAM)g_ui, TRUE);
        g_sidebar = CreateWindowW(L"LISTBOX", NULL,
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
            0, 0, 10, 10, hwnd, (HMENU)ID_SIDEBAR, hi, NULL);
        SendMessageW(g_sidebar, WM_SETFONT, (WPARAM)g_ui, TRUE);
        SendMessageW(g_sidebar, LB_SETITEMHEIGHT, 0, 24);
        g_tab = CreateWindowW(L"STATIC", L"  chain.ple   \u00d7",
            WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
            0, 0, 10, 10, hwnd, (HMENU)ID_TAB, hi, NULL);
        SendMessageW(g_tab, WM_SETFONT, (WPARAM)g_ui, TRUE);
        WNDCLASSW gw = {0};
        gw.lpfnWndProc = GutterProc;
        gw.hInstance = hi;
        gw.hbrBackground = br_bg;
        gw.lpszClassName = L"PlethaGutter";
        RegisterClassW(&gw);
        g_gutter = CreateWindowW(L"PlethaGutter", NULL, WS_CHILD | WS_VISIBLE,
            0, 0, 10, 10, hwnd, (HMENU)ID_GUTTER, hi, NULL);
        g_panelhdr = CreateWindowW(L"STATIC",
            L"  \u8f93\u51fa    \u95ee\u9898    \u7ec8\u7aef",
            WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
            0, 0, 10, 10, hwnd, (HMENU)ID_PANELHDR, hi, NULL);
        SendMessageW(g_panelhdr, WM_SETFONT, (WPARAM)g_ui, TRUE);
        SendMessageW(g_editor, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SCROLL);
        SendMessageW(g_editor, EM_SETBKGNDCOLOR, 0, COL_BG);
        SetTimer(hwnd, TIMER_POS, 300, NULL);
        scan_examples();
        do_new();
        set_output(L"Pletha IDE 就绪。写好代码后点「▶ 运行」：多种语言，一个文件，一个程序。");
        set_status(L"就绪");
        return 0;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, (HWND)lp == g_output ? COL_GREEN : COL_TEXT);
        SetBkColor(dc, COL_BG);
        return (LRESULT)br_bg;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        if ((HWND)lp == g_status) {
            SetTextColor(dc, RGB(255,255,255));
            SetBkColor(dc, COL_ACCENT);
            return (LRESULT)br_accent;
        }
        if ((HWND)lp == g_tab) {
            SetTextColor(dc, RGB(255,255,255));
            SetBkColor(dc, COL_BG);
            return (LRESULT)br_bg;
        }
        SetTextColor(dc, COL_DIM);
        SetBkColor(dc, COL_PANEL);
        return (LRESULT)br_panel;
    }
    case WM_CTLCOLORBTN: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, COL_TEXT);
        SetBkColor(dc, COL_BAR);
        return (LRESULT)br_bar;
    }
    case WM_CTLCOLORLISTBOX: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, COL_TEXT);
        SetBkColor(dc, RGB(37,37,38));
        return (LRESULT)br_bar;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *di = (DRAWITEMSTRUCT *)lp;
        int id = GetDlgCtrlID(di->hwndItem);
        BOOL pressed = di->itemState & ODS_SELECTED;
        COLORREF bg = (id >= ID_ACT1 && id <= ID_ACT4) ? RGB(51,51,51)
                    : id == ID_RUN ? RGB(0,122,204)
                    : pressed ? RGB(62,62,66) : RGB(45,45,48);
        HBRUSH br = CreateSolidBrush(bg);
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(70,70,74));
        HGDIOBJ ob = SelectObject(di->hDC, br);
        HGDIOBJ op = SelectObject(di->hDC, pen);
        RoundRect(di->hDC, di->rcItem.left, di->rcItem.top,
                  di->rcItem.right, di->rcItem.bottom, 6, 6);
        SelectObject(di->hDC, ob); SelectObject(di->hDC, op);
        DeleteObject(br); DeleteObject(pen);
        wchar_t text[64];
        GetWindowTextW(di->hwndItem, text, 64);
        SetBkMode(di->hDC, TRANSPARENT);
        SetTextColor(di->hDC, RGB(240,240,240));
        DrawTextW(di->hDC, text, -1, &di->rcItem,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return TRUE;
    }
    case WM_ERASEBKGND: {
        RECT rc; GetClientRect(hwnd, &rc);
        FillRect((HDC)wp, &rc, br_bar);
        return 1;
    }
    case WM_SIZE:
        layout(hwnd);
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        switch (id) {
        case ID_NEW: do_new(); break;
        case ID_OPEN: do_open(); break;
        case ID_SAVE: do_save(); break;
        case ID_SAVEAS: if (do_save_as()) do_save(); break;
        case ID_EXIT: DestroyWindow(hwnd); break;
        case ID_CHECK: start_job(0); break;
        case ID_BUILD: start_job(1); break;
        case ID_RUN: start_job(2); break;
        case ID_ABOUT:
            MessageBoxW(hwnd,
                L"Pletha IDE\n多种语言写在一个 .ple 文件里，编译成一个程序。\n"
                L"支持 C / C++ / Python / JS / Lua / Zig / Rust / Go / C#。\n"
                L"编译调用同目录的 pletha.exe。",
                L"关于 Pletha", MB_OK | MB_ICONINFORMATION);
            break;
        case ID_SIDEBAR:
            if (code == LBN_SELCHANGE) {
                int sel = (int)SendMessageW(g_sidebar, LB_GETCURSEL, 0, 0);
                if (sel >= 0 && sel < g_example_count)
                    load_into_editor(g_example_paths[sel]);
            }
            break;
        case ID_ACT1:
            g_sidebar_on = !g_sidebar_on;
            ShowWindow(g_sidebar, g_sidebar_on ? SW_SHOW : SW_HIDE);
            ShowWindow(g_sidehdr, g_sidebar_on ? SW_SHOW : SW_HIDE);
            layout(hwnd);
            break;
        case ID_ACT2: do_open(); break;
        case ID_ACT3: start_job(2); break;
        case ID_ACT4: {
            wchar_t cmd[MAX_PATH + 32];
            wsprintfW(cmd, L"\"%s\\pletha.exe\" ext list", g_exedir);
            DWORD ec; wchar_t *txt = capture(cmd, &ec);
            set_output(txt); free(txt);
            set_status(L"扩展状态");
            break;
        }
        case ID_EXAMPLES:
            if (code == CBN_SELCHANGE) {
                int sel = (int)SendMessageW(g_examples, CB_GETCURSEL, 0, 0);
                if (sel >= 0 && sel < g_example_count)
                    load_into_editor(g_example_paths[sel]);
            }
            break;
        case ID_INSERT:
            if (code == CBN_SELCHANGE) {
                int sel = (int)SendMessageW(g_insert, CB_GETCURSEL, 0, 0);
                if (sel >= 0 && sel < 9) {
                    wchar_t *c = to_crlf(TEMPLATES[sel]);
                    SetFocus(g_editor);
                    SendMessageW(g_editor, EM_REPLACESEL, TRUE, (LPARAM)c);
                    free(c);
                }
                SendMessageW(g_insert, CB_SETCURSEL, (WPARAM)-1, 0);
            }
            break;
        }
        return 0;
    }
    case WM_NOTIFY: {
        NMHDR *nm = (NMHDR *)lp;
        if (nm->hwndFrom == g_editor &&
            (nm->code == EN_CHANGE || nm->code == EN_VSCROLL)) {
            if (nm->code == EN_CHANGE) {
                KillTimer(hwnd, TIMER_HL);
                SetTimer(hwnd, TIMER_HL, 350, NULL);
            }
            if (g_gutter) InvalidateRect(g_gutter, NULL, FALSE);
        }
        return 0;
    }
    case WM_TIMER:
        if (wp == TIMER_HL) { KillTimer(hwnd, TIMER_HL); highlight(); }
        if (wp == TIMER_POS && g_editor) {
            CHARRANGE sel; SendMessageW(g_editor, EM_EXGETSEL, 0, (LPARAM)&sel);
            int line = (int)SendMessageW(g_editor, EM_EXLINEFROMCHAR, 0, sel.cpMin);
            int col = sel.cpMin - (int)SendMessageW(g_editor, EM_LINEINDEX, line, 0);
            wchar_t cur[128];
            GetWindowTextW(g_status, cur, 128);
            wchar_t *bar = wcsstr(cur, L"  Ln ");
            if (bar) *bar = 0;
            wchar_t out[256];
            wsprintfW(out, L"%s  Ln %d, Col %d    UTF-8    Pletha", cur, line + 1, col + 1);
            SetWindowTextW(g_status, out);
            if (g_gutter) InvalidateRect(g_gutter, NULL, FALSE);
        }
        return 0;
    case WM_APP_DONE: {
        Result *res = (Result *)lp;
        InterlockedExchange(&g_busy, 0);
        set_output(res->text ? res->text : L"");
        set_status(res->status);
        free(res->text); free(res);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE prev, LPSTR cmd, int show) {
    (void)prev; (void)cmd;
    SetEnvironmentVariableW(L"PYTHONUTF8", L"1");
    SetEnvironmentVariableW(L"PYTHONIOENCODING", L"utf-8");
    GetModuleFileNameW(NULL, g_exedir, MAX_PATH);
    wchar_t *slash = wcsrchr(g_exedir, L'\\');
    if (slash) *slash = 0;

    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    HMENU menu = CreateMenu();
    HMENU file = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, ID_NEW, L"新建(&N)");
    AppendMenuW(file, MF_STRING, ID_OPEN, L"打开 .ple(&O)...");
    AppendMenuW(file, MF_STRING, ID_SAVE, L"保存(&S)");
    AppendMenuW(file, MF_STRING, ID_SAVEAS, L"另存为(&A)...");
    AppendMenuW(file, MF_SEPARATOR, 0, NULL);
    AppendMenuW(file, MF_STRING, ID_EXIT, L"退出(&X)");
    HMENU run = CreatePopupMenu();
    AppendMenuW(run, MF_STRING, ID_CHECK, L"检查(&C)");
    AppendMenuW(run, MF_STRING, ID_BUILD, L"编译(&B)");
    AppendMenuW(run, MF_STRING, ID_RUN, L"编译并运行(&R)");
    HMENU help = CreatePopupMenu();
    AppendMenuW(help, MF_STRING, ID_ABOUT, L"关于(&A)");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)file, L"文件(&F)");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)run, L"运行(&R)");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)help, L"帮助(&H)");

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(30,30,30));
    wc.lpszClassName = L"PlethaIDE";
    RegisterClassW(&wc);

    g_main = CreateWindowW(L"PlethaIDE", L"Pletha IDE",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1080, 760,
        NULL, menu, hi, NULL);
    if (!g_main) return 1;
    ShowWindow(g_main, show);
    UpdateWindow(g_main);
    SetFocus(g_editor);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(g_main, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    return (int)m.wParam;
}
