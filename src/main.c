/*
 * Markdown Reader - minimalist Markdown editor for Windows.
 * Pure C + Win32 + RichEdit (Msftedit.dll). No external dependencies.
 *
 * Opens the .md already formatted (Markdown -> RTF). The "Edit" button switches to
 * the raw, editable text ("View" switches back). Ctrl+O opens, Ctrl+S saves.
 */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <richedit.h>
#include <commdlg.h>
#include <shellapi.h>
#include <commctrl.h>
#include <winreg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <wchar.h>
#include <wctype.h>

#ifndef MSFTEDIT_CLASS
#define MSFTEDIT_CLASS L"RICHEDIT50W"
#endif

#define APP_NAME L"Markdown Reader"
#define PATHMAX 2048
enum { ID_TOGGLE = 101, ID_OPEN, ID_SAVE, ID_THEME, ID_EDIT = 200 };
enum { ENC_UTF8, ENC_UTF8BOM, ENC_UTF16, ENC_ANSI };

/* ------------------------------------------------------------------ */
/* global state                                                         */
/* ------------------------------------------------------------------ */
static HINSTANCE g_inst;
static HWND g_wnd, g_re, g_btnToggle, g_btnOpen, g_btnSave, g_btnTheme, g_tip;
static HFONT g_fUi, g_fBold, g_fIcon, g_fSmall;
static int g_dpi = 96;
static wchar_t g_path[PATHMAX], g_dir[PATHMAX];
static wchar_t *g_src;              /* Markdown text (lines separated by \n) */
static int g_edit, g_dirty, g_loading, g_crlf = 1, g_enc = ENC_UTF8;
static int g_widthdep, g_renderW, g_inSizeMove, g_wasMax;
static int g_dark, g_themeOverride; /* current theme (1 = dark); manual toggle wins over the OS */
static WNDPROC g_reProc;
#ifndef SES_HIDEGRIDLINES
#define SES_HIDEGRIDLINES 0x00020000
#endif
#ifndef EM_GETUNDONAME
#define EM_GETUNDONAME (WM_USER + 86)
#endif

/* ------------------------------------------------------------------ */
/* theme palette                                                        */
/* index 0 = light (exact baseline colors), index 1 = dark (GitHub)     */
/* ------------------------------------------------------------------ */
/* RTF document color roles = \colortbl slots 1..19 (one semantic source). */
#define RTF_TEXT 1
#define RTF_LINK 2
#define RTF_CODE 3
#define RTF_CODE_BG 4
#define RTF_MUTED 5
#define RTF_BORDER 6
#define RTF_TABLE_HEAD 7
#define RTF_HIGHLIGHT 8
#define RTF_RULE 9
#define RTF_QUOTE_BAR 10
#define RTF_GREEN 11
#define RTF_CODE_INLINE_BG 12
#define RTF_HEADING 13
#define RTF_ZEBRA 14
#define RTF_NOTE 15
#define RTF_TIP 16
#define RTF_IMPORTANT 17
#define RTF_WARNING 18
#define RTF_CAUTION 19
#define RTF_ROLE_COUNT 19
#define RTF_STR_(x) #x
#define RTF_STR(x) RTF_STR_(x)

typedef struct {
  COLORREF re_bg, re_fg;                                  /* RichEdit canvas / Edit-mode text */
  COLORREF bar_bg, bar_sep;                               /* top + formatting bar, separators */
  COLORREF neu_bg, neu_hot_bg, neu_sel_bg;                /* neutral buttons (Theme, Open, clean Save) */
  COLORREF neu_bd, neu_hot_bd, neu_sel_bd, neu_fg, neu_hint;
  COLORREF save_bg, save_hot_bg, save_sel_bg;             /* dirty Save button */
  COLORREF save_bd, save_hot_bd, save_sel_bd, save_fg, save_hint;
  COLORREF edit_bg, edit_bd, edit_fg;                     /* ID_TOGGLE pill, edit mode */
  COLORREF view_bg, view_bd, view_fg;                     /* ID_TOGGLE pill, view mode */
  int pill_hot_bg, pill_hot_bd, pill_sel_bg, pill_sel_bd; /* pill state shade factors */
  COLORREF tool_bg, tool_hot, tool_sel;                   /* formatting toolbar buttons */
  COLORREF tool_bd, tool_bd_hot, tool_fg, mark_bg, clear_x;
  COLORREF doc[RTF_ROLE_COUNT + 1]; /* document roles; index 0 unused, 1..19 mirror \colortbl */
  int explicit_states;                                    /* 1 = use sel/hot fields, 0 = shade() */
} Theme;

static const Theme THEMES[2] = {
  { /* light: exact baseline colors; colored-button hover/press stays shade()-derived */
    .re_bg = RGB(255, 255, 255), .re_fg = RGB(31, 35, 40),
    .bar_bg = RGB(246, 248, 250), .bar_sep = RGB(208, 215, 222),
    .neu_bg = RGB(255, 255, 255), .neu_hot_bg = RGB(240, 244, 248), .neu_sel_bg = RGB(255, 255, 255),
    .neu_bd = RGB(208, 215, 222), .neu_hot_bd = RGB(175, 184, 193), .neu_sel_bd = RGB(208, 215, 222),
    .neu_fg = RGB(31, 35, 40), .neu_hint = RGB(110, 119, 129),
    .save_bg = RGB(9, 105, 218), .save_hot_bg = RGB(9, 105, 218), .save_sel_bg = RGB(9, 105, 218),
    .save_bd = RGB(9, 105, 218), .save_hot_bd = RGB(9, 105, 218), .save_sel_bd = RGB(9, 105, 218),
    .save_fg = RGB(255, 255, 255), .save_hint = RGB(205, 225, 250),
    .edit_bg = RGB(201, 223, 252), .edit_bd = RGB(143, 182, 238), .edit_fg = RGB(22, 76, 155),
    .view_bg = RGB(196, 235, 207), .view_bd = RGB(140, 204, 160), .view_fg = RGB(22, 100, 50),
    .pill_hot_bg = 93, .pill_hot_bd = 90, .pill_sel_bg = 88, .pill_sel_bd = 85,
    .tool_bg = RGB(255, 255, 255), .tool_hot = RGB(236, 241, 247), .tool_sel = RGB(222, 228, 235),
    .tool_bd = RGB(208, 215, 222), .tool_bd_hot = RGB(160, 172, 186),
    .tool_fg = RGB(31, 35, 40), .mark_bg = RGB(255, 226, 110), .clear_x = RGB(207, 34, 46),
    .doc[RTF_TEXT] = RGB(31, 35, 40), .doc[RTF_LINK] = RGB(9, 105, 218),
    .doc[RTF_CODE] = RGB(175, 30, 45), .doc[RTF_CODE_BG] = RGB(246, 248, 250),
    .doc[RTF_MUTED] = RGB(89, 99, 110), .doc[RTF_BORDER] = RGB(208, 215, 222),
    .doc[RTF_TABLE_HEAD] = RGB(234, 238, 242), .doc[RTF_HIGHLIGHT] = RGB(255, 232, 130),
    .doc[RTF_RULE] = RGB(200, 206, 214), .doc[RTF_QUOTE_BAR] = RGB(175, 184, 193),
    .doc[RTF_GREEN] = RGB(26, 127, 55), .doc[RTF_CODE_INLINE_BG] = RGB(239, 241, 243),
    .doc[RTF_HEADING] = RGB(13, 46, 92), .doc[RTF_ZEBRA] = RGB(248, 250, 251),
    .doc[RTF_NOTE] = RGB(9, 105, 218), .doc[RTF_TIP] = RGB(26, 127, 55),
    .doc[RTF_IMPORTANT] = RGB(130, 80, 223), .doc[RTF_WARNING] = RGB(154, 103, 0),
    .doc[RTF_CAUTION] = RGB(207, 34, 46),
    .explicit_states = 0,
  },
  { /* dark: GitHub Dark Default palette */
    .re_bg = RGB(13, 17, 23), .re_fg = RGB(230, 237, 243),
    .bar_bg = RGB(22, 27, 34), .bar_sep = RGB(48, 54, 61),
    .neu_bg = RGB(33, 38, 45), .neu_hot_bg = RGB(48, 54, 61), .neu_sel_bg = RGB(40, 46, 54),
    .neu_bd = RGB(48, 54, 61), .neu_hot_bd = RGB(110, 118, 129), .neu_sel_bd = RGB(139, 148, 158),
    .neu_fg = RGB(230, 237, 243), .neu_hint = RGB(139, 148, 158),
    .save_bg = RGB(31, 111, 235), .save_hot_bg = RGB(56, 139, 253), .save_sel_bg = RGB(23, 92, 200),
    .save_bd = RGB(56, 139, 253), .save_hot_bd = RGB(88, 166, 255), .save_sel_bd = RGB(56, 139, 253),
    .save_fg = RGB(255, 255, 255), .save_hint = RGB(201, 225, 255),
    .edit_bg = RGB(24, 48, 82), .edit_bd = RGB(56, 139, 253), .edit_fg = RGB(121, 192, 255),
    .view_bg = RGB(20, 54, 35), .view_bd = RGB(46, 160, 67), .view_fg = RGB(86, 211, 100),
    .pill_hot_bg = 125, .pill_hot_bd = 115, .pill_sel_bg = 85, .pill_sel_bd = 85,
    .tool_bg = RGB(33, 38, 45), .tool_hot = RGB(48, 54, 61), .tool_sel = RGB(40, 46, 54),
    .tool_bd = RGB(48, 54, 61), .tool_bd_hot = RGB(110, 118, 129),
    .tool_fg = RGB(230, 237, 243), .mark_bg = RGB(94, 74, 18), .clear_x = RGB(248, 81, 73),
    .doc[RTF_TEXT] = RGB(230, 237, 243), .doc[RTF_LINK] = RGB(88, 166, 255),
    .doc[RTF_CODE] = RGB(255, 123, 114), .doc[RTF_CODE_BG] = RGB(22, 27, 34),
    .doc[RTF_MUTED] = RGB(139, 148, 158), .doc[RTF_BORDER] = RGB(48, 54, 61),
    .doc[RTF_TABLE_HEAD] = RGB(28, 33, 40), .doc[RTF_HIGHLIGHT] = RGB(94, 74, 18),
    .doc[RTF_RULE] = RGB(61, 68, 77), .doc[RTF_QUOTE_BAR] = RGB(72, 79, 88),
    .doc[RTF_GREEN] = RGB(63, 185, 80), .doc[RTF_CODE_INLINE_BG] = RGB(33, 38, 45),
    .doc[RTF_HEADING] = RGB(121, 192, 255), .doc[RTF_ZEBRA] = RGB(22, 27, 34),
    .doc[RTF_NOTE] = RGB(88, 166, 255), .doc[RTF_TIP] = RGB(63, 185, 80),
    .doc[RTF_IMPORTANT] = RGB(163, 113, 247), .doc[RTF_WARNING] = RGB(210, 153, 34),
    .doc[RTF_CAUTION] = RGB(248, 81, 73),
    .explicit_states = 1,
  },
};

static const Theme *theme(void) { return &THEMES[g_dark ? 1 : 0]; }

#define S(x) MulDiv((x), g_dpi, 96)
#define BAR_H 52
#define BTN_H 36
#define MARGIN 30

/* ------------------------------------------------------------------ */
/* buffers                                                              */
/* ------------------------------------------------------------------ */
typedef struct { char *p; size_t n, cap; } Buf;
typedef struct { wchar_t *p; int n, cap; } WBuf;

static void oom(void) { MessageBoxW(NULL, L"Out of memory.", APP_NAME, MB_ICONERROR); ExitProcess(1); }

static void bgrow(Buf *b, size_t add) {
  if (b->n + add + 1 <= b->cap) return;
  size_t c = b->cap ? b->cap : (1 << 16);
  while (c < b->n + add + 1) c *= 2;
  char *np = (char *)realloc(b->p, c);
  if (!np) oom();
  b->p = np; b->cap = c;
}
static void bput(Buf *b, const char *s, size_t n) { bgrow(b, n); memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0; }
static void bs(Buf *b, const char *s) { bput(b, s, strlen(s)); }
static void bf(Buf *b, const char *fmt, ...) {
  char t[256]; va_list a; va_start(a, fmt); int k = vsnprintf(t, sizeof t, fmt, a); va_end(a);
  if (k > 0) bput(b, t, (size_t)k < sizeof t ? (size_t)k : sizeof t - 1);
}
/* one UTF-16 character as RTF */
static void bch(Buf *b, wchar_t c) {
  char t[16];
  if (c == '\\' || c == '{' || c == '}') { t[0] = '\\'; t[1] = (char)c; bput(b, t, 2); }
  else if (c >= 0x20 && c < 0x80) { t[0] = (char)c; bput(b, t, 1); }
  else if (c == '\t') bs(b, "\\tab ");
  else if (c == 0xA0) bs(b, "\\~");
  else if (c < 0x20) return;
  else { int k = snprintf(t, sizeof t, "\\u%d?", (int)(short)c); bput(b, t, (size_t)k); }
}
static void bstr(Buf *b, const wchar_t *s, int n) { for (int i = 0; i < n; i++) bch(b, s[i]); }
static void bwz(Buf *b, const wchar_t *s) { bstr(b, s, (int)wcslen(s)); }
static void bcp(Buf *b, unsigned v) {
  if (v > 0x10FFFF || v == 0) v = 0xFFFD;
  if (v > 0xFFFF) { v -= 0x10000; bch(b, (wchar_t)(0xD800 + (v >> 10))); bch(b, (wchar_t)(0xDC00 + (v & 0x3FF))); }
  else bch(b, (wchar_t)v);
}

static void wput(WBuf *b, const wchar_t *s, int n) {
  if (b->n + n + 1 > b->cap) {
    int c = b->cap ? b->cap : 256;
    while (c < b->n + n + 1) c *= 2;
    wchar_t *np = (wchar_t *)realloc(b->p, (size_t)c * sizeof(wchar_t));
    if (!np) oom();
    b->p = np; b->cap = c;
  }
  if (n) memcpy(b->p + b->n, s, (size_t)n * sizeof(wchar_t));
  b->n += n; b->p[b->n] = 0;
}
static void wputc(WBuf *b, wchar_t c) { wput(b, &c, 1); }
static wchar_t *wdup(const wchar_t *s, int n) {
  wchar_t *d = (wchar_t *)malloc(((size_t)n + 1) * sizeof(wchar_t));
  if (!d) oom();
  if (n) memcpy(d, s, (size_t)n * sizeof(wchar_t));
  d[n] = 0; return d;
}

/* pair lists (references, footnotes, links, headings) */
typedef struct { wchar_t *a, *b; } Pair;
typedef struct { Pair *v; int n, cap; } PList;
static PList g_refs, g_foots, g_links, g_heads;

static void padd(PList *l, wchar_t *a, wchar_t *b) {
  if (l->n == l->cap) {
    l->cap = l->cap ? l->cap * 2 : 16;
    Pair *nv = (Pair *)realloc(l->v, (size_t)l->cap * sizeof(Pair));
    if (!nv) oom();
    l->v = nv;
  }
  l->v[l->n].a = a; l->v[l->n].b = b; l->n++;
}
static void pclear(PList *l) { for (int i = 0; i < l->n; i++) { free(l->v[i].a); free(l->v[i].b); } l->n = 0; }

/* ------------------------------------------------------------------ */
/* utilities                                                            */
/* ------------------------------------------------------------------ */
static int issp(wchar_t c) { return c == ' ' || c == '\t' || c == '\n'; }
static int isapunct(wchar_t c) { return c < 128 && ispunct((int)c); }

/* RTF -> visible text (to compare links/headings and detect empty paragraphs) */
static int rtf_plain(const char *p, size_t n, wchar_t *out, int max) {
  int k = 0, depth = 0, skip = -1;
  size_t i = 0;
  while (i < n && k < max) {
    char c = p[i];
    wchar_t ch = 0;
    if (c == '{') { depth++; i++; if (i + 1 < n && p[i] == '\\' && p[i + 1] == '*' && skip < 0) skip = depth; continue; }
    if (c == '}') { if (depth == skip) skip = -1; depth--; i++; continue; }
    if (c == '\r' || c == '\n') { i++; continue; }
    if (c == '\\') {
      i++;
      if (i >= n) break;
      char d = p[i];
      if (d == '\\' || d == '{' || d == '}') { ch = (wchar_t)d; i++; }
      else if (d == '~') { ch = 0xA0; i++; }
      else if (d == '\'') { i += 3; ch = '?'; }
      else if (isalpha((unsigned char)d)) {
        char w[16]; int wl = 0, neg = 0; long v = 0;
        while (i < n && isalpha((unsigned char)p[i])) { if (wl < 15) w[wl++] = p[i]; i++; }
        w[wl] = 0;
        if (i < n && p[i] == '-') { neg = 1; i++; }
        while (i < n && isdigit((unsigned char)p[i])) { v = v * 10 + (p[i] - '0'); i++; }
        if (i < n && p[i] == ' ') i++;
        if (!strcmp(w, "u")) { ch = (wchar_t)(neg ? -v : v); if (i < n && p[i] == '?') i++; }
        else if (!strcmp(w, "line") || !strcmp(w, "par") || !strcmp(w, "tab")) ch = ' ';
        else if (!strcmp(w, "pict")) { if (skip < 0) { out[k++] = 0xFFFC; skip = depth; } continue; }
        else continue;
      } else { i++; continue; }
    } else { ch = (wchar_t)(unsigned char)c; i++; }
    if (skip < 0 && ch) out[k++] = ch;
  }
  out[k] = 0;
  return k;
}
static int visible_empty(const char *p, size_t n) {
  wchar_t t[257]; int k = rtf_plain(p, n, t, 256);
  for (int i = 0; i < k; i++) if (!iswspace(t[i]) && t[i] != 0xA0) return 0;
  return 1;
}

static wchar_t *slugify(const wchar_t *p, int n) {
  WBuf b = {0};
  wput(&b, L"", 0);
  for (int i = 0; i < n; i++) {
    wchar_t c = p[i];
    CharLowerBuffW(&c, 1);              /* Unicode lowercase (independent of the C locale) */
    if ((c < 128 && (iswalnum(c) || c == '-' || c == '_')) || (c >= 128 && !iswspace(c) && !iswpunct(c) && c != 0xA0)) wputc(&b, c);
    else if (c == ' ') wputc(&b, '-');
  }
  return b.p;
}

static void url_decode(const wchar_t *u, int un, wchar_t *out, int cap) {
  out[0] = 0;
  if (un <= 0) return;
  int bl = WideCharToMultiByte(CP_UTF8, 0, u, un, NULL, 0, NULL, NULL);
  char *b = (char *)malloc((size_t)bl + 1);
  if (!b) return;
  WideCharToMultiByte(CP_UTF8, 0, u, un, b, bl, NULL, NULL);
  int k = 0;
  for (int i = 0; i < bl; i++) {
    if (b[i] == '%' && i + 2 < bl && isxdigit((unsigned char)b[i + 1]) && isxdigit((unsigned char)b[i + 2])) {
      char hx[3] = { b[i + 1], b[i + 2], 0 };
      b[k++] = (char)strtol(hx, NULL, 16); i += 2;
    } else b[k++] = b[i];
  }
  int wn = k ? MultiByteToWideChar(CP_UTF8, 0, b, k, out, cap - 1) : 0;
  out[wn] = 0;
  free(b);
}

static int has_scheme(const wchar_t *u, int un) {
  int k = 0;
  while (k < un && u[k] < 128 && (iswalnum(u[k]) || u[k] == '+' || u[k] == '-' || u[k] == '.')) k++;
  return k >= 2 && k < un && u[k] == ':' && iswalpha(u[0]);
}

/* local path (relative to the open .md) -> absolute path */
static int resolve_local(const wchar_t *u, int un, wchar_t *out, int cap) {
  static wchar_t dec[PATHMAX], full[PATHMAX * 2];
  if (un <= 0 || un >= PATHMAX - 1) return 0;
  if (has_scheme(u, un)) {
    if (un > 5 && !_wcsnicmp(u, L"file:", 5)) {
      u += 5; un -= 5;
      int s = 0; while (s < un && s < 3 && u[s] == '/') s++;
      u += s; un -= s;
    } else return 0;
  }
  url_decode(u, un, dec, PATHMAX);
  for (wchar_t *p = dec; *p; p++) if (*p == '/') *p = '\\';
  if ((dec[0] && dec[1] == ':') || (dec[0] == '\\' && dec[1] == '\\')) wcscpy(full, dec);
  else if (dec[0] == '\\') _snwprintf(full, PATHMAX * 2, L"%.2ls%ls", g_dir, dec);
  else _snwprintf(full, PATHMAX * 2, L"%ls\\%ls", g_dir[0] ? g_dir : L".", dec);
  full[PATHMAX * 2 - 1] = 0;
  DWORD k = GetFullPathNameW(full, (DWORD)cap, out, NULL);
  return k > 0 && k < (DWORD)cap;
}

static unsigned char *read_all(const wchar_t *path, DWORD *size, DWORD maxsz) {
  HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE) return NULL;
  LARGE_INTEGER sz;
  if (!GetFileSizeEx(h, &sz) || sz.QuadPart > maxsz) { CloseHandle(h); return NULL; }
  DWORD n = (DWORD)sz.QuadPart, got = 0;
  unsigned char *b = (unsigned char *)malloc((size_t)n + 4);
  if (!b) { CloseHandle(h); return NULL; }
  if (n && (!ReadFile(h, b, n, &got, NULL) || got != n)) { free(b); CloseHandle(h); return NULL; }
  CloseHandle(h);
  memset(b + n, 0, 4);
  *size = n;
  return b;
}

