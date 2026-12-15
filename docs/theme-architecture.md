# Theme architecture and regression testing

This document explains how Markdown Reader defines and applies its light/dark theme and how the theme regression suite is built and run. It describes the current implementation, not a change history.

## Purpose

The application has one native window that switches between formatted View mode and raw Edit mode. The theme subsystem keeps the owner-drawn chrome, the RichEdit canvas, and every RTF document color on one semantic palette, follows the Windows app theme at startup and on `ImmersiveColorSet` broadcasts, and allows a session-only manual override.

## Entry points

- `system_is_dark()` reads `HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize\AppsUseLightTheme` (`0` means dark; errors default to light).
- `WM_CREATE` initializes `g_dark` and `g_themeOverride`, creates the Dark/Light button, and calls `apply_theme(0)` before the window is shown.
- `toggle_theme()` is reached from the button (`ID_THEME`) and `Ctrl+Shift+D`; it sets `g_themeOverride = 1`, flips `g_dark`, and calls `apply_theme(1)`.
- `WM_SETTINGCHANGE` compares `lParam` with `ImmersiveColorSet`; when the user has not manually overridden the theme, it re-reads the OS preference and applies it on change.
- `apply_theme(updateContent)` updates the DWM title bar, the RichEdit scrollbar and tooltip visual style, the canvas background (`EM_SETBKGNDCOLOR`), and the button label. It re-renders View mode through `render_view(1)` and recolors Edit mode in place with `EM_SETCHARFORMAT`, preserving text, selection, scroll, dirty state, and the undo stack. If the Edit-mode undo check fails, the behavior requires a deliberate decision before changing undo logic.
- `enter_edit()` uses `theme()->re_fg` as the default Edit-mode text color.

`dwmapi.dll` and `uxtheme.dll` are resolved dynamically, so the executable keeps only OS-level dependencies.

## Single palette source

`Theme` (src/main.c:87) holds owner-drawn chrome fields plus a document-role array:

```c
COLORREF doc[RTF_ROLE_COUNT + 1]; /* index 0 unused; 1..19 mirror \colortbl */
```

`THEMES[0]` is Light and `THEMES[1]` is Dark (src/main.c:103). The document roles are named `RTF_TEXT` (slot 1) through `RTF_CAUTION` (slot 19) at src/main.c:64-83. `RTF_ROLE_COUNT` is 19.

`rtf_colors(Buf *b, int dark)` (src/main.c:1457) generates the `\colortbl` entries from `THEMES[dark].doc`; `md_to_rtf()` (src/main.c:1466) emits the generated table between the unchanged `RTF_HEAD_PRE` and `RTF_HEAD_POST` framing. Renderer sites use the named role constants (and `RTF_STR(...)` where the RTF command is a string literal). Do not reintroduce `RTF_COLORS_LIGHT`/`RTF_COLORS_DARK` or raw positional commands such as `\cf3`, `\clcbpat4`, `\brdrcf6`, or `\highlight12`.

### Shared roles and intentionally distinct roles

Four roles are intentionally shared between chrome and document in both themes:

| Role | Chrome field | Document role |
|---|---|---|
| Body text | `re_fg` | `RTF_TEXT` |
| Bar / code-block background | `bar_bg` | `RTF_CODE_BG` |
| Borders | `bar_sep`, `neu_bd`, `tool_bd` | `RTF_BORDER` |
| Clear-X / caution | `clear_x` | `RTF_CAUTION` |

Some Light/Dark chrome values are intentionally different from their document counterparts and must remain distinct fields with their current values:

- Light `mark_bg` vs `RTF_HIGHLIGHT`;
- Light `neu_hint` vs `RTF_MUTED`;
- Light `edit_fg` vs `RTF_HEADING`;
- Dark `save_bg` vs `RTF_LINK`.

`re_bg` is a chrome-only canvas field applied through `EM_SETBKGNDCOLOR`; it is not an RTF slot.

The shared-role invariant is enforced by `rtf-palette-parity`, and the emitted header is checked against the palette by `rtf-colortbl-fidelity`.

## Regression suite

The release build never defines `MDR_TEST`. The test gate is opt-in:

```text
build-test.bat
build-test.bat probe
```

`build-test.bat` compiles `src/main.c` with `-DMDR_TEST` into `build\MarkdownReaderTest.exe`, runs it against `example\example.md`, prints `build\mdr_test.log`, and propagates the process exit code. The process resets the log at the start of each run, writes a `summary:` line, and exits automatically after `--- end`. It exits `0` only when checks ran and no check failed or was skipped; `SKIP` is not a pass. `build-test.bat probe` builds a separate binary with `-DMDR_TEST_FAIL_PROBE`; one intentional check fails, so the probe exits non-zero without editing tracked source.

The suite currently covers:

- `rtf-colortbl`, `rtf-palette-parity`, `rtf-colortbl-fidelity`;
- `rtf-braces-escaped`, `rtf-braces-literal`, `rtf-braces-unbalanced`;
- `view-toggle`, `edit-toggle-clean`, `edit-toggle-dirty`, `edit-undo-after-toggle`;
- `settingchange-override`, `settingchange-follow`;
- `shade-clamp`.

The normal suite has 13 checks; the probe adds one. Gates must require zero failures and zero skips, not a fixed count.

## Known constraints and traps

- Keep `RTF_HEAD_PRE`, `RTF_HEAD_POST`, emission order, and every non-color byte unchanged when touching the palette. Full `md_to_rtf()` output must remain byte-identical for both themes; it is verified with an external dump harness that compares the baseline and current sources, and that harness is not committed to the repository.
- A new document color role requires updating `RTF_ROLE_COUNT`, the slot macro, both `THEMES` initializers, `rtf_colors()`'s loop bound, and every renderer use.
- `rtf_braces_ok` must skip backslash escape pairs, including an escaped backslash before a brace; documents may contain unbalanced literal braces. It is a bounded checker, not a full RTF parser.
- Edit-mode undo behavior across `Msftedit.dll` versions is host-scoped. The harness checks `EM_CANUNDO`, `EM_GETUNDONAME`, and that one `EM_UNDO` reverts the text edit, not the recolor. Do not add speculative COM/TOM undo suspension unless the check fails and a new decision is made.
- The suite is a GUI process: it opens a window briefly, and the visual Light/Dark appearance still requires human acceptance. The automated byte comparison proves document color output, not perceived rendering.
- The probe's non-zero exit is intentional; distinguish it from a real failure via the `PROBE:` line and the `failure-probe FAIL` / `fail=1` log entry.
- The manual theme choice is session-only and is not persisted across restarts; the app follows `AppsUseLightTheme` again at the next launch.

## Evidence

- `src/main.c`: `RTF_TEXT`..`RTF_CAUTION` (64-83), `Theme`/`THEMES` (87-113), `rtf_colors()` (1457), `md_to_rtf()` (1466), `system_is_dark()` (1888), `apply_theme()` (1927), `toggle_theme()` (1956), `WM_SETTINGCHANGE` (3354), and the `MDR_TEST` functions (1558, 3035-3220).
- `build-test.bat`, `build.bat`, `.gitignore`, and the `## 🧪 Testing` section of `README.md`.
- `example/example.md` is the default fixture; alert colors are covered by synthetic fixtures in the test plan.

## Open questions

- Cross-version `Msftedit.dll` undo behavior remains unverified outside the current Windows host.
- OS-owned dialogs (`Open`, `Save`, message boxes) intentionally follow the OS theme rather than the in-session manual override.
- The manual theme choice is intentionally not persisted; cross-restart persistence would require a separate product decision.
