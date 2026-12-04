# EDLIN for 64-bit Windows

This is a native x64 assembly port of the line-oriented editor in Microsoft's MS-DOS 4.0 source release. Its command model follows the original EDLIN modules; Win32 wide-character file APIs provide modern file-name support, including Unicode names and extended-length paths.

Edited text uses one contiguous `START`/`ENDTXT`/`LAST` byte buffer. APPEND reads through the original three-quarter threshold or a requested line count; WRT compacts the remaining bytes; E drains further input-buffer passes before committing the file. There is no per-line descriptor table.

The port follows Microsoft's MS-DOS 4.0 [`EDLIN.ASM`](https://github.com/microsoft/MS-DOS/blob/main/v4.0/src/CMD/EDLIN/EDLIN.ASM), [`EDLCMD1.ASM`](https://github.com/microsoft/MS-DOS/blob/main/v4.0/src/CMD/EDLIN/EDLCMD1.ASM), [`EDLCMD2.ASM`](https://github.com/microsoft/MS-DOS/blob/main/v4.0/src/CMD/EDLIN/EDLCMD2.ASM), and [`EDLPARSE.ASM`](https://github.com/microsoft/MS-DOS/blob/main/v4.0/src/CMD/EDLIN/EDLPARSE.ASM), plus related support files in [the upstream EDLIN directory](https://github.com/microsoft/MS-DOS/tree/main/v4.0/src/CMD/EDLIN). The original source's MIT license is preserved verbatim at [`upstream/LICENSE`](upstream/LICENSE). The root [`LICENSE`](LICENSE) retains that IBM and Microsoft copyright notice alongside the port's 2026 kerryhigh notice.

## Build

Run `.\build.ps1` from PowerShell on a Windows machine with Visual Studio's x64 C++ build tools and the Windows 10/11 SDK installed. The script invokes Microsoft's `ml64.exe` and linker, embeds the long-path-aware manifest, and writes one runtime artifact: `edlin.exe`. The executable uses only Windows system DLLs (`kernel32.dll` and `shell32.dll`); it has no C runtime dependency.

## Download

The native x64 binary is available from the [latest GitHub release](https://github.com/kerryhigh/edlin64/releases/latest). Release assets include the MIT license notice; the source and original upstream license are also included in the repository.

## Run

```text
edlin.exe "path with spaces\notes.txt"
edlin.exe "path with spaces\notes.txt" /B
```

The optional `/B` switch reads through physical EOF and preserves embedded Ctrl+Z bytes. It can appear before or after the filespec, as with the original SYSPARSE parser. Without it, Ctrl+Z marks the end of a DOS text file. File text is kept byte-oriented like the DOS editor, and an incomplete final line is completed with CRLF. Loaded long lines remain in the text buffer; the 254-byte edit/display work area limits interactive line edits.

At the `*` prompt, the port supports the original command letters:

| Command | Action |
| --- | --- |
| `A` | Append through the next buffer threshold; a number before `A` requests that many more lines, for example `5A`. |
| `C` | Copy a line range before a destination line; an optional fourth number repeats the copied block. |
| `D` | Delete a line or range. |
| `E` | Save, move the previous file to `.BAK`, and exit. |
| `I` | Insert lines before a line; enter Ctrl+Z on a line by itself to finish. |
| `L` | List lines. |
| `M` | Move a line range before a destination line. |
| `P` | Page through lines. |
| `Q` | Ask before discarding the edit. |
| `R` | Replace text using the DOS Ctrl+Z separator: `Rold^Znew` (`^Z` means the Ctrl+Z byte inside the command). |
| `S` | Search using `Stext`. |
| `T` | Merge another file before the current or specified line, as in `T"other file.txt"`. |
| `W` | Write the first N lines to the scratch file and remove them from the in-memory buffer; with no number, write all remaining lines. `E` commits the scratch file. |

Line ranges use forms such as `1,4D`, `3L`, and `1,3C8`. `.` means the current line, `#` means the line after the last line, and `+N` / `-N` are relative line numbers. Prefix a search or replacement with `?` to ask before each decision, for example `?Stext` or `?Rold^Znew` (with a Ctrl+Z byte between the old and new text). A continued search resumes after the next LF, matching DOS EDLIN's one-match-per-line query flow. The historical DELETE routine ignores that query flag.

Commands separated by semicolons on one input line continue through the original `COMOVER` flow, for example `2D;1L`. The semicolon is consumed as a separator in that position; a semicolon entered as a command by itself still performs the original `NOCOM` line edit.

The output name is the single `edlin.exe` file. On save, EDLIN writes a same-directory `.$$$` temporary file and keeps a `.BAK` backup, following the DOS workflow.

Ctrl+C ends an active insert after keeping complete lines already entered. EDLIN then resumes any remaining same-line commands through `COMOVER` and returns to the `*` prompt when that command tail is done. The console input mode is restored when EDLIN exits.

## Source correspondence

The upstream MS-DOS 4.0 modules and MIT license are included in [`upstream/`](upstream/). The Windows assembly keeps the original command flow, contiguous memory model, routine names, and register roles where the Win64 ABI permits. [`PORTING_NOTES.md`](PORTING_NOTES.md) maps the source routines and documents the OS-specific adaptations.

## Test

After building, run `pwsh -NoProfile -File .\tests\test_edlin.ps1` to exercise commands and same-line chaining, streaming APPEND/ENDED, the original edit-buffer limit, replacement parsing and preview, file saves and backups, Unicode and extended paths, `/B`, query mode, and Ctrl+C behavior.