/* ------------------------------------------------------------------ */
/* Markdown -> RTF                                                      */
/* ------------------------------------------------------------------ */
typedef struct { const wchar_t *s; int n; } Sl;   /* line slice */

typedef struct {
  Buf o;
  int avail;                 /* usable width, in twips */
  int cur_li, at_start;
  int pending, markw, markf, markc; wchar_t mark[24];
  int tight, quote, depth, sb_next, inlink;
  int qli[8], qbars[8];      /* indent and bar color of each quote level */
  int last_row, last_bb, rowopen, nprefix;
} R;
#define QW 320               /* width of the quote bar column (twips) */
static int maxi(int a, int b) { return a > b ? a : b; }

static void inl(R *r, const wchar_t *s, int n);
static void blocks(R *r, Sl *L, int n, int li);

static int ind_of(Sl l) { int i = 0; while (i < l.n && l.s[i] == ' ') i++; return i; }
static int blank(Sl l) { return ind_of(l) == l.n; }
static Sl adv(Sl l, int k) { if (k > l.n) k = l.n; if (k < 0) k = 0; l.s += k; l.n -= k; return l; }
static Sl trim(Sl l) { while (l.n && l.s[0] == ' ') { l.s++; l.n--; } while (l.n && l.s[l.n - 1] == ' ') l.n--; return l; }
static int has_pipe(Sl l) { for (int i = 0; i < l.n; i++) if (l.s[i] == '|') return 1; return 0; }
static int sl_has(Sl l, const wchar_t *t) {
  int tn = (int)wcslen(t);
  for (int i = 0; i + tn <= l.n; i++) if (!wcsncmp(l.s + i, t, (size_t)tn)) return 1;
  return 0;
}

static int atx(Sl l, Sl *txt) {
  int i = ind_of(l);
  if (i > 3) return 0;
  int h = 0;
  while (i + h < l.n && l.s[i + h] == '#') h++;
  if (h < 1 || h > 6) return 0;
  int p = i + h;
  if (p < l.n && l.s[p] != ' ') return 0;
  Sl t = trim(adv(l, p));
  int e = t.n;
  while (e > 0 && t.s[e - 1] == '#') e--;
  if (e == 0) t.n = 0;
  else if (e < t.n && t.s[e - 1] == ' ') { t.n = e; t = trim(t); }
  *txt = t;
  return h;
}

static int is_hr(Sl l) {
  int i = ind_of(l);
  if (i > 3) return 0;
  wchar_t c = 0; int cnt = 0;
  for (; i < l.n; i++) {
    wchar_t ch = l.s[i];
    if (ch == ' ') continue;
    if (!c) { if (ch != '-' && ch != '*' && ch != '_') return 0; c = ch; }
    if (ch != c) return 0;
    cnt++;
  }
  return cnt >= 3;
}

static int fence(Sl l, wchar_t *ch, int *len) {
  int i = ind_of(l);
  if (i > 3 || i >= l.n) return 0;
  wchar_t c = l.s[i];
  if (c != '`' && c != '~') return 0;
  int k = 0;
  while (i + k < l.n && l.s[i + k] == c) k++;
  if (k < 3) return 0;
  if (c == '`') for (int j = i + k; j < l.n; j++) if (l.s[j] == '`') return 0;
  *ch = c; *len = k;
  return 1;
}
static int fence_close(Sl l, wchar_t ch, int len) {
  int i = ind_of(l);
  if (i > 3) return 0;
  int k = 0;
  while (i + k < l.n && l.s[i + k] == ch) k++;
  if (k < len) return 0;
  for (int j = i + k; j < l.n; j++) if (l.s[j] != ' ') return 0;
  return 1;
}

typedef struct { int ordered; wchar_t ch; int num; int w; } LM;
static int listm(Sl l, LM *m) {
  int i = ind_of(l);
  if (i > 3 || i >= l.n) return 0;
  wchar_t c = l.s[i];
  int p;
  if (c == '-' || c == '*' || c == '+') { m->ordered = 0; m->ch = c; m->num = 0; p = i + 1; }
  else if (c >= '0' && c <= '9') {
    int num = 0, d = 0;
    while (i + d < l.n && l.s[i + d] >= '0' && l.s[i + d] <= '9' && d < 10) { num = num * 10 + (l.s[i + d] - '0'); d++; }
    if (d > 9) return 0;
    p = i + d;
    if (p >= l.n || (l.s[p] != '.' && l.s[p] != ')')) return 0;
    m->ordered = 1; m->ch = l.s[p]; m->num = num; p++;
  } else return 0;
  if (p < l.n && l.s[p] != ' ') return 0;
  int sp = 0;
  while (p + sp < l.n && l.s[p + sp] == ' ') sp++;
  if (p + sp >= l.n || sp > 4) m->w = p + 1;
  else m->w = p + sp;
  return 1;
}
static int same_list(const LM *a, const LM *b) { return a->ordered == b->ordered && (!a->ordered || a->ch == b->ch); }
static int is_quote(Sl l) { int i = ind_of(l); return i <= 3 && i < l.n && l.s[i] == '>'; }
static int setext(Sl l) {
  int i = ind_of(l);
  if (i > 3 || i >= l.n) return 0;
  wchar_t c = l.s[i];
  if (c != '=' && c != '-') return 0;
  int j = i;
  while (j < l.n && l.s[j] == c) j++;
  while (j < l.n && l.s[j] == ' ') j++;
  return j == l.n ? (c == '=' ? 1 : 2) : 0;
}
static int deflist_line(Sl l) { int i = ind_of(l); return i <= 3 && i + 1 < l.n && l.s[i] == ':' && l.s[i + 1] == ' '; }

static int starts_block(Sl l) {
  Sl t; wchar_t fc; int fl; LM m;
  if (blank(l)) return 1;
  if (ind_of(l) > 3) return 0;
  if (atx(l, &t) || fence(l, &fc, &fl) || is_quote(l) || is_hr(l)) return 1;
  if (listm(l, &m) && (!m.ordered || m.num == 1) && m.w <= l.n) return 1;
  return 0;
}

#define MAXC 64
static int split_cells(Sl l, Sl *cells, int max) {
  l = trim(l);
  if (l.n && l.s[0] == '|') l = adv(l, 1);
  if (l.n && l.s[l.n - 1] == '|' && (l.n < 2 || l.s[l.n - 2] != '\\')) l.n--;
  int cnt = 0, st = 0;
  for (int k = 0; k <= l.n; k++) {
    if (k < l.n - 1 && l.s[k] == '\\') { k++; continue; }
    if (k == l.n || l.s[k] == '|') {
      if (cnt < max) { Sl c = { l.s + st, k - st }; cells[cnt++] = trim(c); }
      st = k + 1;
    }
  }
  return cnt;
}
static int delim_row(Sl l, int *al, int max) {
  if (!has_pipe(l)) return 0;
  Sl c[MAXC];
  int n = split_cells(l, c, MAXC);
  if (n < 1 || n > max) return 0;
  for (int k = 0; k < n; k++) {
    Sl x = c[k];
    if (!x.n) return 0;
    int left = x.s[0] == ':', right = x.s[x.n - 1] == ':', dash = 0;
    for (int q = left; q < x.n - right; q++) { if (x.s[q] != '-') return 0; dash++; }
    if (!dash) return 0;
    al[k] = left && right ? 2 : right ? 3 : 1;
  }
  return n;
}
static int is_table(Sl h, Sl d) {
  int al[MAXC]; Sl c[MAXC];
  int nd = delim_row(d, al, MAXC);
  return nd && split_cells(h, c, MAXC) == nd;
}

/* ---- inline ---- */
static const wchar_t *ref_lookup(const wchar_t *lab, int ln) {
  for (int k = 0; k < g_refs.n; k++)
    if ((int)wcslen(g_refs.v[k].a) == ln && !_wcsnicmp(g_refs.v[k].a, lab, (size_t)ln)) return g_refs.v[k].b;
  return NULL;
}

static void link_open(R *r, const wchar_t *url, int un) {
  bs(&r->o, "{\\field{\\*\\fldinst{HYPERLINK \"");
  for (int q = 0; q < un; q++) {
    wchar_t c = url[q];
    if (c == '"') bs(&r->o, "%22");
    else if (c == ' ') bs(&r->o, "%20");
    else bch(&r->o, c);
  }
  bs(&r->o, "\"}}{\\fldrslt{\\ul\\cf" RTF_STR(RTF_LINK) " ");
  r->inlink++;
}
static void link_close(R *r, size_t st, const wchar_t *url, int un) {
  wchar_t t[512];
  int k = rtf_plain(r->o.p + st, r->o.n - st, t, 511);
  padd(&g_links, wdup(t, k), wdup(url, un));
  bs(&r->o, "}}}");
  r->inlink--;
}

static int img_dims(const unsigned char *b, DWORD n, int *w, int *h) {
  if (n > 24 && !memcmp(b, "\x89PNG\r\n\x1a\n", 8)) {
    *w = (int)((unsigned)b[16] << 24 | (unsigned)b[17] << 16 | (unsigned)b[18] << 8 | b[19]);
    *h = (int)((unsigned)b[20] << 24 | (unsigned)b[21] << 16 | (unsigned)b[22] << 8 | b[23]);
    return 1;
  }
  if (n > 4 && b[0] == 0xFF && b[1] == 0xD8) {
    DWORD i = 2;
    while (i + 9 < n) {
      if (b[i] != 0xFF) { i++; continue; }
      unsigned char mk = b[i + 1];
      if (mk == 0xFF) { i++; continue; }
      if (mk == 0xD8 || mk == 0x01 || (mk >= 0xD0 && mk <= 0xD7)) { i += 2; continue; }
      unsigned len = (unsigned)b[i + 2] << 8 | b[i + 3];
      if (mk >= 0xC0 && mk <= 0xCF && mk != 0xC4 && mk != 0xC8 && mk != 0xCC) {
        *h = b[i + 5] << 8 | b[i + 6];
        *w = b[i + 7] << 8 | b[i + 8];
        return 2;
      }
      i += 2 + len;
    }
  }
  return 0;
}

static void emit_image(R *r, const wchar_t *alt, int an, const wchar_t *url, int un) {
  static wchar_t path[PATHMAX];
  if (resolve_local(url, un, path, PATHMAX)) {
    DWORD sz = 0;
    unsigned char *b = read_all(path, &sz, 32u << 20);
    int w = 0, h = 0, kind = b ? img_dims(b, sz, &w, &h) : 0;
    if (kind && w > 0 && h > 0 && w < 30000 && h < 30000) {
      int tw = w * 15, th = h * 15, maxw = r->avail - r->cur_li;
      if (maxw < 1440) maxw = 1440;
      if (tw > maxw) { th = (int)((long long)th * maxw / tw); tw = maxw; }
      bf(&r->o, "{\\pict\\%s\\picw%d\\pich%d\\picwgoal%d\\pichgoal%d\n", kind == 1 ? "pngblip" : "jpegblip", w, h, tw, th);
      bgrow(&r->o, (size_t)sz * 2 + sz / 32 + 8);
      static const char hx[] = "0123456789abcdef";
      char *o = r->o.p + r->o.n;
      for (DWORD i = 0; i < sz; i++) {
        *o++ = hx[b[i] >> 4]; *o++ = hx[b[i] & 15];
        if ((i & 63) == 63) *o++ = '\n';
      }
      r->o.n = (size_t)(o - r->o.p);
      r->o.p[r->o.n] = 0;
      bs(&r->o, "}");
      free(b);
      return;
    }
    free(b);
  }
  /* remote image or unsupported format: shown as a link */
  if (r->inlink) { bwz(&r->o, L"\U0001F5BC "); if (an) inl(r, alt, an); return; }
  link_open(r, url, un);
  size_t st = r->o.n;
  bwz(&r->o, L"\U0001F5BC ");
  if (an) inl(r, alt, an); else bstr(&r->o, url, un);
  link_close(r, st, url, un);
}

static int skip_code(const wchar_t *s, int n, int k) {
  int m = 0;
  while (k + m < n && s[k + m] == '`') m++;
  for (int j = k + m; j < n;) {
    if (s[j] == '`') {
      int q = 0;
      while (j + q < n && s[j + q] == '`') q++;
      if (q == m) return j + q;
      j += q;
    } else j++;
  }
  return k + m;
}

static int find_run(const wchar_t *s, int n, int from, wchar_t ch, int len, int nospace) {
  for (int k = from; k < n;) {
    wchar_t c = s[k];
    if (c == '\\') { k += 2; continue; }
    if (c == '`') { k = skip_code(s, n, k); continue; }
    if (nospace && issp(c)) return -1;
    if (c == ch) {
      int m = 0;
      while (k + m < n && s[k + m] == ch) m++;
      if (m == len && k > from && !issp(s[k - 1]) && (ch != '_' || k + m >= n || !iswalnum(s[k + m]))) return k;
      k += m;
      continue;
    }
    k++;
  }
  return -1;
}

static int emit_pair(R *r, const wchar_t *s, int n, int i, wchar_t ch, int len, int nospace, const char *open) {
  int j = find_run(s, n, i + len, ch, len, nospace);
  if (j < 0) return -1;
  bs(&r->o, open);
  inl(r, s + i + len, j - i - len);
  bs(&r->o, "}");
  return j + len;
}

static int try_link(R *r, const wchar_t *s, int n, int i, int img) {
  int p = i + img, depth = 0, k;
  for (k = p; k < n; k++) {
    if (s[k] == '\\') { k++; continue; }
    if (s[k] == '`') { k = skip_code(s, n, k) - 1; continue; }
    if (s[k] == '[') depth++;
    else if (s[k] == ']' && --depth == 0) break;
  }
  if (k >= n) return -1;
  const wchar_t *txt = s + p + 1, *url;
  int tn = k - p - 1, un, end;
  if (k + 1 < n && s[k + 1] == '(') {
    int q = k + 2;
    while (q < n && issp(s[q])) q++;
    if (q < n && s[q] == '<') {
      int a = q + 1;
      while (q < n && s[q] != '>' && s[q] != '\n') q++;
      if (q >= n || s[q] != '>') return -1;
      url = s + a; un = q - a; q++;
    } else {
      int a = q, par = 0;
      while (q < n && !issp(s[q])) {
        if (s[q] == '\\') { q += 2; continue; }
        if (s[q] == '(') par++;
        else if (s[q] == ')') { if (!par) break; par--; }
        q++;
      }
      if (q > n) q = n;
      url = s + a; un = q - a;
    }
    while (q < n && issp(s[q])) q++;
    if (q < n && (s[q] == '"' || s[q] == '\'' || s[q] == '(')) {
      wchar_t cl = s[q] == '(' ? ')' : s[q];
      q++;
      while (q < n && s[q] != cl) q++;
      if (q >= n) return -1;
      q++;
      while (q < n && issp(s[q])) q++;
    }
    if (q >= n || s[q] != ')') return -1;
    end = q + 1;
  } else {
    const wchar_t *lab = txt;
    int ln = tn;
    end = k + 1;
    if (k + 1 < n && s[k + 1] == '[') {
      int q = k + 2;
      while (q < n && s[q] != ']') q++;
      if (q >= n) return -1;
      if (q > k + 2) { lab = s + k + 2; ln = q - k - 2; }
      end = q + 1;
    }
    url = ref_lookup(lab, ln);
    if (!url) return -1;
    un = (int)wcslen(url);
  }
  if (img) emit_image(r, txt, tn, url, un);
  else if (r->inlink) inl(r, txt, tn);
  else {
    link_open(r, url, un);
    size_t st = r->o.n;
    inl(r, txt, tn);
    link_close(r, st, url, un);
  }
  return end;
}

static int get_attr(const wchar_t *a, int an, const wchar_t *name, wchar_t *out, int cap) {
  int nl = (int)wcslen(name);
  for (int i = 0; i + nl < an; i++) {
    if ((i == 0 || issp(a[i - 1])) && !_wcsnicmp(a + i, name, (size_t)nl)) {
      int q = i + nl;
      while (q < an && issp(a[q])) q++;
      if (q >= an || a[q] != '=') continue;
      q++;
      while (q < an && issp(a[q])) q++;
      wchar_t qc = (q < an && (a[q] == '"' || a[q] == '\'')) ? a[q++] : 0;
      int st = q;
      while (q < an && (qc ? a[q] != qc : !issp(a[q]) && a[q] != '/')) q++;
      int len = q - st;
      if (len >= cap) len = cap - 1;
      memcpy(out, a + st, (size_t)len * sizeof(wchar_t));
      out[len] = 0;
      return len;
    }
  }
  return -1;
}

static int find_close_tag(const wchar_t *s, int n, int from, const wchar_t *name, int *after) {
  int nl = (int)wcslen(name), depth = 1;
  for (int k = from; k + nl + 1 < n; k++) {
    if (s[k] != '<') continue;
    int cl = s[k + 1] == '/';
    int st = k + 1 + cl;
    if (st + nl > n || _wcsnicmp(s + st, name, (size_t)nl)) continue;
    wchar_t e = st + nl < n ? s[st + nl] : 0;
    if (e != '>' && !issp(e) && e != '/') continue;
    if (!cl) { depth++; continue; }
    if (--depth == 0) {
      int q = st + nl;
      while (q < n && s[q] != '>') q++;
      *after = q < n ? q + 1 : n;
      return k;
    }
  }
  return -1;
}

/* inline HTML, comments and <...> autolinks */
static int try_angle(R *r, const wchar_t *s, int n, int i) {
  Buf *o = &r->o;
  if (i + 3 < n && !wcsncmp(s + i, L"<!--", 4)) {
    for (int q = i + 4; q + 2 < n; q++) if (!wcsncmp(s + q, L"-->", 3)) return q + 3;
    return n;
  }
  int q = i + 1;
  {
    int a = q;
    while (q < n && s[q] < 128 && (iswalnum(s[q]) || s[q] == '+' || s[q] == '.' || s[q] == '-')) q++;
    if (q - a >= 2 && q < n && s[q] == ':' && iswalpha(s[a])) {
      while (q < n && s[q] != '>' && !issp(s[q]) && s[q] != '<') q++;
      if (q < n && s[q] == '>') {
        if (r->inlink) { bstr(o, s + a, q - a); return q + 1; }
        link_open(r, s + a, q - a);
        size_t st = o->n;
        bstr(o, s + a, q - a);
        link_close(r, st, s + a, q - a);
        return q + 1;
      }
    }
    q = i + 1;
    int at = 0;
    while (q < n && s[q] != '>' && !issp(s[q]) && s[q] != '<') { if (s[q] == '@') at++; q++; }
    if (q < n && s[q] == '>' && at == 1 && q - a > 2) {
      wchar_t u[512];
      int len = q - a; if (len > 400) len = 400;
      wcscpy(u, L"mailto:");
      memcpy(u + 7, s + a, (size_t)len * sizeof(wchar_t)); u[7 + len] = 0;
      if (r->inlink) { bstr(o, s + a, q - a); return q + 1; }
      link_open(r, u, 7 + len);
      size_t st = o->n;
      bstr(o, s + a, q - a);
      link_close(r, st, u, 7 + len);
      return q + 1;
    }
  }
  q = i + 1;
  int closing = 0;
  if (q < n && s[q] == '/') { closing = 1; q++; }
  if (q >= n || s[q] > 127 || !iswalpha(s[q])) return -1;
  int ns = q;
  while (q < n && s[q] < 128 && (iswalnum(s[q]) || s[q] == '-')) q++;
  int nl = q - ns;
  if (nl > 15) return -1;
  wchar_t name[16];
  for (int k = 0; k < nl; k++) name[k] = towlower(s[ns + k]);
  name[nl] = 0;
  if (q < n && !issp(s[q]) && s[q] != '/' && s[q] != '>') return -1;
  int as = q;
  wchar_t quote = 0;
  while (q < n) {
    wchar_t c = s[q];
    if (quote) { if (c == quote) quote = 0; }
    else if (c == '"' || c == '\'') quote = c;
    else if (c == '>') break;
    else if (c == '<') return -1;
    q++;
  }
  if (q >= n) return -1;
  int tagEnd = q + 1;
  const wchar_t *attrs = s + as;
  int al = q - as;
  if (closing) return tagEnd;
  if (!wcscmp(name, L"br")) { bs(o, "\\line "); return tagEnd; }
  if (!wcscmp(name, L"img")) {
    wchar_t src[PATHMAX], alt[256];
    int sl = get_attr(attrs, al, L"src", src, PATHMAX);
    int alen = get_attr(attrs, al, L"alt", alt, 256);
    if (sl > 0) emit_image(r, alt, alen > 0 ? alen : 0, src, sl);
    return tagEnd;
  }
  static const struct { const wchar_t *n; const char *o; } T[] = {
    { L"b", "{\\b " }, { L"strong", "{\\b " }, { L"i", "{\\i " }, { L"em", "{\\i " }, { L"cite", "{\\i " },
    { L"u", "{\\ul " }, { L"ins", "{\\ul " }, { L"s", "{\\strike " }, { L"del", "{\\strike " }, { L"strike", "{\\strike " },
    { L"sub", "{\\sub " }, { L"sup", "{\\super " }, { L"mark", "{\\highlight" RTF_STR(RTF_HIGHLIGHT) " " }, { L"small", "{\\fs18 " }, { L"big", "{\\fs28 " },
    { L"code", "{\\f1\\fs20\\cf" RTF_STR(RTF_CODE) "\\highlight" RTF_STR(RTF_CODE_INLINE_BG) " " }, { L"tt", "{\\f1\\fs20 " }, { L"samp", "{\\f1\\fs20 " },
    { L"kbd", "{\\f1\\fs19\\b\\highlight" RTF_STR(RTF_CODE_INLINE_BG) " " }, { L"a", NULL },
  };
  int ti = -1;
  for (int k = 0; k < (int)(sizeof T / sizeof T[0]); k++) if (!wcscmp(name, T[k].n)) { ti = k; break; }
  if (ti < 0) return tagEnd;            /* unknown tag: dropped, content kept */
  if (attrs[al > 0 ? al - 1 : 0] == '/' && al > 0) return tagEnd;
  int after = 0, ce = find_close_tag(s, n, tagEnd, name, &after);
  if (ce < 0) return tagEnd;
  if (!T[ti].o) {
    wchar_t href[PATHMAX];
    int hl = get_attr(attrs, al, L"href", href, PATHMAX);
    if (hl > 0 && !r->inlink) {
      link_open(r, href, hl);
      size_t st = o->n;
      inl(r, s + tagEnd, ce - tagEnd);
      link_close(r, st, href, hl);
    } else inl(r, s + tagEnd, ce - tagEnd);
  } else {
    bs(o, T[ti].o);
    inl(r, s + tagEnd, ce - tagEnd);
    bs(o, "}");
  }
  return after;
}

static int try_entity(R *r, const wchar_t *s, int n, int i) {
  int q = i + 1;
  if (q < n && s[q] == '#') {
    q++;
    int hex = 0, d = 0;
    unsigned v = 0;
    if (q < n && (s[q] == 'x' || s[q] == 'X')) { hex = 1; q++; }
    while (q < n && d < 8 && (hex ? iswxdigit(s[q]) : iswdigit(s[q]))) {
      wchar_t c = s[q];
      v = v * (hex ? 16 : 10) + (unsigned)(c <= '9' ? c - '0' : (towlower(c) - 'a' + 10));
      q++; d++;
    }
    if (!d || q >= n || s[q] != ';') return -1;
    bcp(&r->o, v);
    return q + 1;
  }
  static const struct { const wchar_t *n; unsigned v; } E[] = {
    { L"amp", '&' }, { L"lt", '<' }, { L"gt", '>' }, { L"quot", '"' }, { L"apos", '\'' }, { L"nbsp", 0xA0 },
    { L"copy", 0xA9 }, { L"reg", 0xAE }, { L"trade", 0x2122 }, { L"mdash", 0x2014 }, { L"ndash", 0x2013 },
    { L"hellip", 0x2026 }, { L"laquo", 0xAB }, { L"raquo", 0xBB }, { L"rarr", 0x2192 }, { L"larr", 0x2190 },
    { L"uarr", 0x2191 }, { L"darr", 0x2193 }, { L"harr", 0x2194 }, { L"rArr", 0x21D2 }, { L"times", 0xD7 },
    { L"divide", 0xF7 }, { L"deg", 0xB0 }, { L"plusmn", 0xB1 }, { L"middot", 0xB7 }, { L"bull", 0x2022 },
    { L"euro", 0x20AC }, { L"sect", 0xA7 }, { L"para", 0xB6 }, { L"check", 0x2713 }, { L"le", 0x2264 },
    { L"ge", 0x2265 }, { L"ne", 0x2260 }, { L"infin", 0x221E }, { L"hearts", 0x2665 }, { L"emsp", 0x2003 },
    { L"ensp", 0x2002 }, { L"thinsp", 0x2009 }, { L"zwj", 0x200D }, { L"shy", 0xAD },
  };
  int a = q;
  while (q < n && q - a < 10 && s[q] < 128 && iswalnum(s[q])) q++;
  if (q >= n || s[q] != ';' || q == a) return -1;
  for (int k = 0; k < (int)(sizeof E / sizeof E[0]); k++)
    if ((int)wcslen(E[k].n) == q - a && !wcsncmp(E[k].n, s + a, (size_t)(q - a))) { bcp(&r->o, E[k].v); return q + 1; }
  return -1;
}

static int bare_url(R *r, const wchar_t *s, int n, int i) {
  int www = 0;
  if (n - i > 8 && !_wcsnicmp(s + i, L"https://", 8)) ;
  else if (n - i > 7 && !_wcsnicmp(s + i, L"http://", 7)) ;
  else if (n - i > 4 && !_wcsnicmp(s + i, L"www.", 4)) www = 1;
  else return -1;
  int e = i;
  while (e < n && !issp(s[e]) && s[e] != '<' && s[e] != '>') e++;
  while (e > i) {
    wchar_t c = s[e - 1];
    if (wcschr(L".,;:!?*_~'\"", c)) { e--; continue; }
    if (c == ')') {
      int op = 0, cl = 0;
      for (int k = i; k < e; k++) { if (s[k] == '(') op++; else if (s[k] == ')') cl++; }
      if (cl > op) { e--; continue; }
    }
    break;
  }
  if (e - i < (www ? 6 : 10)) return -1;
  wchar_t u[PATHMAX];
  int len = e - i;
  if (len > PATHMAX - 16) return -1;
  int k = 0;
  if (www) { wcscpy(u, L"http://"); k = 7; }
  memcpy(u + k, s + i, (size_t)len * sizeof(wchar_t));
  u[k + len] = 0;
  if (r->inlink) { bstr(&r->o, s + i, len); return e; }
  link_open(r, u, k + len);
  size_t st = r->o.n;
  bstr(&r->o, s + i, len);
  link_close(r, st, u, k + len);
  return e;
}

static void inl(R *r, const wchar_t *s, int n) {
  Buf *o = &r->o;
  int i = 0, nx;
  while (i < n) {
    wchar_t c = s[i];
    switch (c) {
    case '\\':
      if (i + 1 < n && s[i + 1] == '\n') { bs(o, "\\line "); i += 2; continue; }
      if (i + 1 < n && isapunct(s[i + 1])) { bch(o, s[i + 1]); i += 2; continue; }
      break;
    case '\n':
      bs(o, " "); i++; continue;
    case ' ': {
      int k = 0;
      while (i + k < n && s[i + k] == ' ') k++;
      if (i + k < n && s[i + k] == '\n') { bs(o, k >= 2 ? "\\line " : " "); i += k + 1; continue; }
      if (i + k >= n) { i += k; continue; }
      bs(o, " "); i += k; continue;
    }
    case '`': {
      int m = 0;
      while (i + m < n && s[i + m] == '`') m++;
      int e = skip_code(s, n, i);
      if (e == i + m) { for (int q = 0; q < m; q++) bch(o, '`'); i += m; continue; }
      int a = i + m, b = e - m;
      if (b - a >= 2 && s[a] == ' ' && s[b - 1] == ' ') { a++; b--; }
      bs(o, "{\\f1\\fs20\\cf" RTF_STR(RTF_CODE) "\\highlight" RTF_STR(RTF_CODE_INLINE_BG) "\\~");
      for (int q = a; q < b; q++) bch(o, s[q] == '\n' ? ' ' : s[q]);
      bs(o, "\\~}");
      i = e; continue;
    }
    case '!':
      if (i + 1 < n && s[i + 1] == '[' && (nx = try_link(r, s, n, i, 1)) > 0) { i = nx; continue; }
      break;
    case '[':
      if (i + 1 < n && s[i + 1] == '^') {
        int q = i + 2;
        while (q < n && s[q] != ']' && !issp(s[q])) q++;
        if (q < n && s[q] == ']' && q > i + 2) {
          int f;
          for (f = 0; f < g_foots.n; f++)
            if ((int)wcslen(g_foots.v[f].a) == q - i - 2 && !wcsncmp(g_foots.v[f].a, s + i + 2, (size_t)(q - i - 2))) break;
          if (f < g_foots.n) { bf(o, "{\\super\\cf%d [%d]}", RTF_LINK, f + 1); i = q + 1; continue; }
        }
      }
      if ((nx = try_link(r, s, n, i, 0)) > 0) { i = nx; continue; }
      break;
    case '<':
      if ((nx = try_angle(r, s, n, i)) > 0) { i = nx; continue; }
      break;
    case '&':
      if ((nx = try_entity(r, s, n, i)) > 0) { i = nx; continue; }
      break;
    case '*': case '_': {
      int m = 0;
      while (i + m < n && s[i + m] == c) m++;
      if (i + m >= n || issp(s[i + m]) || (c == '_' && i > 0 && iswalnum(s[i - 1]))) {
        for (int q = 0; q < m; q++) bch(o, c);
        i += m; continue;
      }
      while (m > 3) { bch(o, c); i++; m--; }
      static const char *op[4] = { 0, "{\\i ", "{\\b ", "{\\b\\i " };
      nx = emit_pair(r, s, n, i, c, m, 0, op[m]);
      if (nx < 0) { for (int q = 0; q < m; q++) bch(o, c); i += m; }
      else i = nx;
      continue;
    }
    case '~':
      if (i + 1 < n && s[i + 1] == '~') {
        if ((nx = emit_pair(r, s, n, i, '~', 2, 0, "{\\strike ")) > 0) { i = nx; continue; }
        bs(o, "~~"); i += 2; continue;
      }
      if (i + 1 < n && !issp(s[i + 1]) && (nx = emit_pair(r, s, n, i, '~', 1, 1, "{\\sub ")) > 0) { i = nx; continue; }
      break;
    case '=':
      if (i + 2 < n && s[i + 1] == '=' && !issp(s[i + 2])) {
        if ((nx = emit_pair(r, s, n, i, '=', 2, 0, "{\\highlight" RTF_STR(RTF_HIGHLIGHT) " ")) > 0) { i = nx; continue; }
        bs(o, "=="); i += 2; continue;
      }
      break;
    case '^':
      if (i + 1 < n && !issp(s[i + 1]) && (nx = emit_pair(r, s, n, i, '^', 1, 1, "{\\super ")) > 0) { i = nx; continue; }
      break;
    case 'h': case 'H': case 'w': case 'W':
      if ((i == 0 || !iswalnum(s[i - 1])) && (nx = bare_url(r, s, n, i)) > 0) { i = nx; continue; }
      break;
    }
    bch(o, c);
    i++;
  }
}

/* ---- blocks ---- */
/* RichEdit does not draw paragraph borders, but it does draw cell borders.
   That is why quotes, H1/H2, code and horizontal rules become table rows;
   each quote level is a narrow cell with a left border (the "bar"). */
static int content_left(R *r, int li) { return r->quote ? r->qli[r->quote - 1] + QW : li; }

static void row_defs(R *r, int gap, int left) {
  Buf *o = &r->o;
  int base = r->quote ? r->qli[0] : left, x = base;
  bf(o, "\\pard\\plain\\trowd\\trgaph%d\\trleft%d", gap, base);
  r->nprefix = 0;
  for (int k = 0; k < r->quote; k++) {
    x = k + 1 < r->quote ? r->qli[k + 1] : r->qli[k] + QW;
    bf(o, "\\clbrdrl\\brdrs\\brdrw30\\brdrcf%d\\cellx%d", r->qbars[k], x);
    r->nprefix++;
  }
  if (left > x + 20) { bf(o, "\\cellx%d", left); r->nprefix++; }
}
static void prefix_fill(R *r) { for (int k = 0; k < r->nprefix; k++) bs(&r->o, "\\pard\\intbl\\plain\\fs2\\cell"); }

static void spacer(R *r, int h) {
  if (h < 60) h = 60;
  if (r->quote) {
    int left = content_left(r, 0);
    row_defs(r, 0, left);
    bf(&r->o, "\\cellx%d", maxi(r->avail, left + 1440));
    prefix_fill(r);
    bf(&r->o, "\\pard\\intbl\\plain\\sb0\\sa0\\sl-%d\\slmult0\\fs2\\cell\\row\n", h);
  } else bf(&r->o, "\\pard\\plain\\sb0\\sa0\\sl-%d\\slmult0\\fs2\\par\n", h);
}

/* kind: 1 = block (code, table, rule, heading), 2 = quote paragraph */
static int row_open(R *r, int kind, int li, int gap, int filler) {
  int h = r->sb_next > 0 ? r->sb_next : 160;
  if (r->last_bb) {   /* below a bordered heading: spacer outside the table (otherwise the border darkens) */
    int q = r->quote; r->quote = 0; spacer(r, h); r->quote = q;
  } else if (r->last_row && !(r->last_row == 2 && kind == 2)) spacer(r, h);
  else if (kind == 1 && r->sb_next > 0 && !r->at_start) spacer(r, r->sb_next);
  r->last_bb = 0;
  r->sb_next = 0;
  r->at_start = 0;
  int left = filler ? li : content_left(r, li);
  row_defs(r, gap, left);
  r->last_row = kind;
  return left;
}

static void par_start(R *r, int li, int sb, int sa, const char *extra, const char *cellb) {
  Buf *o = &r->o;
  if (r->sb_next > sb) sb = r->sb_next;
  if (r->at_start) sb = 0;
  int rel = li;
  if (r->quote || cellb) {
    int left = row_open(r, r->quote ? 2 : 1, li, 0, 0);
    bf(o, "%s\\cellx%d", cellb ? cellb : "", maxi(r->avail, left + 1440));
    prefix_fill(r);
    bs(o, "\\pard\\intbl\\plain");
    rel = li - left;
    r->rowopen = 1;
    r->last_bb = cellb != NULL;
  } else {
    bs(o, "\\pard\\plain");
    r->last_row = 0;
    r->last_bb = 0;
  }
  r->sb_next = 0;
  r->at_start = 0;
  r->cur_li = li;
  if (r->pending) bf(o, "\\li%d\\fi-%d\\tx%d", rel, r->markw, rel);
  else bf(o, "\\li%d", rel);
  bf(o, "\\sb%d\\sa%d\\sl276\\slmult1", sb, sa);
  if (extra) bs(o, extra);
  bs(o, r->quote ? ("\\f0\\fs22\\cf" RTF_STR(RTF_MUTED) " ") : ("\\f0\\fs22\\cf" RTF_STR(RTF_TEXT) " "));
  if (r->pending) {
    bf(o, "{\\f%d\\cf%d%s ", r->markf, r->markc, r->mark[0] >= 0x2610 && r->mark[0] <= 0x2612 ? "\\fs26" : "");
    bwz(o, r->mark);
    bs(o, "}\\tab ");
    r->pending = 0;
  }
}
static void par_end(R *r) {
  if (r->rowopen) { bs(&r->o, "\\cell\\row\n"); r->rowopen = 0; }
  else bs(&r->o, "\\par\n");
}
static void flush_pending(R *r, int li) { if (r->pending) { par_start(r, li, 0, 40, NULL, NULL); par_end(r); } }

static WBuf join(Sl *L, int cnt) {
  WBuf w = {0};
  wput(&w, L"", 0);
  for (int k = 0; k < cnt; k++) {
    Sl x = adv(L[k], ind_of(L[k]));
    if (k) wputc(&w, '\n');
    wput(&w, x.s, x.n);
  }
  return w;
}

/* GitHub-style anchor: repeated headings get -1, -2, ... */
static void add_heading(const wchar_t *p, int n) {
  wchar_t *a = wdup(p, n), *s = slugify(p, n);
  int dup = 0;
  for (int k = 0; k < g_heads.n; k++) if (!wcscmp(g_heads.v[k].a, a)) dup++;
  if (dup) {
    size_t bl = wcslen(s) + 16;
    wchar_t *d = (wchar_t *)malloc(bl * sizeof(wchar_t));
    if (!d) oom();
    _snwprintf(d, bl, L"%ls-%d", s, dup);
    d[bl - 1] = 0;
    free(s);
    s = d;
  }
  padd(&g_heads, a, s);
}

static void heading(R *r, int h, const wchar_t *t, int tn, int li) {
  static const int SZ[7] = { 0, 40, 32, 28, 24, 22, 20 };
  static const int SB[7] = { 0, 360, 320, 260, 220, 200, 200 };
  static const int SA[7] = { 0, 160, 140, 100, 80, 60, 60 };
  const char *cb = (h <= 2 && !r->quote) ? "\\clbrdrb\\brdrs\\brdrw10\\brdrcf" RTF_STR(RTF_BORDER) : NULL;
  par_start(r, li, SB[h], cb ? 100 : SA[h], "\\keepn", cb);
  bf(&r->o, "{\\b\\fs%d\\cf%d ", SZ[h], h == 6 ? RTF_MUTED : RTF_HEADING);
  size_t st = r->o.n;
  inl(r, t, tn);
  wchar_t pl[512];
  int pn = rtf_plain(r->o.p + st, r->o.n - st, pl, 511);
  add_heading(pl, pn);
  bs(&r->o, "}");
  par_end(r);
  if (cb) r->sb_next = 140;
}

static void paragraph(R *r, Sl *L, int cnt, int li) {
  WBuf w = join(L, cnt);
  size_t mark = r->o.n;
  int pend = r->pending, sbn = r->sb_next, ats = r->at_start, lr = r->last_row;
  par_start(r, li, 0, r->tight ? 40 : 160, NULL, NULL);
  size_t st = r->o.n;
  inl(r, w.p, w.n);
  if (!pend && visible_empty(r->o.p + st, r->o.n - st)) {   /* only HTML tags: discard */
    r->o.n = mark; r->o.p[mark] = 0;
    r->sb_next = sbn; r->at_start = ats; r->last_row = lr; r->rowopen = 0;
  } else par_end(r);
  free(w.p);
}

static void cell_borders(Buf *o, const char *bg) {
  if (bg) bs(o, bg);
  bs(o, "\\clbrdrt\\brdrs\\brdrw10\\brdrcf" RTF_STR(RTF_BORDER) "\\clbrdrl\\brdrs\\brdrw10\\brdrcf" RTF_STR(RTF_BORDER)
        "\\clbrdrb\\brdrs\\brdrw10\\brdrcf" RTF_STR(RTF_BORDER) "\\clbrdrr\\brdrs\\brdrw10\\brdrcf" RTF_STR(RTF_BORDER));
}

static void code_block(R *r, Sl *L, int cnt, int strip, int li) {
  Buf *o = &r->o;
  flush_pending(r, li);
  int left = row_open(r, 1, li, 150, 1);
  cell_borders(o, "\\clcbpat" RTF_STR(RTF_CODE_BG));
  bf(o, "\\cellx%d", maxi(r->avail, left + 1440));
  prefix_fill(r);
  bs(o, "\\pard\\intbl\\plain\\sb120\\sa120\\f1\\fs19\\cf" RTF_STR(RTF_TEXT) " ");
  for (int k = 0; k < cnt; k++) {
    Sl x = L[k];
    int sp = 0;
    while (sp < strip && sp < x.n && x.s[sp] == ' ') sp++;
    x = adv(x, sp);
    if (k) bs(o, "\\line ");
    bstr(o, x.s, x.n);
  }
  bs(o, "\\cell\\row\n");
  r->sb_next = 180;
}

static void hr(R *r, int li) {
  flush_pending(r, li);
  int left = row_open(r, 1, li, 0, 1);
  bf(&r->o, "\\clbrdrb\\brdrs\\brdrw20\\brdrcf" RTF_STR(RTF_RULE) "\\cellx%d", maxi(r->avail, left + 1440));
  prefix_fill(r);
  bs(&r->o, "\\pard\\intbl\\plain\\sb0\\sa0\\fs6 \\cell\\row\n");
  r->sb_next = 200;
}

static void table_block(R *r, Sl *L, int cnt, int li) {
  Buf *o = &r->o;
  int al[MAXC], w[MAXC] = { 0 };
  int nc = delim_row(L[1], al, MAXC);
  Sl cells[MAXC];
  for (int ri = 0; ri < cnt; ri++) {
    if (ri == 1) continue;
    int k = split_cells(L[ri], cells, MAXC);
    for (int c = 0; c < k && c < nc; c++) {
      int len = cells[c].n > 50 ? 50 : cells[c].n;
      int tw = len * (ri == 0 ? 125 : 112) + 280;
      if (tw > w[c]) w[c] = tw;
    }
  }
  int sum = 0, avail = r->avail - li;
  if (avail < 2000) avail = 2000;
  for (int c = 0; c < nc; c++) { if (w[c] < 700) w[c] = 700; sum += w[c]; }
  if (sum > avail) for (int c = 0; c < nc; c++) { w[c] = (int)((long long)w[c] * avail / sum); if (w[c] < 300) w[c] = 300; }
  flush_pending(r, li);
  int body = 0;
  for (int ri = 0; ri < cnt; ri++) {
    if (ri == 1) continue;
    int k = split_cells(L[ri], cells, MAXC);
    if (ri > 0) r->last_row = 0;          /* rows of the same table: no spacer */
    int x = row_open(r, 1, li, 108, 1);
    for (int c = 0; c < nc; c++) {
      cell_borders(o, ri == 0 ? "\\clcbpat" RTF_STR(RTF_TABLE_HEAD) : (body & 1) ? "\\clcbpat" RTF_STR(RTF_ZEBRA) : NULL);
      x += w[c];
      bf(o, "\\cellx%d", x);
    }
    prefix_fill(r);
    for (int c = 0; c < nc; c++) {
      bf(o, "\\pard\\intbl\\plain\\%s\\sb60\\sa60\\f0\\fs21\\cf" RTF_STR(RTF_TEXT) " ", al[c] == 2 ? "qc" : al[c] == 3 ? "qr" : "ql");
      if (ri == 0) bs(o, "{\\b ");
      if (c < k) inl(r, cells[c].s, cells[c].n);
      if (ri == 0) bs(o, "}");
      bs(o, "\\cell");
    }
    bs(o, "\\row\n");
    if (ri) body++;
  }
  r->sb_next = 180;
}

static int quote_block(R *r, Sl *L, int n, int i, int li) {
  Sl *q = (Sl *)malloc(sizeof(Sl) * (size_t)(n - i));
  if (!q) oom();
  int qn = 0, j = i;
  while (j < n) {
    Sl x = L[j];
    int xi = ind_of(x);
    if (!blank(x) && xi <= 3 && x.s[xi] == '>') {
      Sl y = adv(x, xi + 1);
      if (y.n && y.s[0] == ' ') y = adv(y, 1);
      q[qn++] = y; j++; continue;
    }
    if (!blank(x) && qn > 0 && !blank(q[qn - 1]) && !starts_block(x)) { q[qn++] = x; j++; continue; }
    break;
  }
  static const wchar_t *AK[5] = { L"[!NOTE]", L"[!TIP]", L"[!IMPORTANT]", L"[!WARNING]", L"[!CAUTION]" };
  static const wchar_t *AL[5] = { L"\u2139  Note", L"\U0001F4A1  Tip", L"\u2757  Important", L"\u26A0  Warning", L"\u26D4  Caution" };
  int alert = 0, off = 0;
  if (qn > 0) {
    Sl f = trim(q[0]);
    for (int k = 0; k < 5; k++) if (f.n == (int)wcslen(AK[k]) && !_wcsnicmp(f.s, AK[k], (size_t)f.n)) { alert = k + 1; off = 1; }
  }
  if (r->last_row == 2 && r->quote == 0) { spacer(r, 200); r->last_row = 0; }   /* consecutive quotes: separate them */
  int lvl = r->quote < 8 ? r->quote : 7;
  int sl = r->qli[lvl], sc = r->qbars[lvl], sq = r->quote;
  r->qli[lvl] = li;
  r->qbars[lvl] = alert ? RTF_NOTE + alert - 1 : RTF_QUOTE_BAR;
  r->quote = lvl + 1;
  if (alert) {
    par_start(r, li + QW, 0, 60, NULL, NULL);
    bf(&r->o, "{\\b\\cf%d ", RTF_NOTE + alert - 1);
    bwz(&r->o, AL[alert - 1]);
    bs(&r->o, "}");
    par_end(r);
  }
  blocks(r, q + off, qn - off, li + QW);
  r->quote = sq;
  r->qli[lvl] = sl;
  r->qbars[lvl] = sc;
  r->sb_next = 120;
  free(q);
  return j;
}

static int list_block(R *r, Sl *L, int n, int i, int li) {
  LM m0;
  listm(L[i], &m0);
  flush_pending(r, li);
  Sl *buf = (Sl *)malloc(sizeof(Sl) * (size_t)(n - i + 1));
  int *ist = (int *)malloc(sizeof(int) * (size_t)(n - i + 2));
  if (!buf || !ist) oom();
  int ni = 0, nb = 0, loose = 0, k = i, stop = 0;
  while (k < n && !stop) {
    LM m;
    if (is_hr(L[k]) || !listm(L[k], &m) || !same_list(&m0, &m)) break;
    ist[ni++] = nb;
    buf[nb++] = adv(L[k], m.w);
    int W = m.w;
    k++;
    while (k < n) {
      Sl x = L[k];
      LM mm;
      if (blank(x)) {
        int q = k;
        while (q < n && blank(L[q])) q++;
        if (q < n && ind_of(L[q]) >= W) { while (k < q) buf[nb++] = L[k++]; loose = 1; continue; }
        if (q < n && !is_hr(L[q]) && listm(L[q], &mm) && same_list(&m0, &mm)) { loose = 1; k = q; break; }
        stop = 1;
        break;
      }
      if (ind_of(x) >= W) { buf[nb++] = adv(x, W); k++; continue; }
      if (listm(x, &mm) || is_hr(x)) break;
      if (nb > 0 && !blank(buf[nb - 1]) && !starts_block(x)) { buf[nb++] = adv(x, ind_of(x)); k++; continue; }
      stop = 1;
      break;
    }
  }
  ist[ni] = nb;
  int st = r->tight;
  r->tight = !loose;
  r->depth++;
  int mw = m0.ordered ? 460 : 360;
  for (int it = 0; it < ni; it++) {
    Sl *IL = buf + ist[it];
    int cnt = ist[it + 1] - ist[it];
    while (cnt > 0 && blank(IL[cnt - 1])) cnt--;
    wchar_t mk[24];
    int font = 0, col = RTF_TEXT;
    if (m0.ordered) _snwprintf(mk, 24, L"%d%lc", m0.num + it, (wint_t)m0.ch);
    else {
      static const wchar_t B[3] = { 0x2022, 0x25E6, 0x25AA };
      mk[0] = B[(r->depth - 1) % 3]; mk[1] = 0; font = 2; col = RTF_MUTED;
    }
    mk[23] = 0;
    if (cnt > 0) {
      Sl f = IL[0];
      if (f.n >= 3 && f.s[0] == '[' && f.s[2] == ']' && (f.s[1] == ' ' || f.s[1] == 'x' || f.s[1] == 'X') && (f.n == 3 || f.s[3] == ' ')) {
        int chk = f.s[1] != ' ';
        mk[0] = chk ? 0x2611 : 0x2610; mk[1] = 0; font = 2; col = chk ? RTF_GREEN : RTF_MUTED;
        IL[0] = adv(f, f.n > 3 ? 4 : 3);
      }
    }
    r->pending = 1;
    wcscpy(r->mark, mk);
    r->markf = font; r->markc = col; r->markw = mw;
    blocks(r, IL, cnt, li + mw);
    flush_pending(r, li + mw);
  }
  r->depth--;
  r->tight = st;
  if (!loose) r->sb_next = 120;
  free(buf); free(ist);
  return k;
}

static int deflist(R *r, Sl *L, int n, int i, int j, int li) {
  WBuf w = join(L + i, j - i);
  par_start(r, li, 0, 40, NULL, NULL);
  bs(&r->o, "{\\b ");
  inl(r, w.p, w.n);
  bs(&r->o, "}");
  par_end(r);
  free(w.p);
  while (j < n && deflist_line(L[j])) {
    int k = j + 1;
    while (k < n && !blank(L[k]) && !deflist_line(L[k]) && !starts_block(L[k])) k++;
    Sl first = adv(L[j], ind_of(L[j]) + 2);
    WBuf d = {0};
    wput(&d, first.s, first.n);
    for (int q = j + 1; q < k; q++) { Sl y = adv(L[q], ind_of(L[q])); wputc(&d, '\n'); wput(&d, y.s, y.n); }
    par_start(r, li + 480, 0, 80, NULL, NULL);
    inl(r, d.p, d.n);
    par_end(r);
    free(d.p);
    j = k;
    int q = j;
    while (q < n && blank(L[q])) q++;
    if (q > j && q < n && deflist_line(L[q])) j = q;
  }
  r->sb_next = 120;
  return j;
}

static void blocks(R *r, Sl *L, int n, int li) {
  int i = 0;
  while (i < n) {
    Sl l = L[i], t;
    if (blank(l)) { i++; continue; }
    int ind = ind_of(l), h, fl;
    wchar_t fc;
    LM m;
    if (ind >= 4) {
      int j = i;
      while (j < n && (blank(L[j]) || ind_of(L[j]) >= 4)) j++;
      int e = j;
      while (e > i && blank(L[e - 1])) e--;
      code_block(r, L + i, e - i, 4, li);
      i = j; continue;
    }
    if (fence(l, &fc, &fl)) {
      int j = i + 1;
      while (j < n && !fence_close(L[j], fc, fl)) j++;
      code_block(r, L + i + 1, j - i - 1, ind, li);
      i = j < n ? j + 1 : j; continue;
    }
    if (l.n - ind >= 4 && !wcsncmp(l.s + ind, L"<!--", 4)) {
      int j = i;
      while (j < n && !sl_has(L[j], L"-->")) j++;
      i = j + 1; continue;
    }
    if ((h = atx(l, &t))) { heading(r, h, t.s, t.n, li); i++; continue; }
    if (is_hr(l)) { hr(r, li); i++; continue; }
    if (is_quote(l)) { i = quote_block(r, L, n, i, li); continue; }
    if (listm(l, &m)) { i = list_block(r, L, n, i, li); continue; }
    if (i + 1 < n && has_pipe(l) && is_table(l, L[i + 1])) {
      int j = i + 2;
      while (j < n && !blank(L[j]) && has_pipe(L[j])) j++;
      table_block(r, L + i, j - i, li);
      i = j; continue;
    }
    int j = i + 1, sx = 0;
    while (j < n) {
      Sl x = L[j];
      if (blank(x)) break;
      if ((sx = setext(x))) break;
      if (starts_block(x) || deflist_line(x)) break;
      if (j + 1 < n && has_pipe(x) && is_table(x, L[j + 1])) break;
      j++;
    }
    if (sx) {
      WBuf w = join(L + i, j - i);
      heading(r, sx, w.p, w.n, li);
      free(w.p);
      i = j + 1; continue;
    }
    if (j < n && deflist_line(L[j])) { i = deflist(r, L, n, i, j, li); continue; }
    paragraph(r, L + i, j - i, li);
    i = j;
  }
}

static const char RTF_HEAD_PRE[] =
  "{\\rtf1\\ansi\\ansicpg1252\\deff0\\uc1"
  "{\\fonttbl{\\f0\\fswiss\\fcharset0 Segoe UI;}{\\f1\\fmodern\\fcharset0 Consolas;}"
  "{\\f2\\fnil\\fcharset0 Segoe UI Symbol;}{\\f3\\fnil\\fcharset0 Segoe UI Emoji;}}"
  "{\\colortbl;";

static void rtf_colors(Buf *b, int dark) {
  const Theme *th = &THEMES[dark ? 1 : 0];
  for (int r = RTF_TEXT; r <= RTF_CAUTION; r++)
    bf(b, "\\red%d\\green%d\\blue%d;",
       GetRValue(th->doc[r]), GetGValue(th->doc[r]), GetBValue(th->doc[r]));
}

static const char RTF_HEAD_POST[] = "}\\viewkind4\n";

static char *md_to_rtf(const wchar_t *src, int avail, int dark, size_t *outlen) {
  WBuf t = {0};
  int col = 0;
  wput(&t, L"", 0);
  for (const wchar_t *p = src; *p; p++) {       /* tabs -> spaces (tab stop 4) */
    if (*p == '\t') { int k = 4 - (col % 4); while (k--) { wputc(&t, ' '); col++; } }
    else { wputc(&t, *p); col = *p == '\n' ? 0 : col + 1; }
  }
  int nl = 1;
  for (int k = 0; k < t.n; k++) if (t.p[k] == '\n') nl++;
  Sl *L = (Sl *)malloc(sizeof(Sl) * (size_t)nl);
  if (!L) oom();
  int n = 0, st = 0;
  for (int k = 0; k <= t.n; k++)
    if (k == t.n || t.p[k] == '\n') { L[n].s = t.p + st; L[n].n = k - st; n++; st = k + 1; }

  pclear(&g_refs); pclear(&g_foots); pclear(&g_links); pclear(&g_heads);

  /* pre-pass: reference link definitions and footnotes */
  wchar_t fc = 0; int fl = 0, infence = 0;
  for (int k = 0; k < n; k++) {
    Sl x = L[k];
    if (infence) { if (fence_close(x, fc, fl)) infence = 0; continue; }
    if (fence(x, &fc, &fl)) { infence = 1; continue; }
    int i0 = ind_of(x);
    if (i0 > 3 || i0 >= x.n || x.s[i0] != '[') continue;
    int q = i0 + 1;
    while (q < x.n && x.s[q] != ']') q++;
    if (q + 1 >= x.n || x.s[q + 1] != ':' || q == i0 + 1) continue;
    const wchar_t *lab = x.s + i0 + 1;
    int ln = q - i0 - 1;
    Sl rest = trim(adv(x, q + 2));
    if (lab[0] == '^') {
      if (ln < 2) continue;
      WBuf fb = {0};
      wput(&fb, rest.s, rest.n);
      int k2 = k + 1;
      while (k2 < n && !blank(L[k2]) && ind_of(L[k2]) >= 2) {
        Sl y = trim(L[k2]);
        wputc(&fb, '\n'); wput(&fb, y.s, y.n);
        L[k2].n = 0; k2++;
      }
      padd(&g_foots, wdup(lab + 1, ln - 1), fb.p);
      L[k].n = 0;
      k = k2 - 1;
    } else {
      if (!rest.n) continue;
      int e = 0;
      if (rest.s[0] == '<') {
        e = 1;
        while (e < rest.n && rest.s[e] != '>') e++;
        padd(&g_refs, wdup(lab, ln), wdup(rest.s + 1, e - 1));
      } else {
        while (e < rest.n && rest.s[e] != ' ') e++;
        padd(&g_refs, wdup(lab, ln), wdup(rest.s, e));
      }
      L[k].n = 0;
    }
  }

  R r;
  memset(&r, 0, sizeof r);
  r.avail = avail;
  r.at_start = 1;
  bs(&r.o, RTF_HEAD_PRE);
  rtf_colors(&r.o, dark);
  bs(&r.o, RTF_HEAD_POST);
  blocks(&r, L, n, 0);
  if (g_foots.n) {
    hr(&r, 0);
    for (int k = 0; k < g_foots.n; k++) {
      par_start(&r, 0, 0, 60, NULL, NULL);
      bf(&r.o, "{\\fs18 {\\super\\cf%d [%d]} ", RTF_LINK, k + 1);
      inl(&r, g_foots.v[k].b, (int)wcslen(g_foots.v[k].b));
      bs(&r.o, "}");
      par_end(&r);
    }
  }
  bs(&r.o, "}");
  free(L);
  free(t.p);
  *outlen = r.o.n;
  return r.o.p;
}

/* ------------------------------------------------------------------ */
/* file                                                                 */
/* ------------------------------------------------------------------ */
#ifdef MDR_TEST
static wchar_t g_testLog[MAX_PATH];
static int g_testChecks, g_testFail, g_testSkip;

static void test_log_reset(void) {
  DWORD n = GetModuleFileNameW(NULL, g_testLog, MAX_PATH);
  wchar_t *slash = (n > 0 && n < MAX_PATH) ? wcsrchr(g_testLog, L'\\') : NULL;
  if (slash && (size_t)(slash - g_testLog) + 13 < MAX_PATH)
    wcscpy(slash + 1, L"mdr_test.log");
  else
    wcscpy(g_testLog, L"mdr_test.log");
  FILE *f = _wfopen(g_testLog, L"w, ccs=UTF-8");   /* truncate once per run */
  if (f) fclose(f);
  g_testChecks = g_testFail = g_testSkip = 0;
}

static void tlog(const wchar_t *fmt, ...) {
  FILE *f = _wfopen(g_testLog[0] ? g_testLog : L"mdr_test.log", L"a, ccs=UTF-8");
  if (!f) return;
  va_list a; va_start(a, fmt); vfwprintf(f, fmt, a); va_end(a);
  fputwc(L'\n', f); fclose(f);
}
#endif

static void show_err(const wchar_t *fmt, const wchar_t *arg) {
  wchar_t msg[PATHMAX + 256];
  _snwprintf(msg, PATHMAX + 256, fmt, arg);
  msg[PATHMAX + 255] = 0;
#ifdef MDR_TEST
  tlog(L"error: %ls", msg);
  g_testFail++;
#else
  MessageBoxW(g_wnd, msg, APP_NAME, MB_ICONERROR);
#endif
}

static wchar_t *decode_text(const unsigned char *b, DWORD n, int *enc, int *crlf) {
  wchar_t *w;
  int wn;
  if (n >= 2 && b[0] == 0xFF && b[1] == 0xFE) {
    *enc = ENC_UTF16;
    wn = (int)((n - 2) / 2);
    w = (wchar_t *)malloc(((size_t)wn + 1) * sizeof(wchar_t));
    if (!w) oom();
    memcpy(w, b + 2, (size_t)wn * sizeof(wchar_t));
  } else {
    const char *p = (const char *)b;
    int len = (int)n, cp = CP_UTF8, fl = MB_ERR_INVALID_CHARS;
    *enc = ENC_UTF8;
    if (n >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) { p += 3; len -= 3; *enc = ENC_UTF8BOM; }
    wn = len ? MultiByteToWideChar(cp, fl, p, len, NULL, 0) : 0;
    if (len && !wn) { cp = CP_ACP; fl = 0; *enc = ENC_ANSI; wn = MultiByteToWideChar(cp, fl, p, len, NULL, 0); }
    w = (wchar_t *)malloc(((size_t)wn + 1) * sizeof(wchar_t));
    if (!w) oom();
    if (wn) MultiByteToWideChar(cp, fl, p, len, w, wn);
  }
  int k = 0, c = 0;
  for (int i = 0; i < wn; i++) {
    if (w[i] == '\r') { if (i + 1 < wn && w[i + 1] == '\n') { c++; continue; } w[k++] = '\n'; }
    else if (w[i]) w[k++] = w[i];
  }
  w[k] = 0;
  *crlf = c > 0 || k == 0;
  return w;
}

static void set_path(const wchar_t *p) {
  if (!GetFullPathNameW(p, PATHMAX, g_path, NULL)) wcsncpy(g_path, p, PATHMAX - 1);
  wcscpy(g_dir, g_path);
  wchar_t *s = wcsrchr(g_dir, '\\');
  if (s) *s = 0;
}

static void update_title(void) {
  wchar_t t[PATHMAX + 64];
  const wchar_t *name = g_path[0] ? wcsrchr(g_path, '\\') : NULL;
  name = name ? name + 1 : (g_path[0] ? g_path : L"Untitled");
  _snwprintf(t, PATHMAX + 64, L"%ls%ls \u2014 %ls", g_dirty ? L"\u25CF " : L"", name, APP_NAME);
  t[PATHMAX + 63] = 0;
  SetWindowTextW(g_wnd, t);
  InvalidateRect(g_btnSave, NULL, FALSE);
}

static void pull_text(void) {
  if (!g_edit || !SendMessageW(g_re, EM_GETMODIFY, 0, 0)) return;
  GETTEXTLENGTHEX gl = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
  LRESULT len = SendMessageW(g_re, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
  if (len < 0) len = 0;
  wchar_t *b = (wchar_t *)malloc(((size_t)len + 2) * sizeof(wchar_t));
  if (!b) oom();
  GETTEXTEX gt;
  memset(&gt, 0, sizeof gt);
  gt.cb = (DWORD)(((size_t)len + 1) * sizeof(wchar_t));
  gt.flags = GT_DEFAULT;
  gt.codepage = 1200;
  LRESULT got = SendMessageW(g_re, EM_GETTEXTEX, (WPARAM)&gt, (LPARAM)b);
  if (got < 0) got = 0;
  b[got] = 0;
  for (LRESULT i = 0; i < got; i++) if (b[i] == '\r' || b[i] == '\v') b[i] = '\n';
  free(g_src);
  g_src = b;
  SendMessageW(g_re, EM_SETMODIFY, FALSE, 0);
}

static int write_bytes(const wchar_t *path, const void *data, DWORD n) {
  HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE) return 0;
  DWORD wr = 0;
  BOOL ok = WriteFile(h, data, n, &wr, NULL) && wr == n;
  ok = CloseHandle(h) && ok;
  return ok;
}

static int save_file(const wchar_t *path) {
  pull_text();
  size_t n = wcslen(g_src), extra = 0;
  if (g_crlf) for (size_t i = 0; i < n; i++) if (g_src[i] == '\n') extra++;
  wchar_t *t = (wchar_t *)malloc((n + extra + 1) * sizeof(wchar_t));
  if (!t) oom();
  size_t k = 0;
  for (size_t i = 0; i < n; i++) { if (g_crlf && g_src[i] == '\n') t[k++] = '\r'; t[k++] = g_src[i]; }
  t[k] = 0;
  char *bytes = NULL;
  DWORD bn = 0;
  if (g_enc == ENC_ANSI) {
    BOOL used = FALSE;
    int m = k ? WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, t, (int)k, NULL, 0, NULL, &used) : 0;
    if (!used) {
      bytes = (char *)malloc((size_t)m + 1);
      if (!bytes) oom();
      if (m) WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, t, (int)k, bytes, m, NULL, NULL);
      bn = (DWORD)m;
    } else g_enc = ENC_UTF8;    /* has characters outside ANSI: save as UTF-8 */
  }
  if (g_enc == ENC_UTF16) {
    bn = (DWORD)(2 + k * 2);
    bytes = (char *)malloc(bn);
    if (!bytes) oom();
    bytes[0] = (char)0xFF; bytes[1] = (char)0xFE;
    memcpy(bytes + 2, t, k * 2);
  } else if (g_enc != ENC_ANSI) {
    int bom = g_enc == ENC_UTF8BOM ? 3 : 0;
    int m = k ? WideCharToMultiByte(CP_UTF8, 0, t, (int)k, NULL, 0, NULL, NULL) : 0;
    bytes = (char *)malloc((size_t)m + 4);
    if (!bytes) oom();
    if (bom) memcpy(bytes, "\xEF\xBB\xBF", 3);
    if (m) WideCharToMultiByte(CP_UTF8, 0, t, (int)k, bytes + bom, m, NULL, NULL);
    bn = (DWORD)(m + bom);
  }
  free(t);
  /* write to a temporary file, then replace (the original is not corrupted on failure) */
  wchar_t tmp[PATHMAX + 16];
  _snwprintf(tmp, PATHMAX + 16, L"%ls.mdrtmp", path);
  tmp[PATHMAX + 15] = 0;
  int ok = 0;
  if (write_bytes(tmp, bytes, bn)) {
    if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES)
      ok = ReplaceFileW(path, tmp, NULL, REPLACEFILE_IGNORE_MERGE_ERRORS, NULL, NULL) || MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING);
    else ok = MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING);
    if (!ok) DeleteFileW(tmp);
  }
  if (!ok) ok = write_bytes(path, bytes, bn);
  free(bytes);
  if (!ok) { show_err(L"Could not save the file:\n%ls", path); return 0; }
  return 1;
}

/* ------------------------------------------------------------------ */
/* RichEdit: display modes                                              */
/* ------------------------------------------------------------------ */
typedef struct { const char *p; size_t n, pos; } StreamSrc;
static DWORD CALLBACK stream_cb(DWORD_PTR cookie, LPBYTE buf, LONG cb, LONG *pcb) {
  StreamSrc *s = (StreamSrc *)cookie;
  size_t k = s->n - s->pos;
  if (k > (size_t)cb) k = (size_t)cb;
  memcpy(buf, s->p + s->pos, k);
  s->pos += k;
  *pcb = (LONG)k;
  return 0;
}

static double get_scroll_ratio(void) {
  SCROLLINFO si = { sizeof si, SIF_ALL, 0, 0, 0, 0, 0 };
  POINT p = { 0, 0 };
  GetScrollInfo(g_re, SB_VERT, &si);
  SendMessageW(g_re, EM_GETSCROLLPOS, 0, (LPARAM)&p);
  int range = si.nMax - (int)si.nPage + 1;
  return range > 0 ? (double)p.y / range : 0.0;
}
static void set_scroll_ratio(double r) {
  SCROLLINFO si = { sizeof si, SIF_ALL, 0, 0, 0, 0, 0 };
  GetScrollInfo(g_re, SB_VERT, &si);
  int range = si.nMax - (int)si.nPage + 1;
  POINT p = { 0, range > 0 ? (int)(r * range) : 0 };
  SendMessageW(g_re, EM_SETSCROLLPOS, 0, (LPARAM)&p);
}

static int re_width(void) { RECT rc; GetClientRect(g_re, &rc); return rc.right; }

static int calc_avail(void) {
  int zn = 0, zd = 0;
  SendMessageW(g_re, EM_GETZOOM, (WPARAM)&zn, (LPARAM)&zd);
  int px = re_width() - 2 * S(MARGIN);
  if (px < 200) px = 200;
  int tw = MulDiv(px, 1440, g_dpi);
  if (zn > 0 && zd > 0) tw = MulDiv(tw, zd, zn);
  return tw - 80;
}

static void set_rect(void) {
  RECT rc;
  GetClientRect(g_re, &rc);
  int m = S(MARGIN);
  if (rc.right > 3 * m) { rc.left += m; rc.right -= m; }
  rc.top += S(12);
  SendMessageW(g_re, EM_SETRECT, 0, (LPARAM)&rc);
}

static void layout(void);
static void tools_show(int show);
#define TB_H 42

static void ui_mode_changed(void) {
  tools_show(g_edit);
  layout();
  InvalidateRect(g_btnToggle, NULL, FALSE);
  RECT rc;
  GetClientRect(g_wnd, &rc);
  rc.bottom = S(BAR_H) + S(TB_H);
  InvalidateRect(g_wnd, &rc, FALSE);
}

static void render_view(int keepScroll) {
  double ratio = keepScroll ? get_scroll_ratio() : 0.0;
  int zn = 0, zd = 0;
  SendMessageW(g_re, EM_GETZOOM, (WPARAM)&zn, (LPARAM)&zd);
  const wchar_t *src = g_src ? g_src : L"";
  size_t len = 0;
  char *rtf = md_to_rtf(src, calc_avail(), g_dark, &len);
  g_widthdep = 1;
  g_renderW = re_width();
  g_loading = 1;
  SendMessageW(g_re, WM_SETREDRAW, FALSE, 0);
  SetWindowTextW(g_re, L"");
  SendMessageW(g_re, EM_EMPTYUNDOBUFFER, 0, 0);
  SendMessageW(g_re, EM_SETTEXTMODE, TM_RICHTEXT | TM_MULTILEVELUNDO | TM_MULTICODEPAGE, 0);
  StreamSrc ss = { rtf, len, 0 };
  EDITSTREAM es = { (DWORD_PTR)&ss, 0, stream_cb };
  SendMessageW(g_re, EM_STREAMIN, SF_RTF, (LPARAM)&es);
  free(rtf);
  SendMessageW(g_re, EM_SETREADONLY, TRUE, 0);
  SendMessageW(g_re, EM_EMPTYUNDOBUFFER, 0, 0);
  SendMessageW(g_re, EM_SETMODIFY, FALSE, 0);
  if (zn > 0 && zd > 0) SendMessageW(g_re, EM_SETZOOM, (WPARAM)zn, (LPARAM)zd);
  CHARRANGE cr = { 0, 0 };
  SendMessageW(g_re, EM_EXSETSEL, 0, (LPARAM)&cr);
  SendMessageW(g_re, WM_SETREDRAW, TRUE, 0);
  set_scroll_ratio(ratio);
  InvalidateRect(g_re, NULL, TRUE);
  g_loading = 0;
  g_edit = 0;
  if (GetFocus() == g_re) HideCaret(g_re);
  ui_mode_changed();
}

static void enter_edit(void) {
  double ratio = get_scroll_ratio();
  int zn = 0, zd = 0;
  SendMessageW(g_re, EM_GETZOOM, (WPARAM)&zn, (LPARAM)&zd);
  g_loading = 1;
  SendMessageW(g_re, WM_SETREDRAW, FALSE, 0);
  SetWindowTextW(g_re, L"");
  SendMessageW(g_re, EM_EMPTYUNDOBUFFER, 0, 0);
  SendMessageW(g_re, EM_SETTEXTMODE, TM_PLAINTEXT | TM_MULTILEVELUNDO | TM_MULTICODEPAGE, 0);

  CHARFORMAT2W cf;
  memset(&cf, 0, sizeof cf);
  cf.cbSize = sizeof cf;
  cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR | CFM_BOLD | CFM_ITALIC | CFM_UNDERLINE | CFM_STRIKEOUT | CFM_BACKCOLOR | CFM_LINK | CFM_CHARSET;
  cf.dwEffects = CFE_AUTOBACKCOLOR;
  cf.yHeight = 220;
  cf.crTextColor = theme()->re_fg;
  cf.bCharSet = DEFAULT_CHARSET;
  wcscpy(cf.szFaceName, L"Consolas");
  SendMessageW(g_re, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
  SendMessageW(g_re, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);

  PARAFORMAT2 pf;
  memset(&pf, 0, sizeof pf);
  pf.cbSize = sizeof pf;
  pf.dwMask = PFM_STARTINDENT | PFM_RIGHTINDENT | PFM_OFFSET | PFM_SPACEBEFORE | PFM_SPACEAFTER |
              PFM_LINESPACING | PFM_ALIGNMENT | PFM_BORDER | PFM_TABSTOPS | PFM_SHADING | PFM_NUMBERING;
  pf.wAlignment = PFA_LEFT;
  pf.bLineSpacingRule = 5;
  pf.dyLineSpacing = 24;            /* 1.2 lines */
  pf.cTabCount = 32;
  for (int k = 0; k < 32; k++) pf.rgxTabs[k] = (k + 1) * 528;
  SendMessageW(g_re, EM_SETSEL, 0, -1);
  SendMessageW(g_re, EM_SETPARAFORMAT, 0, (LPARAM)&pf);

  size_t n = g_src ? wcslen(g_src) : 0;
  wchar_t *t = (wchar_t *)malloc((n + 1) * sizeof(wchar_t));
  if (!t) oom();
  for (size_t i = 0; i < n; i++) t[i] = g_src[i] == '\n' ? '\r' : g_src[i];
  t[n] = 0;
  SetWindowTextW(g_re, t);
  free(t);

  SendMessageW(g_re, EM_SETREADONLY, FALSE, 0);
  SendMessageW(g_re, EM_EMPTYUNDOBUFFER, 0, 0);
  SendMessageW(g_re, EM_SETMODIFY, FALSE, 0);
  if (zn > 0 && zd > 0) SendMessageW(g_re, EM_SETZOOM, (WPARAM)zn, (LPARAM)zd);
  SendMessageW(g_re, WM_SETREDRAW, TRUE, 0);
  set_scroll_ratio(ratio);
  POINTL pt = { 2, 2 };
  LRESULT cp = SendMessageW(g_re, EM_CHARFROMPOS, 0, (LPARAM)&pt);
  CHARRANGE cr = { (LONG)cp, (LONG)cp };
  SendMessageW(g_re, EM_EXSETSEL, 0, (LPARAM)&cr);
  InvalidateRect(g_re, NULL, TRUE);
  g_loading = 0;
  g_edit = 1;
  ui_mode_changed();
}

static void toggle_mode(void) {
  if (g_edit) { pull_text(); render_view(1); }
  else { enter_edit(); SetFocus(NULL); }   /* recreates the text caret */
  SetFocus(g_re);
}

/* ------------------------------------------------------------------ */
/* theme                                                                */
/* ------------------------------------------------------------------ */
/* Windows preference: AppsUseLightTheme == 0 means dark. */
static int system_is_dark(void) {
  HKEY k;
  DWORD val = 1, sz = sizeof val, type = 0;
  LSTATUS st;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                    0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return 0;
  st = RegQueryValueExW(k, L"AppsUseLightTheme", NULL, &type, (LPBYTE)&val, &sz);
  RegCloseKey(k);
  if (st != ERROR_SUCCESS || type != REG_DWORD) return 0;
  return val == 0;
}

/* Dark title bar. dwmapi is resolved dynamically so the binary keeps zero non-OS dependencies. */
static void set_titlebar_dark(HWND h, int dark) {
  typedef HRESULT (WINAPI *DwmSetAttr)(HWND, DWORD, LPCVOID, DWORD);
  static DwmSetAttr fn;
  static int tried;
  if (!tried) { HMODULE m; tried = 1; m = LoadLibraryW(L"dwmapi.dll"); if (m) fn = (DwmSetAttr)GetProcAddress(m, "DwmSetWindowAttribute"); }
  if (fn) {
    BOOL v = dark ? TRUE : FALSE;
    if (FAILED(fn(h, 20, &v, sizeof v))) fn(h, 19, &v, sizeof v);   /* pre-20H1 builds use attribute 19 */
  }
  if (IsWindowVisible(h))
    SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

/* Scrollbar / tooltip visual style. NULL restores the default light style; "" would disable theming. */
static void set_ctrl_theme(HWND h, const wchar_t *subApp) {
  typedef HRESULT (WINAPI *SetWndTheme)(HWND, LPCWSTR, LPCWSTR);
  static SetWndTheme fn;
  static int tried;
  if (!h) return;
  if (!tried) { HMODULE m; tried = 1; m = LoadLibraryW(L"uxtheme.dll"); if (m) fn = (SetWndTheme)GetProcAddress(m, "SetWindowTheme"); }
  if (!fn) return;
  fn(h, subApp, NULL);
  SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

/* Applies the current theme to the whole window. updateContent re-styles the document itself. */
static void apply_theme(int updateContent) {
  const Theme *th = theme();
  const wchar_t *sub = g_dark ? L"DarkMode_Explorer" : NULL;
  set_titlebar_dark(g_wnd, g_dark);
  set_ctrl_theme(g_re, sub);
  set_ctrl_theme(g_tip, sub);
  if (g_btnTheme) SetWindowTextW(g_btnTheme, g_dark ? L"Light" : L"Dark");
  SendMessageW(g_re, EM_SETBKGNDCOLOR, 0, th->re_bg);
  if (updateContent) {
    if (!g_edit) render_view(1);
    else {                                    /* recolor in place: text, selection, scroll and undo survive */
      LRESULT wasMod = SendMessageW(g_re, EM_GETMODIFY, 0, 0);
      int prevLoad = g_loading;
      CHARFORMAT2W cf;
      g_loading = 1;
      memset(&cf, 0, sizeof cf);
      cf.cbSize = sizeof cf;
      cf.dwMask = CFM_COLOR | CFM_BACKCOLOR;
      cf.dwEffects = CFE_AUTOBACKCOLOR;
      cf.crTextColor = th->re_fg;
      SendMessageW(g_re, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
      SendMessageW(g_re, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
      SendMessageW(g_re, EM_SETMODIFY, wasMod ? TRUE : FALSE, 0);
      g_loading = prevLoad;
    }
  }
  RedrawWindow(g_wnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

static void toggle_theme(void) { g_themeOverride = 1; g_dark = !g_dark; apply_theme(1); }

static int load_file(const wchar_t *path) {
  DWORD n = 0;
  unsigned char *b = read_all(path, &n, 512u << 20);
  if (!b) { show_err(L"Could not open the file:\n%ls", path); return 0; }
  int enc, crlf;
  wchar_t *w = decode_text(b, n, &enc, &crlf);
  free(b);
  free(g_src);
  g_src = w;
  g_enc = enc;
  g_crlf = crlf;
  set_path(path);
  g_dirty = 0;
  render_view(0);
  update_title();
  return 1;
}

static int cmd_save(int as) {
  wchar_t p[PATHMAX];
  wcscpy(p, g_path);
  if (as || !g_path[0]) {
    if (!g_path[0]) wcscpy(p, L"document.md");
    OPENFILENAMEW of;
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of;
    of.hwndOwner = g_wnd;
    of.lpstrFilter = L"Markdown (*.md)\0*.md;*.markdown\0Text (*.txt)\0*.txt\0All files\0*.*\0";
    of.lpstrFile = p;
    of.nMaxFile = PATHMAX;
    of.lpstrDefExt = L"md";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&of)) return 0;
  }
  if (!save_file(p)) return 0;
  set_path(p);
  g_dirty = 0;
  update_title();
  return 1;
}

static int confirm_discard(void) {
  if (!g_dirty) return 1;
  int r = MessageBoxW(g_wnd, L"The file has been modified.\nDo you want to save the changes?", APP_NAME, MB_YESNOCANCEL | MB_ICONWARNING);
  if (r == IDCANCEL) return 0;
  if (r == IDYES) return cmd_save(0);
  return 1;
}

static void cmd_open(void) {
  if (!confirm_discard()) return;
  wchar_t p[PATHMAX] = L"";
  OPENFILENAMEW of;
  memset(&of, 0, sizeof of);
  of.lStructSize = sizeof of;
  of.hwndOwner = g_wnd;
  of.lpstrFilter = L"Markdown (*.md;*.markdown)\0*.md;*.markdown;*.mdown;*.mkd\0Text (*.txt)\0*.txt\0All files\0*.*\0";
  of.lpstrFile = p;
  of.nMaxFile = PATHMAX;
  of.lpstrInitialDir = g_dir[0] ? g_dir : NULL;
  of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
  if (GetOpenFileNameW(&of)) load_file(p);
}

/* ------------------------------------------------------------------ */
/* links                                                                */
/* ------------------------------------------------------------------ */
static void goto_anchor(const wchar_t *frag) {
  wchar_t dec[512];
  url_decode(frag, (int)wcslen(frag), dec, 512);
  wchar_t *slug = slugify(dec, (int)wcslen(dec));
  int idx = -1;
  for (int k = 0; k < g_heads.n; k++) if (!wcscmp(g_heads.v[k].b, slug)) { idx = k; break; }
  free(slug);
  if (idx < 0) return;
  const wchar_t *text = g_heads.v[idx].a;
  if (!*text) return;
  int skip = 0;                     /* headings with the same text before this one */
  for (int k = 0; k < idx; k++) if (!wcscmp(g_heads.v[k].a, text)) skip++;
  FINDTEXTEXW ft;
  ft.chrg.cpMin = 0; ft.chrg.cpMax = -1;
  ft.lpstrText = text;
  for (;;) {
    LRESULT cp = SendMessageW(g_re, EM_FINDTEXTEXW, FR_DOWN | FR_MATCHCASE, (LPARAM)&ft);
    if (cp < 0) return;
    CHARRANGE cr = ft.chrgText;
    wchar_t around[3] = { 0 };
    TEXTRANGEW tr;
    tr.chrg.cpMin = cr.cpMin > 0 ? cr.cpMin - 1 : 0;
    tr.chrg.cpMax = cr.cpMin;
    tr.lpstrText = around;
    if (cr.cpMin > 0) SendMessageW(g_re, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
    int startPara = cr.cpMin == 0 || around[0] < 0x20 || (around[0] >= 0xFFF9 && around[0] <= 0xFFFB);
    SendMessageW(g_re, EM_EXSETSEL, 0, (LPARAM)&cr);
    CHARFORMAT2W cf;
    memset(&cf, 0, sizeof cf);
    cf.cbSize = sizeof cf;
    SendMessageW(g_re, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    if (startPara && (cf.dwEffects & CFE_BOLD)) {
      if (skip-- == 0) {
        CHARRANGE c0 = { cr.cpMin, cr.cpMin };
        SendMessageW(g_re, EM_EXSETSEL, 0, (LPARAM)&c0);
        LRESULT line = SendMessageW(g_re, EM_EXLINEFROMCHAR, 0, cr.cpMin);
        LRESULT first = SendMessageW(g_re, EM_GETFIRSTVISIBLELINE, 0, 0);
        SendMessageW(g_re, EM_LINESCROLL, 0, line - first);
        return;
      }
    }
    ft.chrg.cpMin = cr.cpMax;
  }
}

static int ends_with_i(const wchar_t *s, const wchar_t *e) {
  size_t a = wcslen(s), b = wcslen(e);
  return a >= b && !_wcsicmp(s + a - b, e);
}

static void activate_url(const wchar_t *u) {
#ifdef MDR_TEST
  tlog(L"  -> activate '%ls'", u);
  if (u[0] == '#') goto_anchor(u + 1);
  return;
#endif
  if (u[0] == '#') { goto_anchor(u + 1); return; }
  int un = (int)wcslen(u);
  if (!_wcsnicmp(u, L"http://", 7) || !_wcsnicmp(u, L"https://", 8) || !_wcsnicmp(u, L"mailto:", 7) || !_wcsnicmp(u, L"ftp://", 6)) {
    ShellExecuteW(g_wnd, L"open", u, NULL, NULL, SW_SHOWNORMAL);
    return;
  }
  if (has_scheme(u, un) && _wcsnicmp(u, L"file:", 5)) {
    show_err(L"Unsupported link type:\n%ls", u);
    return;
  }
  wchar_t raw[PATHMAX], path[PATHMAX];
  wcsncpy(raw, u, PATHMAX - 1);
  raw[PATHMAX - 1] = 0;
  wchar_t *frag = wcschr(raw, '#');
  if (frag) *frag++ = 0;
  if (!resolve_local(raw, (int)wcslen(raw), path, PATHMAX)) { show_err(L"Invalid link:\n%ls", u); return; }
  DWORD at = GetFileAttributesW(path);
  if (at == INVALID_FILE_ATTRIBUTES) { show_err(L"File not found:\n%ls", path); return; }
  if (!(at & FILE_ATTRIBUTE_DIRECTORY) && (ends_with_i(path, L".md") || ends_with_i(path, L".markdown") || ends_with_i(path, L".mdown") ||
                                           ends_with_i(path, L".mkd") || ends_with_i(path, L".txt"))) {
    if (confirm_discard() && load_file(path) && frag && *frag) goto_anchor(frag);
    return;
  }
  wchar_t msg[PATHMAX + 128];
  _snwprintf(msg, PATHMAX + 128, L"Open this item with the default Windows program?\n\n%ls", path);
  msg[PATHMAX + 127] = 0;
  if (MessageBoxW(g_wnd, msg, APP_NAME, MB_YESNO | MB_ICONQUESTION) == IDYES)
    ShellExecuteW(g_wnd, L"open", path, NULL, NULL, SW_SHOWNORMAL);
}

/* extracts the URL from 'HYPERLINK "url"' */
static int parse_hyperlink(const wchar_t *t, int len, wchar_t *out, int cap, int *endpos) {
  const wchar_t *last = NULL;
  for (int i = 0; i + 11 <= len; i++) if (!wcsncmp(t + i, L"HYPERLINK \"", 11)) last = t + i;
  if (!last) return 0;
  const wchar_t *a = last + 11, *e = a;
  while (e < t + len && *e != '"') e++;
  if (e >= t + len) return 0;
  int k = (int)(e - a);
  if (k >= cap) k = cap - 1;
  memcpy(out, a, (size_t)k * sizeof(wchar_t));
  out[k] = 0;
  if (endpos) *endpos = (int)(e - t);
  return 1;
}

static void on_link(CHARRANGE cr) {
  static wchar_t url[PATHMAX], txt[4100];
  int a = cr.cpMin, b = cr.cpMax, found = 0;
  if (b - a > 4096) b = a + 4096;
  TEXTRANGEW tr;
  tr.chrg.cpMin = a; tr.chrg.cpMax = b; tr.lpstrText = txt;
  int len = (int)SendMessageW(g_re, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
#ifdef MDR_TEST
  tlog(L"  EN_LINK range=[%d,%d] text='%ls'", a, b, txt);
#endif
  if (parse_hyperlink(txt, len, url, PATHMAX, NULL)) found = 1;
  if (!found && a > 0) {                     /* hidden instruction right before the text */
    static wchar_t prev[2100];
    TEXTRANGEW tp;
    tp.chrg.cpMin = a > 2048 ? a - 2048 : 0; tp.chrg.cpMax = a; tp.lpstrText = prev;
    int pl = (int)SendMessageW(g_re, EM_GETTEXTRANGE, 0, (LPARAM)&tp), endp = 0;
    if (parse_hyperlink(prev, pl, url, PATHMAX, &endp) && endp >= pl - 3) found = 1;
  }
  if (!found) {
    for (int k = 0; k < g_links.n; k++) if (!wcscmp(g_links.v[k].a, txt)) { wcscpy(url, g_links.v[k].b); found = 1; break; }
  }
  if (!found) { wcsncpy(url, txt, PATHMAX - 1); url[PATHMAX - 1] = 0; }
  activate_url(url);
}

/* ------------------------------------------------------------------ */
/* window                                                               */
/* ------------------------------------------------------------------ */
static int CALLBACK font_cb(const LOGFONTW *lf, const TEXTMETRICW *tm, DWORD t, LPARAM lp) {
  (void)lf; (void)tm; (void)t;
  *(int *)lp = 1;
  return 0;
}
static int font_exists(const wchar_t *name) {
  LOGFONTW lf;
  memset(&lf, 0, sizeof lf);
  lf.lfCharSet = DEFAULT_CHARSET;
  wcscpy(lf.lfFaceName, name);
  HDC dc = GetDC(NULL);
  int f = 0;
  EnumFontFamiliesExW(dc, &lf, (FONTENUMPROCW)font_cb, (LPARAM)&f, 0);
  ReleaseDC(NULL, dc);
  return f;
}
static HFONT mkfontx(int pt10, int weight, int italic, int strike, const wchar_t *face) {
  return CreateFontW(-MulDiv(pt10, g_dpi, 720), 0, 0, 0, weight, (DWORD)italic, 0, (DWORD)strike, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                     CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}
static HFONT mkfont(int pt10, int weight, const wchar_t *face) { return mkfontx(pt10, weight, 0, 0, face); }

static COLORREF shade(COLORREF c, int pct) {
  int r = GetRValue(c) * pct / 100, g = GetGValue(c) * pct / 100, b = GetBValue(c) * pct / 100;
  if (r > 255) r = 255;
  if (g > 255) g = 255;
  if (b > 255) b = 255;
  return RGB(r, g, b);
}

/* hover effect: the button under the cursor is redrawn highlighted */
static HWND g_hot;
static LRESULT CALLBACK btn_proc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR ref) {
  (void)ref;
  switch (m) {
  case WM_MOUSEMOVE:
    if (g_hot != h) {
      HWND old = g_hot;
      g_hot = h;
      if (old) InvalidateRect(old, NULL, FALSE);
      InvalidateRect(h, NULL, FALSE);
      TRACKMOUSEEVENT tme = { sizeof tme, TME_LEAVE, h, 0 };
      TrackMouseEvent(&tme);
    }
    break;
  case WM_MOUSELEAVE:
    if (g_hot == h) { g_hot = NULL; InvalidateRect(h, NULL, FALSE); }
    break;
  case WM_SETCURSOR:
    SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_HAND));
    return TRUE;
  case WM_NCDESTROY:
    RemoveWindowSubclass(h, btn_proc, id);
    break;
  }
  return DefSubclassProc(h, m, w, l);
}

/* ------------------------------------------------------------------ */
/* formatting bar (edit mode only)                                      */
/* Applies to the selection; without one, to the cursor's whole line.   */
/* Clicking an already applied format again removes it.                 */
/* ------------------------------------------------------------------ */
enum { ID_F_BOLD = 300, ID_F_ITALIC, ID_F_STRIKE, ID_F_MARK, ID_F_CODE, ID_F_H1, ID_F_H2, ID_F_H3,
       ID_F_UL, ID_F_OL, ID_F_TASK, ID_F_QUOTE, ID_F_LINK, ID_F_CODEBLOCK, ID_F_CLEAR, ID_F_LAST };
enum { TF_BOLD, TF_ITAL, TF_STRIKE, TF_MONO, TF_SYM, TF_ICON, TF_COUNT };
typedef struct { int id; const wchar_t *lab, *alt; int font, group; const wchar_t *tip; } Tool;
static const Tool TOOLS[] = {
  { ID_F_BOLD,      L"B",          NULL,   TF_BOLD,   0, L"Bold" },
  { ID_F_ITALIC,    L"I",          NULL,   TF_ITAL,   0, L"Italic" },
  { ID_F_STRIKE,    L"S",          NULL,   TF_STRIKE, 0, L"Strikethrough" },
  { ID_F_MARK,      L"ab",         NULL,   TF_BOLD,   0, L"Highlight" },
  { ID_F_CODE,      L"</>",        NULL,   TF_MONO,   0, L"Code" },
  { ID_F_H1,        L"H1",         NULL,   TF_BOLD,   1, L"Heading 1" },
  { ID_F_H2,        L"H2",         NULL,   TF_BOLD,   1, L"Heading 2" },
  { ID_F_H3,        L"H3",         NULL,   TF_BOLD,   1, L"Heading 3" },
  { ID_F_UL,        L"",     L"•", TF_ICON, 2, L"List" },
  { ID_F_OL,        L"1.",         NULL,   TF_BOLD,   2, L"Numbered list" },
  { ID_F_TASK,      L"☑",     NULL,   TF_SYM,    2, L"Task list" },
  { ID_F_QUOTE,     L"❝",     NULL,   TF_SYM,    2, L"Quote" },
  { ID_F_LINK,      L"",     L"\U0001F517", TF_ICON, 3, L"Link" },
  { ID_F_CODEBLOCK, L"{ }",        NULL,   TF_MONO,   3, L"Code block" },
  { ID_F_CLEAR,     L"T",          NULL,   TF_BOLD,   4, L"Clear formatting" },
};
#define NTOOLS ((int)(sizeof TOOLS / sizeof TOOLS[0]))
#define TOOL_W 36
#define TOOL_H 30
static HWND g_tools[NTOOLS];
static HFONT g_tf[TF_COUNT];
static int g_sepx[8], g_nsep;

static void tools_show(int show) {
  if (!show) g_hot = NULL;
  for (int k = 0; k < NTOOLS; k++) if (g_tools[k]) ShowWindow(g_tools[k], show ? SW_SHOWNA : SW_HIDE);
}

static void draw_tool(const DRAWITEMSTRUCT *d) {
  const Tool *t = NULL;
  const Theme *th = theme();
  for (int k = 0; k < NTOOLS; k++) if (TOOLS[k].id == (int)d->CtlID) t = &TOOLS[k];
  if (!t) return;
  HDC dc = d->hDC;
  RECT r = d->rcItem;
  HBRUSH bb = CreateSolidBrush(th->bar_bg);
  FillRect(dc, &r, bb);
  DeleteObject(bb);
  int hot = d->hwndItem == g_hot;
  HBRUSH br = CreateSolidBrush((d->itemState & ODS_SELECTED) ? th->tool_sel : hot ? th->tool_hot : th->tool_bg);
  HPEN pen = CreatePen(PS_SOLID, 1, hot ? th->tool_bd_hot : th->tool_bd);
  HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pen);
  RoundRect(dc, r.left, r.top, r.right, r.bottom, S(6), S(6));
  SelectObject(dc, ob); SelectObject(dc, op);
  DeleteObject(br); DeleteObject(pen);
  if (t->id == ID_F_MARK) {
    RECT m = r;
    InflateRect(&m, -S(7), -S(7));
    HBRUSH y = CreateSolidBrush(th->mark_bg);
    FillRect(dc, &m, y);
    DeleteObject(y);
  }
  HFONT f = g_tf[t->font];
  const wchar_t *lab = t->lab;
  if (t->font == TF_ICON) {
    if (g_fIcon) f = g_fIcon;
    else { f = g_tf[TF_SYM]; lab = t->alt; }
  }
  SelectObject(dc, f);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, th->tool_fg);
  if (t->id == ID_F_CLEAR) {                  /* "T" icon with a red x in the corner */
    RECT tr = r;
    tr.right -= S(6);
    DrawTextW(dc, lab, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    RECT xr = { r.left + S(19), r.top + S(11), r.right - S(3), r.bottom - S(2) };
    SelectObject(dc, g_fBold);
    SetTextColor(dc, th->clear_x);
    DrawTextW(dc, L"×", 1, &xr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    return;
  }
  DrawTextW(dc, lab, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

/* control text (lines separated by \r; indices = RichEdit positions) */
static wchar_t *re_text(int *len) {
  GETTEXTLENGTHEX gl = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
  LRESULT n = SendMessageW(g_re, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
  if (n < 0) n = 0;
  wchar_t *b = (wchar_t *)malloc(((size_t)n + 2) * sizeof(wchar_t));
  if (!b) oom();
  GETTEXTEX gt;
  memset(&gt, 0, sizeof gt);
  gt.cb = (DWORD)(((size_t)n + 1) * sizeof(wchar_t));
  gt.flags = GT_DEFAULT;
  gt.codepage = 1200;
  LRESULT got = SendMessageW(g_re, EM_GETTEXTEX, (WPARAM)&gt, (LPARAM)b);
  if (got < 0) got = 0;
  b[got] = 0;
  for (LRESULT i = 0; i < got; i++) if (b[i] == '\v') b[i] = '\r';
  *len = (int)got;
  return b;
}

static int line_start(const wchar_t *t, int p) { while (p > 0 && t[p - 1] != '\r') p--; return p; }
static int line_end(const wchar_t *t, int len, int p) { while (p < len && t[p] != '\r') p++; return p; }

/* lines [ls, le) touched by the selection */
static void sel_block(const wchar_t *t, int len, CHARRANGE *sel, int *ls, int *le) {
  int a = sel->cpMin, b = sel->cpMax;
  if (a < 0) a = 0;
  if (a > len) a = len;
  if (b > len) b = len;
  if (b < a) b = a;
  sel->cpMin = a; sel->cpMax = b;
  int bb = (b > a && t[b - 1] == '\r') ? b - 1 : b;
  *ls = line_start(t, a);
  *le = line_end(t, len, bb);
}

static void replace_range(int a, int b, const wchar_t *s, int selA, int selB) {
  CHARRANGE cr = { a, b };
  SendMessageW(g_re, EM_EXSETSEL, 0, (LPARAM)&cr);
  SendMessageW(g_re, EM_REPLACESEL, TRUE, (LPARAM)s);
  CHARRANGE ns = { selA, selB };
  SendMessageW(g_re, EM_EXSETSEL, 0, (LPARAM)&ns);
  SetFocus(g_re);
}

/* list marker: 1 = "- ", 2 = "1. ", 3 = "- [ ] " ; returns its length */
static int list_mark(const wchar_t *s, int n, int *type) {
  int j = 0;
  *type = 0;
  if (n >= 2 && (s[0] == '-' || s[0] == '*' || s[0] == '+') && s[1] == ' ') { j = 2; *type = 1; }
  else {
    int d = 0;
    while (d < n && d < 9 && s[d] >= '0' && s[d] <= '9') d++;
    if (d && d + 1 < n && (s[d] == '.' || s[d] == ')') && s[d + 1] == ' ') { j = d + 2; *type = 2; }
  }
  if (*type == 1 && j + 3 <= n && s[j] == '[' && (s[j + 1] == ' ' || s[j + 1] == 'x' || s[j + 1] == 'X') && s[j + 2] == ']' &&
      (j + 3 == n || s[j + 3] == ' ')) { j += j + 3 < n ? 4 : 3; *type = 3; }
  return j;
}
static int head_mark(const wchar_t *s, int n, int *lvl) {
  int h = 0;
  while (h < n && s[h] == '#') h++;
  if (h < 1 || h > 6 || (h < n && s[h] != ' ')) { *lvl = 0; return 0; }
  *lvl = h;
  return h < n ? h + 1 : h;
}
/* block prefix (indent, '>', '#', list marker) that inline formatting skips */
static int line_prefix(const wchar_t *s, int n) {
  int i = 0, lvl, type;
  while (i < n && s[i] == ' ') i++;
  while (i < n && s[i] == '>') { i++; while (i < n && s[i] == ' ') i++; }
  int h = head_mark(s + i, n - i, &lvl);
  if (h) i += h;
  else i += list_mark(s + i, n - i, &type);
  while (i < n && s[i] == ' ') i++;
  return i;
}

static int run_fwd(const wchar_t *t, int p, int hi, wchar_t c) { int k = 0; while (p + k < hi && t[p + k] == c) k++; return k; }
static int run_bwd(const wchar_t *t, int p, int lo, wchar_t c) { int k = 0; while (p - k - 1 >= lo && t[p - k - 1] == c) k++; return k; }
static int run_ok(int r, int ml) { return r == ml || (ml < 3 && r == 3); }

typedef struct { int s0, s1, mode; } Seg;   /* mode: 0 no marker, 1 marker inside, 2 marker outside */

static void fmt_inline(const wchar_t *m) {
  int ml = (int)wcslen(m), len, ls, le;
  wchar_t c = m[0];
  CHARRANGE sel;
  SendMessageW(g_re, EM_EXGETSEL, 0, (LPARAM)&sel);
  wchar_t *t = re_text(&len);
  sel_block(t, len, &sel, &ls, &le);
  int a = sel.cpMin, b = sel.cpMax, empty = a == b, nl = 1;
  for (int k = ls; k < le; k++) if (t[k] == '\r') nl++;
  Seg *sg = (Seg *)malloc(sizeof(Seg) * (size_t)nl);
  if (!sg) oom();
  int ns = 0, allw = 1, any = 0;
  for (int p = ls; p <= le && ns < nl;) {
    int q = line_end(t, len, p);
    if (q > le) q = le;
    int pre = p + line_prefix(t + p, q - p);
    int s0 = empty ? p : (a > p ? a : p), s1 = empty ? q : (b < q ? b : q);
    if (s0 < pre) s0 = pre;
    while (s0 < s1 && t[s0] == ' ') s0++;
    while (s1 > s0 && t[s1 - 1] == ' ') s1--;
    Seg g = { s0, s1, 0 };
    if (s1 > s0) {
      any = 1;
      if (s1 - s0 >= 2 * ml && !wcsncmp(t + s0, m, (size_t)ml) && !wcsncmp(t + s1 - ml, m, (size_t)ml) &&
          run_ok(run_fwd(t, s0, s1, c), ml) && run_ok(run_bwd(t, s1, s0, c), ml)) g.mode = 1;
      else if (s0 - ml >= p && s1 + ml <= q && !wcsncmp(t + s0 - ml, m, (size_t)ml) && !wcsncmp(t + s1, m, (size_t)ml) &&
               run_ok(run_bwd(t, s0, p, c), ml) && run_ok(run_fwd(t, s1, q, c), ml)) g.mode = 2;
      else allw = 0;
    }
    sg[ns++] = g;
    p = q + 1;
  }
  if (!any) {   /* nothing to format: insert the marker pair and leave the cursor in the middle */
    int at = empty ? sg[0].s0 : a;
    wchar_t mm[16];
    _snwprintf(mm, 16, L"%ls%ls", m, m);
    mm[15] = 0;
    free(sg); free(t);
    replace_range(at, at, mm, at + ml, at + ml);
    return;
  }
  WBuf o = {0};
  wput(&o, L"", 0);
  int k = ls, selA = -1, selB = -1;
  for (int i = 0; i < ns; i++) {
    Seg g = sg[i];
    if (g.s1 <= g.s0) continue;
    int x0 = g.mode == 2 ? g.s0 - ml : g.s0, x1 = g.mode == 2 ? g.s1 + ml : g.s1, i0, i1;
    wput(&o, t + k, x0 - k);
    if (allw) {                               /* already formatted: remove */
      i0 = ls + o.n;
      if (g.mode == 1) wput(&o, t + g.s0 + ml, g.s1 - g.s0 - 2 * ml);
      else wput(&o, t + g.s0, g.s1 - g.s0);
      i1 = ls + o.n;
    } else if (g.mode) {                      /* this line already had it: keep */
      wput(&o, t + x0, x1 - x0);
      i0 = ls + o.n - (x1 - x0) + ml; i1 = ls + o.n - ml;
    } else {
      wput(&o, m, ml);
      i0 = ls + o.n;
      wput(&o, t + g.s0, g.s1 - g.s0);
      i1 = ls + o.n;
      wput(&o, m, ml);
    }
    if (selA < 0) selA = i0;
    selB = i1;
    k = x1;
  }
  wput(&o, t + k, le - k);
  replace_range(ls, le, o.p, selA, selB);
  free(o.p); free(sg); free(t);
}

enum { P_H1 = 1, P_H2, P_H3, P_UL, P_OL, P_TASK, P_QUOTE };

static int line_has(int kind, const wchar_t *s, int n) {
  int lvl, type;
  if (kind <= P_H3) { head_mark(s, n, &lvl); return lvl == kind; }
  if (kind == P_QUOTE) return n > 0 && s[0] == '>';
  list_mark(s, n, &type);
  return (kind == P_UL && type == 1) || (kind == P_OL && type == 2) || (kind == P_TASK && type == 3);
}

static void fmt_lines(int kind) {
  int len, ls, le;
  CHARRANGE sel;
  SendMessageW(g_re, EM_EXGETSEL, 0, (LPARAM)&sel);
  wchar_t *t = re_text(&len);
  sel_block(t, len, &sel, &ls, &le);
  int a = sel.cpMin, b = sel.cpMax, nl = 1, all = 1, nonblank = 0;
  for (int k = ls; k < le; k++) if (t[k] == '\r') nl++;
  for (int p = ls; p <= le;) {
    int q = line_end(t, len, p);
    if (q > le) q = le;
    int i = 0;
    while (p + i < q && t[p + i] == ' ') i++;
    if (p + i < q || nl == 1) { nonblank++; if (!line_has(kind, t + p + i, q - p - i)) all = 0; }
    p = q + 1;
  }
  if (!nonblank) all = 0;
  WBuf o = {0};
  wput(&o, L"", 0);
  int num = 1;
  for (int p = ls; p <= le;) {
    int q = line_end(t, len, p);
    if (q > le) q = le;
    if (p > ls) wputc(&o, '\r');
    int i = 0;
    while (p + i < q && t[p + i] == ' ') i++;
    if (p + i == q && nl > 1) { wput(&o, t + p, q - p); p = q + 1; continue; }
    const wchar_t *s = t + p + i;
    int n = q - p - i, lvl, type, cut = 0;
    if (kind == P_QUOTE) {
      if (all) { cut = 1; if (n > 1 && s[1] == ' ') cut = 2; wput(&o, t + p, i); wput(&o, s + cut, n - cut); }
      else { wput(&o, L"> ", 2); wput(&o, t + p, q - p); }
    } else {
      wput(&o, t + p, i);
      if (kind <= P_H3) cut = head_mark(s, n, &lvl);
      else cut = list_mark(s, n, &type);
      if (!all) {
        if (kind <= P_H3) { for (int h = 0; h < kind; h++) wputc(&o, '#'); wputc(&o, ' '); }
        else if (kind == P_UL) wput(&o, L"- ", 2);
        else if (kind == P_TASK) wput(&o, L"- [ ] ", 6);
        else { wchar_t nb[16]; int k = _snwprintf(nb, 16, L"%d. ", num++); wput(&o, nb, k); }
      }
      wput(&o, s + cut, n - cut);
    }
    p = q + 1;
  }
  int selA = ls, selB = ls + o.n;
  if (a == b && nl == 1) {                   /* keep the cursor at the same position in the text */
    int c = ls + o.n - (le - a);
    if (c < ls) c = ls;
    selA = selB = c;
  }
  replace_range(ls, le, o.p, selA, selB);
  free(o.p); free(t);
}

static int is_fence(const wchar_t *s, int n) {
  int i = 0;
  while (i < n && s[i] == ' ') i++;
  return n - i >= 3 && !wcsncmp(s + i, L"```", 3);
}

static void fmt_codeblock(void) {
  int len, ls, le;
  CHARRANGE sel;
  SendMessageW(g_re, EM_EXGETSEL, 0, (LPARAM)&sel);
  wchar_t *t = re_text(&len);
  sel_block(t, len, &sel, &ls, &le);
  if (ls > 0 && le < len) {                  /* already between ``` fences: remove */
    int pe = ls - 1, ps = line_start(t, pe), ns = le + 1, ne = line_end(t, len, ns);
    if (is_fence(t + ps, pe - ps) && is_fence(t + ns, ne - ns)) {
      wchar_t *inner = wdup(t + ls, le - ls);
      replace_range(ps, ne, inner, ps, ps + (le - ls));
      free(inner); free(t);
      return;
    }
  }
  WBuf o = {0};
  wput(&o, L"```\r", 4);
  wput(&o, t + ls, le - ls);
  wput(&o, L"\r```", 4);
  replace_range(ls, le, o.p, ls + 4, ls + 4 + (le - ls));
  free(o.p); free(t);
}

static void fmt_link(void) {
  int len, ls, le;
  CHARRANGE sel;
  SendMessageW(g_re, EM_EXGETSEL, 0, (LPARAM)&sel);
  wchar_t *t = re_text(&len);
  sel_block(t, len, &sel, &ls, &le);
  int a = sel.cpMin, b = sel.cpMax, s0, s1;
  if (a == b) {
    int q = line_end(t, len, ls);
    s0 = ls + line_prefix(t + ls, q - ls); s1 = q;
  } else {
    int q = line_end(t, len, a);
    s0 = a; s1 = b < q ? b : q;
  }
  while (s0 < s1 && t[s0] == ' ') s0++;
  while (s1 > s0 && t[s1 - 1] == ' ') s1--;
  WBuf o = {0};
  wputc(&o, '[');
  if (s1 > s0) wput(&o, t + s0, s1 - s0); else wput(&o, L"text", 4);
  wput(&o, L"](https://)", 11);
  int tl = s1 > s0 ? s1 - s0 : 4;
  if (s1 > s0) replace_range(s0, s1, o.p, s0 + tl + 3, s0 + tl + 11);   /* selects the URL */
  else replace_range(s0, s1, o.p, s0 + 1, s0 + 5);                       /* selects "text" */
  free(o.p); free(t);
}

/* ---- clear formatting ---- */
static int blank_line(const wchar_t *s, int n) { for (int i = 0; i < n; i++) if (s[i] != ' ') return 0; return 1; }

/* line made only of ---, ***, ___ or === (horizontal rule / heading underline) */
static int rule_line(const wchar_t *s, int n) {
  wchar_t ch = 0;
  int c = 0;
  for (int i = 0; i < n; i++) {
    if (s[i] == ' ') continue;
    if (!ch) { if (!wcschr(L"-=*_", s[i])) return 0; ch = s[i]; }
    if (s[i] != ch) return 0;
    c++;
  }
  return c >= 3;
}

/* strips inline markup: **, *, _, ~~, ==, `, links, images and HTML tags */
static void strip_inline(const wchar_t *s, int n, WBuf *o) {
  for (int i = 0; i < n;) {
    wchar_t c = s[i];
    if (c == '\\' && i + 1 < n) { wput(o, s + i, 2); i += 2; continue; }
    if (c == '!' && i + 1 < n && s[i + 1] == '[') { i++; continue; }
    if (c == '[' && !(i + 1 < n && s[i + 1] == '^')) {
      int k = i, depth = 0;
      for (; k < n; k++) {
        if (s[k] == '\\') { k++; continue; }
        if (s[k] == '[') depth++;
        else if (s[k] == ']' && --depth == 0) break;
      }
      if (k < n && k + 1 < n && (s[k + 1] == '(' || s[k + 1] == '[')) {
        wchar_t cl = s[k + 1] == '(' ? ')' : ']';
        int q = k + 2, par = 0;
        while (q < n) {
          if (cl == ')' && s[q] == '(') par++;
          else if (s[q] == cl) { if (!par) break; par--; }
          q++;
        }
        if (q < n) { strip_inline(s + i + 1, k - i - 1, o); i = q + 1; continue; }
      }
    }
    if (c == '<' && i + 1 < n && (iswalpha(s[i + 1]) || s[i + 1] == '/' || s[i + 1] == '!')) {
      int q = i + 1;
      while (q < n && s[q] != '>' && s[q] != '<') q++;
      if (q < n && s[q] == '>') {
        int auto_link = 0;
        for (int k = i + 1; k < q; k++) if (s[k] == ':' || s[k] == '@') auto_link = 1;
        for (int k = i + 1; k < q; k++) if (s[k] == ' ') auto_link = 0;
        if (auto_link) wput(o, s + i + 1, q - i - 1);
        i = q + 1;
        continue;
      }
    }
    if (c == '`') { while (i < n && s[i] == '`') i++; continue; }
    if (c == '~' || c == '=') {
      int m = 0;
      while (i + m < n && s[i + m] == c) m++;
      if (m < 2) wput(o, s + i, m);
      i += m;
      continue;
    }
    if (c == '*' || c == '_') {
      int m = 0;
      while (i + m < n && s[i + m] == c) m++;
      wchar_t prev = i > 0 ? s[i - 1] : ' ', next = i + m < n ? s[i + m] : ' ';
      int keep = (iswspace(prev) && iswspace(next)) || (c == '_' && iswalnum(prev) && iswalnum(next));
      if (keep) wput(o, s + i, m);              /* "2 * 3" and snake_case stay as they are */
      i += m;
      continue;
    }
    wputc(o, c);
    i++;
  }
}

/* if the cursor is inside a ``` ... ``` block, returns the fence lines */
static int fence_around(const wchar_t *t, int len, int cur, int *fs, int *fe) {
  int open = -1;
  for (int p = 0; p <= len;) {
    int q = line_end(t, len, p);
    if (is_fence(t + p, q - p)) {
      if (open < 0) open = p;
      else { if (cur >= open && cur <= q) { *fs = open; *fe = q; return 1; } open = -1; }
    }
    if (p > cur && open < 0) break;
    p = q + 1;
  }
  return 0;
}

/* ---- formatting on a single line, removed one at a time ---- */
/* Tok: opening marker [o0,o1) and closing marker [c0,c1); line prefixes have no closing marker */
typedef struct { int o0, o1, c0, c1; } Tok;
#define MAXTOK 256

/* inline pairs ordered outside-in (the parent always before its children) */
static int scan_spans(const wchar_t *s, int from, int to, Tok *v, int n) {
  for (int i = from; i < to && n < MAXTOK - 1;) {
    wchar_t c = s[i];
    if (c == '\\') { i += 2; continue; }
    if (c == '`') {
      int m = 0;
      while (i + m < to && s[i + m] == '`') m++;
      int e = skip_code(s, to, i);
      if (e > i + m) { Tok t = { i, i + m, e - m, e }; v[n++] = t; i = e; continue; }
      i += m;
      continue;
    }
    if (c == '[' || (c == '!' && i + 1 < to && s[i + 1] == '[')) {     /* link / image */
      int p = c == '!' ? i + 1 : i, k, depth = 0;
      for (k = p; k < to; k++) {
        if (s[k] == '\\') { k++; continue; }
        if (s[k] == '[') depth++;
        else if (s[k] == ']' && --depth == 0) break;
      }
      if (k + 1 < to && s[k + 1] == '(') {
        int q = k + 2, par = 0;
        while (q < to) { if (s[q] == '(') par++; else if (s[q] == ')') { if (!par) break; par--; } q++; }
        if (q < to) {
          Tok t = { i, p + 1, k, q + 1 };
          v[n++] = t;
          n = scan_spans(s, p + 1, k, v, n);
          i = q + 1;
          continue;
        }
      }
      i++;
      continue;
    }
    if (c == '<' && i + 1 < to && s[i + 1] < 128 && iswalpha(s[i + 1])) {  /* <tag>...</tag> */
      int q = i + 1;
      while (q < to && s[q] < 128 && iswalnum(s[q])) q++;
      int nl = q - i - 1;
      if (nl < 16) {
        wchar_t name[16];
        for (int k = 0; k < nl; k++) name[k] = towlower(s[i + 1 + k]);
        name[nl] = 0;
        int e = q;
        while (e < to && s[e] != '>' && s[e] != '<') e++;
        if (e < to && s[e] == '>') {
          int after = 0, ce = find_close_tag(s, to, e + 1, name, &after);
          if (ce >= 0) {
            Tok t = { i, e + 1, ce, after };
            v[n++] = t;
            n = scan_spans(s, e + 1, ce, v, n);
            i = after;
            continue;
          }
        }
      }
      i++;
      continue;
    }
    if (c == '*' || c == '_' || ((c == '~' || c == '=') && i + 1 < to && s[i + 1] == c)) {
      int m = 0;
      while (i + m < to && s[i + m] == c) m++;
      if (((c == '~' || c == '=') && m != 2) || m > 3 || i + m >= to || issp(s[i + m]) ||
          (c == '_' && i > 0 && iswalnum(s[i - 1]))) { i += m; continue; }
      int j = find_run(s, to, i + m, c, m, 0);
      if (j < 0) { i += m; continue; }
      if (m == 3) {                              /* ***x*** = bold outside, italic inside */
        Tok a = { i, i + 2, j + 1, j + 3 }, b = { i + 2, i + 3, j, j + 1 };
        v[n++] = a; v[n++] = b;
      } else { Tok t = { i, i + m, j, j + m }; v[n++] = t; }
      n = scan_spans(s, i + m, j, v, n);
      i = j + m;
      continue;
    }
    i++;
  }
  return n;
}

/* line prefixes: each '>' and then a heading or list marker (the 1st includes the indent) */
static int prefix_tokens(const wchar_t *s, int n, Tok *v) {
  int i = 0, k = 0, lvl, type;
  while (i < n && s[i] == ' ') i++;
  while (i < n && s[i] == '>' && k < 8) {
    int e = i + 1;
    while (e < n && s[e] == ' ') e++;
    Tok t = { k ? i : 0, e, e, e };
    v[k++] = t;
    i = e;
  }
  int h = head_mark(s + i, n - i, &lvl);
  if (!h) h = list_mark(s + i, n - i, &type);
  if (h) {
    int e = i + h;
    while (e < n && s[e] == ' ') e++;
    Tok t = { k ? i : 0, e, e, e };
    v[k++] = t;
  }
  return k;
}

static int tok_at(const Tok *v, int n, int x) {
  for (int k = n - 1; k >= 0; k--)               /* innermost first */
    if ((x >= v[k].o0 && x < v[k].o1) || (x >= v[k].c0 && x < v[k].c1)) return k;
  return -1;
}

/* removes a Tok from line [p,q) and keeps the cursor at the same point in the text */
static void remove_tok(const wchar_t *t, int p, int q, int cur, Tok k) {
  int r[2][2] = { { p + k.o0, p + k.o1 }, { p + k.c0, p + k.c1 } };
  WBuf o = {0};
  wput(&o, L"", 0);
  int x = p, shift = 0;
  for (int i = 0; i < 2; i++) {
    if (r[i][1] <= r[i][0]) continue;
    wput(&o, t + x, r[i][0] - x);
    if (r[i][1] <= cur) shift += r[i][1] - r[i][0];
    else if (r[i][0] < cur) shift += cur - r[i][0];
    x = r[i][1];
  }
  wput(&o, t + x, q - x);
  replace_range(p, q, o.p, cur - shift, cur - shift);
  free(o.p);
}

static void fmt_clear(void) {
  int len, ls, le, fs, fe;
  CHARRANGE sel;
  SendMessageW(g_re, EM_EXGETSEL, 0, (LPARAM)&sel);
  wchar_t *t = re_text(&len);
  sel_block(t, len, &sel, &ls, &le);
  int a = sel.cpMin, b = sel.cpMax;
  WBuf o = {0};
  wput(&o, L"", 0);
  if (a == b) {
    /* Without a selection, one formatting per click:
       - cursor on a word: removes the formatting closest to the word; the following
         clicks move outward (line prefixes such as # and - go last);
       - cursor on a formatting character: removes only that formatting;
       - cursor on whitespace: removes all formatting from the line. */
    if (fence_around(t, len, a, &fs, &fe)) {      /* inside a ``` block: remove the fences */
      int is = line_end(t, len, fs) + 1, ie = line_start(t, fe) - 1;
      if (ie > is) wput(&o, t + is, ie - is);
      int c = a - is;
      if (c < 0) c = 0;
      if (c > o.n) c = o.n;
      replace_range(fs, fe, o.p, fs + c, fs + c);
      free(o.p); free(t);
      return;
    }
    int p = line_start(t, a), q = line_end(t, len, a), L = q - p, pos = a - p;
    const wchar_t *s = t + p;
    if (blank_line(s, L)) { free(o.p); free(t); return; }
    static Tok v[MAXTOK + 10];
    int np = prefix_tokens(s, L, v);
    int n = scan_spans(s, np ? v[np - 1].o1 : 0, L, v, np);
    int x = -1, word = 0;
    for (int side = 0; side < 2 && x < 0; side++) {   /* character right of the cursor, then left */
      int c = side ? pos - 1 : pos;
      if (c < 0 || c >= L) continue;
      if (tok_at(v, n, c) >= 0) { x = c; word = 0; }
      else if (!iswspace(s[c])) { x = c; word = 1; }
    }
    if (x >= 0 && !word) {
      remove_tok(t, p, q, a, v[tok_at(v, n, x)]);
    } else if (x >= 0) {
      int ws = x, we = x + 1;
      while (ws > 0 && !iswspace(s[ws - 1]) && tok_at(v, n, ws - 1) < 0) ws--;
      while (we < L && !iswspace(s[we]) && tok_at(v, n, we) < 0) we++;
      int k;                                     /* inside-out: the one closest to the word first */
      for (k = n - 1; k >= 0; k--) if (k < np || (v[k].o1 <= ws && we <= v[k].c0)) break;
      if (k >= 0) remove_tok(t, p, q, a, v[k]);
      else MessageBeep(MB_OK);                   /* word without formatting */
    } else {
      if (!rule_line(s, L)) {
        int pre = line_prefix(s, L);
        strip_inline(s + pre, L - pre, &o);
      }
      replace_range(p, q, o.p, p + o.n, p + o.n);
    }
    free(o.p); free(t);
    return;
  }
  /* with a selection: only the selected span (and the markers around it) */
  if (line_start(t, a) == line_start(t, b)) {
    int p = line_start(t, a), q = line_end(t, len, a);
    while (a > p && b < q && t[a - 1] == t[b] && wcschr(L"*_~=`", t[b])) { a--; b++; }
  }
  int k = ls, selA = -1;
  for (int p = ls; p <= le;) {
    int q = line_end(t, len, p);
    if (q > le) q = le;
    int cs = p + line_prefix(t + p, q - p), s0 = a > p ? a : p, s1 = b < q ? b : q;
    if (s0 < s1 || (s0 == s1 && s0 == p && a <= p && b >= q)) {
      int whole = s0 <= cs && s1 == q;
      if (whole && rule_line(t + p, q - p)) {        /* whole horizontal rule selected: remove it */
        wput(&o, t + k, p - k);
        if (selA < 0) selA = ls + o.n;
        k = q < le ? q + 1 : q;
      } else {
        int x0 = s0 <= cs ? p : s0;                    /* selection covers the line start: remove the prefix */
        wput(&o, t + k, x0 - k);
        if (selA < 0) selA = ls + o.n;
        int from = s0 > cs ? s0 : cs;
        if (from < s1) strip_inline(t + from, s1 - from, &o);
        k = s1;
      }
    }
    p = q + 1;
  }
  int selB = ls + o.n;
  wput(&o, t + k, le - k);
  replace_range(ls, le, o.p, selA < 0 ? ls : selA, selB);
  free(o.p); free(t);
}

static void apply_tool(int id) {
  switch (id) {
  case ID_F_BOLD: fmt_inline(L"**"); break;
  case ID_F_ITALIC: fmt_inline(L"*"); break;
  case ID_F_STRIKE: fmt_inline(L"~~"); break;
  case ID_F_MARK: fmt_inline(L"=="); break;
  case ID_F_CODE: fmt_inline(L"`"); break;
  case ID_F_H1: fmt_lines(P_H1); break;
  case ID_F_H2: fmt_lines(P_H2); break;
  case ID_F_H3: fmt_lines(P_H3); break;
  case ID_F_UL: fmt_lines(P_UL); break;
  case ID_F_OL: fmt_lines(P_OL); break;
  case ID_F_TASK: fmt_lines(P_TASK); break;
  case ID_F_QUOTE: fmt_lines(P_QUOTE); break;
  case ID_F_LINK: fmt_link(); break;
  case ID_F_CODEBLOCK: fmt_codeblock(); break;
  case ID_F_CLEAR: fmt_clear(); break;
  }
}

static void draw_button(const DRAWITEMSTRUCT *d) {
  const Theme *th = theme();
  HDC dc = d->hDC;
  RECT r = d->rcItem;
  COLORREF bg = 0, fg = 0, border = 0;
  const wchar_t *icon = L"", *label = L"", *hint = NULL;
  HFONT lf = g_fUi;
  int hot = d->hwndItem == g_hot, pressed = (d->itemState & ODS_SELECTED) != 0, dirty_save = 0;
  if (d->CtlID == ID_TOGGLE) {
    /* shows the current mode (pastel colors); clicking switches to the other one */
    if (g_edit) { bg = th->edit_bg; border = th->edit_bd; fg = th->edit_fg; icon = L"\uE70F"; label = L"Edit"; }
    else { bg = th->view_bg; border = th->view_bd; fg = th->view_fg; icon = L"\uE890"; label = L"View"; }
    if (hot) { bg = shade(bg, th->pill_hot_bg); border = shade(border, th->pill_hot_bd); }
    if (pressed) { bg = shade(bg, th->pill_sel_bg); border = shade(border, th->pill_sel_bd); }
    lf = g_fBold;
  } else {
    if (d->CtlID == ID_THEME) { icon = g_dark ? L"\uE706" : L"\uE708"; label = g_dark ? L"Light" : L"Dark"; }
    else if (d->CtlID == ID_OPEN) { icon = L"\uE8E5"; label = L"Open"; hint = L"Ctrl+O"; }
    else { icon = L"\uE74E"; label = L"Save"; hint = L"Ctrl+S"; dirty_save = g_dirty; }
    if (dirty_save) {
      bg = th->save_bg; border = th->save_bd; fg = th->save_fg;
      if (hot) {
        if (th->explicit_states) { bg = th->save_hot_bg; border = th->save_hot_bd; }
        else { bg = shade(bg, 93); border = shade(border, 90); }
      }
      if (pressed) {
        if (th->explicit_states) { bg = th->save_sel_bg; border = th->save_sel_bd; }
        else { bg = shade(bg, 88); border = shade(border, 85); }
      }
    } else {
      bg = hot ? th->neu_hot_bg : th->neu_bg;
      border = hot ? th->neu_hot_bd : th->neu_bd;
      fg = th->neu_fg;
      if (pressed) {
        if (th->explicit_states) { bg = th->neu_sel_bg; border = th->neu_sel_bd; }
        else { bg = shade(bg, 94); border = shade(border, 85); }
      }
    }
  }
  HBRUSH bb = CreateSolidBrush(th->bar_bg);
  FillRect(dc, &r, bb);
  DeleteObject(bb);
  HBRUSH br = CreateSolidBrush(bg);
  HPEN pen = CreatePen(PS_SOLID, 1, border);
  HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pen);
  RoundRect(dc, r.left, r.top, r.right, r.bottom, S(10), S(10));
  SelectObject(dc, ob); SelectObject(dc, op);
  DeleteObject(br); DeleteObject(pen);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, fg);
  SIZE si = { 0, 0 }, sl, sh = { 0, 0 };
  int gap = 0, hgap = 0, ll = (int)wcslen(label), hl = hint ? (int)wcslen(hint) : 0;
  if (g_fIcon) { SelectObject(dc, g_fIcon); GetTextExtentPoint32W(dc, icon, 1, &si); gap = S(9); }
  SelectObject(dc, lf);
  GetTextExtentPoint32W(dc, label, ll, &sl);
  if (hl) { SelectObject(dc, g_fSmall); GetTextExtentPoint32W(dc, hint, hl, &sh); hgap = S(8); }
  int x = (r.left + r.right - (si.cx + gap + sl.cx + hgap + sh.cx)) / 2, cy = (r.top + r.bottom) / 2;
  if (g_fIcon) { SelectObject(dc, g_fIcon); TextOutW(dc, x, cy - si.cy / 2, icon, 1); }
  x += si.cx + gap;
  SelectObject(dc, lf);
  TextOutW(dc, x, cy - sl.cy / 2, label, ll);
  if (hl) {   /* shortcut in a lighter shade next to the label */
    x += sl.cx + hgap;
    SetTextColor(dc, dirty_save ? th->save_hint : th->neu_hint);
    SelectObject(dc, g_fSmall);
    TextOutW(dc, x, cy - sh.cy / 2, hint, hl);
  }
}

static void paint_bar(HWND h) {
  const Theme *th = theme();
  PAINTSTRUCT ps;
  HDC dc = BeginPaint(h, &ps);
  RECT rc;
  GetClientRect(h, &rc);
  rc.bottom = S(BAR_H) + (g_edit ? S(TB_H) : 0);
  HBRUSH b = CreateSolidBrush(th->bar_bg);
  FillRect(dc, &rc, b);
  DeleteObject(b);
  b = CreateSolidBrush(th->bar_sep);
  RECT ln = rc;
  ln.top = rc.bottom - 1;
  FillRect(dc, &ln, b);
  if (g_edit) {                               /* separators between tool groups */
    for (int k = 0; k < g_nsep; k++) {
      RECT sp = { g_sepx[k], S(BAR_H) + S(10), g_sepx[k] + 1, S(BAR_H) + S(TB_H) - S(10) };
      FillRect(dc, &sp, b);
    }
  }
  DeleteObject(b);
  EndPaint(h, &ps);
}

static void layout(void) {
  RECT rc;
  GetClientRect(g_wnd, &rc);
  int bh = S(BAR_H), bt = S(BTN_H), y = (bh - bt) / 2, x = S(10);
  MoveWindow(g_btnToggle, x, y, S(132), bt, TRUE); x += S(132) + S(12);
  MoveWindow(g_btnOpen, x, y, S(150), bt, TRUE); x += S(150) + S(8);
  MoveWindow(g_btnSave, x, y, S(150), bt, TRUE); x += S(150) + S(8);
  {                                           /* theme toggle: right-aligned, never overlapping Save */
    int tw = S(104), tx = rc.right - S(10) - tw;
    if (tx < x) tx = x;
    MoveWindow(g_btnTheme, tx, y, tw, bt, TRUE);
  }
  int top = bh;
  if (g_edit) {                               /* second row: formatting bar */
    int ty = bh + (S(TB_H) - S(TOOL_H)) / 2, grp = 0;
    x = S(10);
    g_nsep = 0;
    for (int k = 0; k < NTOOLS; k++) {
      if (TOOLS[k].group != grp) {
        grp = TOOLS[k].group;
        if (g_nsep < 8) g_sepx[g_nsep++] = x + S(5);
        x += S(12);
      }
      MoveWindow(g_tools[k], x, ty, S(TOOL_W), S(TOOL_H), TRUE);
      x += S(TOOL_W) + S(4);
    }
    top += S(TB_H);
  }
  int hh = rc.bottom - top;
  MoveWindow(g_re, 0, top, rc.right, hh > 0 ? hh : 0, TRUE);
  set_rect();
}

static void maybe_rerender(void) {
  if (!g_edit && g_widthdep && abs(re_width() - g_renderW) > 2) render_view(1);
}

#ifdef MDR_TEST
static void tpass(const wchar_t *name, int ok) {
  g_testChecks++;
  if (!ok) g_testFail++;
  tlog(L"theme: %ls %ls", name, ok ? L"PASS" : L"FAIL");
}

static void tskip(const wchar_t *name, const wchar_t *why) {
  g_testChecks++;
  g_testSkip++;
  tlog(L"theme: %ls SKIP (%ls)", name, why);
}

static int rtf_braces_ok(const char *s) {
  int d = 0;
  for (const char *p = s; *p; p++) {
    if (*p == '\\') {          /* consume the escaped character/control symbol */
      if (p[1]) p++;
      continue;
    }
    if (*p == '{') d++;
    else if (*p == '}' && --d < 0) return 0;
  }
  return d == 0;
}

static COLORREF re_default_color(void) {
  CHARFORMAT2W cf;
  memset(&cf, 0, sizeof cf);
  cf.cbSize = sizeof cf;
  SendMessageW(g_re, EM_GETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
  return cf.crTextColor;
}

static void run_theme_test(void) {
  size_t nl = 0, nd = 0;
  char *rl, *rd;
  int ok;

  /* 1. light/dark RTF color tables: same source, distinct palettes, balanced braces */
  rl = md_to_rtf(g_src, 8000, 0, &nl);
  rd = md_to_rtf(g_src, 8000, 1, &nd);
  ok = rl && rd;
  if (ok) ok = strstr(rl, "\\red31\\green35\\blue40;") != NULL;
  if (ok) ok = !strstr(rl, "\\red230\\green237\\blue243;");
  if (ok) ok = strstr(rd, "\\red230\\green237\\blue243;") != NULL;
  if (ok) ok = strstr(rd, "\\red94\\green74\\blue18;") != NULL;
  if (ok) ok = rtf_braces_ok(rl) && rtf_braces_ok(rd);
  tpass(L"rtf-colortbl", ok);

  /* 1b. one palette source: shared chrome/document roles agree; emitted \colortbl mirrors doc[] */
  {
    int parity = 1, fidelity = 1;
    for (int t = 0; t < 2; t++) {
      const Theme *th = &THEMES[t];
      parity = parity && th->re_fg == th->doc[RTF_TEXT];
      parity = parity && th->bar_bg == th->doc[RTF_CODE_BG];
      parity = parity && th->bar_sep == th->doc[RTF_BORDER];
      parity = parity && th->neu_bd == th->doc[RTF_BORDER];
      parity = parity && th->tool_bd == th->doc[RTF_BORDER];
      parity = parity && th->clear_x == th->doc[RTF_CAUTION];
      Buf eb = {0};
      bs(&eb, RTF_HEAD_PRE);
      rtf_colors(&eb, t);
      bs(&eb, RTF_HEAD_POST);
      char *rtf = t ? rd : rl;
      size_t rn = t ? nd : nl;
      if (!rtf || eb.n > rn || memcmp(rtf, eb.p, eb.n)) fidelity = 0;
      free(eb.p);
    }
    tpass(L"rtf-palette-parity", parity);
    tpass(L"rtf-colortbl-fidelity", fidelity);
  }

  free(rl);
  free(rd);

  /* 2. view-mode toggle keeps links/headings and syncs the button text */
  if (!g_edit) {
    int links = g_links.n, heads = g_heads.n, was = g_dark;
    wchar_t btn[64] = { 0 };
    toggle_theme();
    GetWindowTextW(g_btnTheme, btn, 64);
    ok = g_dark != was && !wcscmp(btn, g_dark ? L"Light" : L"Dark");
    ok = ok && g_links.n == links && g_heads.n == heads;
    tpass(L"view-toggle", ok);
  } else tskip(L"view-toggle", L"edit mode");

  /* 3. edit-mode toggle: default text color, dirty state, undo stack */
  if (!g_edit) enter_edit();
  SendMessageW(g_re, EM_SETMODIFY, FALSE, 0);
  g_dirty = 0;
  toggle_theme();
  ok = re_default_color() == theme()->re_fg;
  ok = ok && g_dirty == 0 && SendMessageW(g_re, EM_GETMODIFY, 0, 0) == 0;
  tpass(L"edit-toggle-clean", ok);
  {
    LONG len0 = GetWindowTextLengthW(g_re);
    LRESULT can0, name0, can1, name1;
    int dirtyAfter, undoOk;
    SendMessageW(g_re, EM_SETSEL, (WPARAM)len0, (LPARAM)len0);
    SendMessageW(g_re, EM_REPLACESEL, TRUE, (LPARAM)L"x");
    dirtyAfter = g_dirty == 1 && SendMessageW(g_re, EM_GETMODIFY, 0, 0) != 0;
    can0 = SendMessageW(g_re, EM_CANUNDO, 0, 0);
    name0 = SendMessageW(g_re, EM_GETUNDONAME, 0, 0);
    toggle_theme();
    can1 = SendMessageW(g_re, EM_CANUNDO, 0, 0);
    name1 = SendMessageW(g_re, EM_GETUNDONAME, 0, 0);
    ok = dirtyAfter && g_dirty == 1 && SendMessageW(g_re, EM_GETMODIFY, 0, 0) != 0;
    ok = ok && re_default_color() == theme()->re_fg;
    tpass(L"edit-toggle-dirty", ok);
    /* PR-001: the recolor must not add an undo step; Ctrl+Z has to revert the text edit */
    SendMessageW(g_re, EM_UNDO, 0, 0);
    undoOk = GetWindowTextLengthW(g_re) == len0;
    tpass(L"edit-undo-after-toggle", can0 == can1 && name0 == name1 && undoOk);
    if (GetWindowTextLengthW(g_re) != len0) {   /* NBO-2: leave the buffer clean for WM_CLOSE */
      SendMessageW(g_re, EM_SETSEL, (WPARAM)len0, (LPARAM)-1);
      SendMessageW(g_re, EM_REPLACESEL, FALSE, (LPARAM)L"");
    }
    SendMessageW(g_re, EM_EMPTYUNDOBUFFER, 0, 0);
    SendMessageW(g_re, EM_SETMODIFY, FALSE, 0);
    g_dirty = 0;
    update_title();
  }

  /* 4. a manual toggle wins over later WM_SETTINGCHANGE broadcasts; without one it follows the OS */
  g_themeOverride = 1;
  g_dark = !system_is_dark();
  apply_theme(1);
  { int before = g_dark;
    SendMessageW(g_wnd, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet");
    tpass(L"settingchange-override", g_dark == before);
  }
  g_themeOverride = 0;
  g_dark = !system_is_dark();
  apply_theme(1);
  SendMessageW(g_wnd, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet");
  tpass(L"settingchange-follow", g_dark == system_is_dark());

  /* 5. shade() clamps instead of overflowing */
  tpass(L"shade-clamp", shade(RGB(200, 200, 200), 150) == RGB(255, 255, 255));

  g_themeOverride = 0;
  g_dark = system_is_dark();
  apply_theme(1);

  /* 6. escape-aware brace counting: literal braces and escaped backslashes are not structural */
  {
    int esc = rtf_braces_ok("\\\\{x}") && rtf_braces_ok("\\{\\}");
    size_t n = 0;
    char *r = md_to_rtf(L"literal { brace } and \\\\{ pair", 8000, 0, &n);
    int literal = r && strstr(r, "\\{") && strstr(r, "\\}") && rtf_braces_ok(r);
    free(r);
    tpass(L"rtf-braces-escaped", esc);
    tpass(L"rtf-braces-literal", literal);
    tpass(L"rtf-braces-unbalanced", !rtf_braces_ok("{\\rtf1 {x}") && !rtf_braces_ok("}"));
  }
}

static void run_test(void) {
  tlog(L"links=%d heads=%d refs=%d foots=%d len=%d", g_links.n, g_heads.n, g_refs.n, g_foots.n, GetWindowTextLengthW(g_re));
  for (int k = 0; k < g_heads.n; k++) tlog(L"head[%d] '%ls' -> #%ls", k, g_heads.v[k].a, g_heads.v[k].b);
  for (int k = 0; k < g_links.n && k < 40; k++) {
    FINDTEXTEXW ft;
    ft.chrg.cpMin = 0; ft.chrg.cpMax = -1; ft.lpstrText = g_links.v[k].a;
    LRESULT cp = SendMessageW(g_re, EM_FINDTEXTEXW, FR_DOWN | FR_MATCHCASE, (LPARAM)&ft);
    tlog(L"link[%d] text='%ls' url='%ls' cp=%d", k, g_links.v[k].a, g_links.v[k].b, (int)cp);
    if (cp < 0) continue;
    LONG mid = (ft.chrgText.cpMin + ft.chrgText.cpMax) / 2;
    CHARRANGE cr = { mid, mid };
    SendMessageW(g_re, EM_EXSETSEL, 0, (LPARAM)&cr);
    SendMessageW(g_re, EM_SCROLLCARET, 0, 0);
    POINTL pt;
    SendMessageW(g_re, EM_POSFROMCHAR, (WPARAM)&pt, mid);
    LPARAM xy = MAKELPARAM(pt.x + 2, pt.y + 4);
    SendMessageW(g_re, WM_MOUSEMOVE, 0, xy);
    SendMessageW(g_re, WM_LBUTTONDOWN, MK_LBUTTON, xy);
    SendMessageW(g_re, WM_LBUTTONUP, 0, xy);
  }
  run_theme_test();
#ifdef MDR_TEST_FAIL_PROBE
  tpass(L"failure-probe", 0);   /* intentional: proves a failing check yields a non-zero exit */
#endif
  tlog(L"summary: checks=%d pass=%d fail=%d skip=%d",
       g_testChecks, g_testChecks - g_testFail - g_testSkip, g_testFail, g_testSkip);
  tlog(L"--- end");
  PostQuitMessage((g_testFail || g_testSkip || g_testChecks == 0) ? 1 : 0);
}
#endif

/* in read mode the text caret stays hidden */
static LRESULT CALLBACK re_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  LRESULT r = CallWindowProcW(g_reProc, h, m, w, l);
  /* RichEdit shows the caret again at various moments; when switching back to edit
     mode the focus is recreated (toggle_mode), which resets the HideCaret count */
  if (!g_edit && m != WM_NCDESTROY && GetFocus() == h) HideCaret(h);
  return r;
}

static LRESULT CALLBACK wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
  case WM_CREATE: {
    g_wnd = h;
    g_dark = system_is_dark();
    g_themeOverride = 0;
    g_fUi = mkfont(100, FW_NORMAL, L"Segoe UI");
    g_fBold = mkfont(100, FW_BOLD, L"Segoe UI");
    g_fSmall = mkfont(90, FW_NORMAL, L"Segoe UI");
    if (font_exists(L"Segoe Fluent Icons")) g_fIcon = mkfont(115, FW_NORMAL, L"Segoe Fluent Icons");
    else if (font_exists(L"Segoe MDL2 Assets")) g_fIcon = mkfont(115, FW_NORMAL, L"Segoe MDL2 Assets");
    g_btnToggle = CreateWindowW(L"BUTTON", L"Edit", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 0, 0, h, (HMENU)(INT_PTR)ID_TOGGLE, g_inst, NULL);
    g_btnOpen = CreateWindowW(L"BUTTON", L"Open", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 0, 0, h, (HMENU)(INT_PTR)ID_OPEN, g_inst, NULL);
    g_btnSave = CreateWindowW(L"BUTTON", L"Save", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 0, 0, h, (HMENU)(INT_PTR)ID_SAVE, g_inst, NULL);
    g_btnTheme = CreateWindowW(L"BUTTON", g_dark ? L"Light" : L"Dark", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 0, 0, h, (HMENU)(INT_PTR)ID_THEME, g_inst, NULL);
    g_tf[TF_BOLD] = mkfontx(110, FW_BOLD, 0, 0, L"Segoe UI");
    g_tf[TF_ITAL] = mkfontx(115, FW_SEMIBOLD, 1, 0, L"Georgia");
    g_tf[TF_STRIKE] = mkfontx(110, FW_SEMIBOLD, 0, 1, L"Segoe UI");
    g_tf[TF_MONO] = mkfontx(95, FW_BOLD, 0, 0, L"Consolas");
    g_tf[TF_SYM] = mkfontx(120, FW_NORMAL, 0, 0, L"Segoe UI Symbol");
    g_tf[TF_ICON] = g_tf[TF_SYM];
    g_tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                            CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, h, NULL, g_inst, NULL);
    for (int k = 0; k < NTOOLS; k++) {
      g_tools[k] = CreateWindowW(L"BUTTON", TOOLS[k].tip, WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, h, (HMENU)(INT_PTR)TOOLS[k].id, g_inst, NULL);
      if (g_tip) {
        TTTOOLINFOW ti;
        memset(&ti, 0, sizeof ti);
        ti.cbSize = sizeof ti;
        ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        ti.hwnd = h;
        ti.uId = (UINT_PTR)g_tools[k];
        ti.lpszText = (LPWSTR)TOOLS[k].tip;
        SendMessageW(g_tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
      }
      SetWindowSubclass(g_tools[k], btn_proc, 1, 0);
    }
    if (g_tip) {
      TTTOOLINFOW ti;
      memset(&ti, 0, sizeof ti);
      ti.cbSize = sizeof ti;
      ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
      ti.hwnd = h;
      ti.uId = (UINT_PTR)g_btnTheme;
      ti.lpszText = (LPWSTR)L"Toggle dark mode (Ctrl+Shift+D)";
      SendMessageW(g_tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }
    SetWindowSubclass(g_btnToggle, btn_proc, 1, 0);
    SetWindowSubclass(g_btnOpen, btn_proc, 1, 0);
    SetWindowSubclass(g_btnSave, btn_proc, 1, 0);
    SetWindowSubclass(g_btnTheme, btn_proc, 1, 0);
    g_re = CreateWindowExW(0, MSFTEDIT_CLASS, L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_NOHIDESEL | ES_DISABLENOSCROLL,
                           0, 0, 0, 0, h, (HMENU)(INT_PTR)ID_EDIT, g_inst, NULL);
    if (!g_re) { MessageBoxW(h, L"Could not create the RichEdit control.", APP_NAME, MB_ICONERROR); return -1; }
    SendMessageW(g_re, EM_EXLIMITTEXT, 0, 0x7FFFFFFE);
    SendMessageW(g_re, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_LINK | ENM_DROPFILES);
    SendMessageW(g_re, EM_AUTOURLDETECT, 0, 0);
    SendMessageW(g_re, EM_SETTYPOGRAPHYOPTIONS, TO_ADVANCEDTYPOGRAPHY, TO_ADVANCEDTYPOGRAPHY);
    SendMessageW(g_re, EM_SETEDITSTYLE, SES_HIDEGRIDLINES, SES_HIDEGRIDLINES);
    g_reProc = (WNDPROC)SetWindowLongPtrW(g_re, GWLP_WNDPROC, (LONG_PTR)re_proc);
    DragAcceptFiles(g_re, TRUE);
    apply_theme(0);
    return 0;
  }
  case WM_SIZE:
    layout();
    if (!g_inSizeMove && (wp == SIZE_MAXIMIZED || (wp == SIZE_RESTORED && g_wasMax))) maybe_rerender();
    if (wp != SIZE_MINIMIZED) g_wasMax = wp == SIZE_MAXIMIZED;
    return 0;
  case WM_ENTERSIZEMOVE: g_inSizeMove = 1; return 0;
  case WM_EXITSIZEMOVE: g_inSizeMove = 0; maybe_rerender(); return 0;
  case WM_GETMINMAXINFO: {
    MINMAXINFO *mm = (MINMAXINFO *)lp;
    mm->ptMinTrackSize.x = S(600);
    mm->ptMinTrackSize.y = S(300);
    return 0;
  }
  case WM_ERASEBKGND: return 1;
  case WM_PAINT: paint_bar(h); return 0;
  case WM_DRAWITEM:
    if (((const DRAWITEMSTRUCT *)lp)->CtlID >= ID_F_BOLD) draw_tool((const DRAWITEMSTRUCT *)lp);
    else draw_button((const DRAWITEMSTRUCT *)lp);
    return TRUE;
  case WM_COMMAND:
    if (LOWORD(wp) >= ID_F_BOLD && LOWORD(wp) < ID_F_LAST) {
      if (g_edit) apply_tool(LOWORD(wp));
      return 0;
    }
    switch (LOWORD(wp)) {
    case ID_TOGGLE: toggle_mode(); return 0;
    case ID_THEME: toggle_theme(); SetFocus(g_re); return 0;
    case ID_OPEN: cmd_open(); SetFocus(g_re); return 0;
    case ID_SAVE: cmd_save(0); SetFocus(g_re); return 0;
    case ID_EDIT:
      if (HIWORD(wp) == EN_CHANGE && g_edit && !g_loading && !g_dirty) { g_dirty = 1; update_title(); }
      return 0;
    }
    break;
  case WM_NOTIFY: {
    const NMHDR *nh = (const NMHDR *)lp;
    if (nh->hwndFrom != g_re) break;
    if (nh->code == EN_LINK && !g_edit) {
      const ENLINK *e = (const ENLINK *)lp;
      if (e->msg == WM_LBUTTONUP) {
        CHARRANGE sel;
        SendMessageW(g_re, EM_EXGETSEL, 0, (LPARAM)&sel);
        if (sel.cpMin == sel.cpMax) on_link(e->chrg);
      }
      return 0;
    }
    if (nh->code == EN_DROPFILES) {
      const ENDROPFILES *df = (const ENDROPFILES *)lp;
      wchar_t p[PATHMAX];
      if (DragQueryFileW((HDROP)df->hDrop, 0, p, PATHMAX) && confirm_discard()) load_file(p);
      return 0;
    }
    break;
  }
#ifdef MDR_TEST
  case WM_APP + 1: run_test(); return 0;
#endif
  case WM_SETTINGCHANGE: {
    const wchar_t *s = (const wchar_t *)lp;
    if (g_re && !g_themeOverride && s && !wcscmp(s, L"ImmersiveColorSet")) {
      int d = system_is_dark();
      if (d != g_dark) { g_dark = d; apply_theme(1); }
    }
    break;                                    /* let DefWindowProcW see it too */
  }
  case WM_SETFOCUS: SetFocus(g_re); return 0;
  case WM_CLOSE:
    if (confirm_discard()) DestroyWindow(h);
    return 0;
  case WM_DESTROY: PostQuitMessage(0); return 0;
  }
  return DefWindowProcW(h, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE hp, LPWSTR cmd, int show) {
  (void)hp; (void)cmd;
  g_inst = hi;
  INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_WIN95_CLASSES };
  InitCommonControlsEx(&icc);
  if (!LoadLibraryW(L"Msftedit.dll")) { MessageBoxW(NULL, L"Msftedit.dll not found.", APP_NAME, MB_ICONERROR); return 1; }
  HDC dc = GetDC(NULL);
  g_dpi = GetDeviceCaps(dc, LOGPIXELSY);
  ReleaseDC(NULL, dc);

  WNDCLASSEXW wc;
  memset(&wc, 0, sizeof wc);
  wc.cbSize = sizeof wc;
  wc.lpfnWndProc = wnd_proc;
  wc.hInstance = hi;
  wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
  wc.hIconSm = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
  wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
  wc.lpszClassName = L"MarkdownReaderWnd";
  RegisterClassExW(&wc);

  RECT wa;
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
  int ww = S(1470), wh = S(735);
  if (ww > wa.right - wa.left) ww = wa.right - wa.left;
  if (wh > wa.bottom - wa.top - S(20)) wh = wa.bottom - wa.top - S(20);
  HWND h = CreateWindowExW(WS_EX_ACCEPTFILES, wc.lpszClassName, APP_NAME, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                           CW_USEDEFAULT, CW_USEDEFAULT, ww, wh, NULL, NULL, hi, NULL);
  if (!h) return 1;
  layout();

  int argc = 0;
  LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
#ifdef MDR_TEST
  test_log_reset();                /* truncate before any log line */
  if (argc < 2) {
    tlog(L"error: MDR_TEST requires a Markdown file argument");
    LocalFree(argv);
    return 2;
  }
#endif
  ShowWindow(h, show);
  UpdateWindow(h);
  /* with a file: opens formatted; without one: opens straight in edit mode */
  if (argc < 2 || !load_file(argv[1])) {
    g_src = wdup(L"", 0);
    enter_edit();
    update_title();
    SetFocus(NULL);   /* recreates the text caret */
    SetFocus(g_re);
  }
  LocalFree(argv);
#ifdef MDR_TEST
  PostMessageW(h, WM_APP + 1, 0, 0);
#endif

  ACCEL acc[] = {
    { FVIRTKEY | FCONTROL, 'O', ID_OPEN },
    { FVIRTKEY | FCONTROL, 'S', ID_SAVE },
    { FVIRTKEY | FCONTROL | FSHIFT, 'D', ID_THEME },
  };
  HACCEL ha = CreateAcceleratorTableW(acc, (int)(sizeof acc / sizeof acc[0]));
  MSG m;
  while (GetMessageW(&m, NULL, 0, 0) > 0) {
    if (!TranslateAcceleratorW(h, ha, &m)) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
  }
  return (int)m.wParam;
}
