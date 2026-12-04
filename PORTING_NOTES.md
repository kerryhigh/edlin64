# MS-DOS 4.0 EDLIN x64 source map

The source snapshots in [`upstream/`](upstream/) are from Microsoft's MIT-licensed [`microsoft/MS-DOS`](https://github.com/microsoft/MS-DOS) repository, fetched on 2026-12-03. The original files and their comments are kept verbatim beside this port. The active x64 translation is in [`edlin.asm`](edlin.asm) and [`edlin_core.inc`](edlin_core.inc).

| Upstream file | Git blob | Primary contents represented here |
| --- | --- | --- |
| `EDLIN.ASM` | `5368db0142c4b5181558e4d6e83d7617ead95d49` | startup, command loop, parser/dispatch, line-number arithmetic, BLKMOVE, MOVEFILE, MERGE, INSERT, FILLBUF, ENDED |
| `EDLCMD1.ASM` | `ea304f4fb5874e0957349187c95125db100bb6da` | APPEND, EWRITE/WRT, DELETE, PAGER/LIST, NOCOM, SEARCH/REPLAC |
| `EDLCMD2.ASM` | `decc228d31f0bf3926aff68bea12c90e4a88a387` | FINDLIN, SHOWNUM, DISPLAY, GETTEXT/FNDNEXT/REPLACE, LOADBUF/SCANEOF, QUERY/QUIT, DELBAK, text helpers |
| `EDLPARSE.ASM` | `32f6f4ce4f51fc2767b4dec4c12778eadab23822` | `parser_command`, `build_fs`, `val_sw`, Sysparse callbacks |

## Contiguous memory model

The line descriptor table has been removed. Text remains a single contiguous byte stream with the DOS sentinels and pointers represented directly:

| DOS state | x64 state | Meaning |
| --- | --- | --- |
| `START` | `gStart` | First byte of the edited text |
| `ENDTXT` | `gEndText` | Address of the in-memory `1Ah` sentinel |
| `LAST` | `gLast` | Address of the last byte in the allocated buffer |
| `POINTER` | `gPointer` | Current line address |
| `CURRENT` | `gCurrent` | 1-based current line number |
| `PTR_1` / `PTR_2` / `PTR_3` | `gPtr1` / `gPtr2` / `gPtr3` | Source, end, and destination pointers used by block commands |
| `ONE4TH` / `THREE4TH` | `gOneFourth` / `gThreeFourth` | EWRITE reserve and APPEND threshold |

`HeapAlloc` supplies one fixed 64-KiB contiguous region to model the largest DOS segment. `LAST` stays at that region's final byte; edits and block moves fail when the original space check fails. `APPEND` initially reads to the three-quarter threshold and finishes the current line. Numbered APPEND requests and `FILLBUF` continue from the same input position. `WRT` moves remaining bytes and the sentinel back to `START`; `ENDED` alternates WRT and FILLBUF until physical or text EOF. This streaming path handles files larger than the fixed buffer without changing the buffer architecture.

`MOVEFILE` follows the source register inputs (`BX=line`, `DI=gap start`, `DX=LAST`) and backward SI/DI/CX move. It leaves `ENDTXT` at the source's `BP` boundary, one byte before the shifted tail. INSERT allows its post-LF cursor only through that boundary; MERGE requests exactly `ENDTXT-POINTER` bytes and rejects a read that fills the request, matching the original strict comparison. `END_INS`/`CLOSEGAP` then moves the tail and its `1Ah` sentinel back over the unused gap.

The memory-moving operations continue to use `STD`/`CLD`, `REP MOVSB`, `REPNE SCASB`, and `REPE CMPSB`. `MOVEFILE` opens a gap by moving the tail and sentinel backward. INSERT and MERGE reserve that gap once and close the unused part by moving the tail forward. DELETE closes a range by moving the following bytes, including `1Ah`, over it. COPY and MOVE retain the original repeated-block and source-removal order.

The original input buffers remain distinct too: DOS `COMBUF` maps to the 130-byte `gCmdBuf` with a 127-character input limit, and `EDITBUF` maps to the 258-byte `gEditBuf` with a 254-character input limit. `ReadLine` selects one of these or a separate query buffer. This keeps the DOS 0Ah limits and prevents INSERT, NOCOM, and QUERY prompts from overwriting a pending command tail used by `COMOVER`.

## Routine correspondence

The source labels that describe meaningful branches are retained as aliases where the translated flow has the same point. New `bm_*`, `append_*`, and similar labels name x64-only branches. Labels that belong to a DOS API callback or a combined source routine are mapped in the last column.

### `EDLIN.ASM`

| Original routine or labels | x64 counterpart | Translation |
| --- | --- | --- |
| `EDLIN`, `SIMPED`, `CMD_LINE` | `start`, `PARSER_COMMAND`, `build_fs` | Startup, argument validation, and path setup |
| `COMMAND`, `COMOVER` | `COMMAND`/`COMOVER` labels in `start`; `ReadLine`, `PARSE`, `DISPATCH` | Prompt loop and same-line continuation through semicolon or Ctrl+Z |
| `ABORTCOM`, `ABORTINS` | `EnableCtrlCInput`, `ABORTCOM` alias, `ReadLine`, `ABORTINS` alias in INSERT | Raw console input turns Ctrl+C into an editor event; INSERT closes the gap and resumes `COMOVER`, reaching the prompt when the command tail ends |
| `PARSE`, `DISPATCH`, `SKIP1` | `PARSE`, `DISPATCH`, `SKIP1` (`kill_bl` alias) | Number parsing and COMTAB/TABLE dispatch; COMOVER resumes at the command tail |
| `GETNUM`, `CHKRANGE`, `COMERR`, `COMERR1`, `ERRORJ`, `ERROR1J` | `GETNUM`, parser/handler range checks, `dispatch_bad` | GETNUM is direct; range and error paths are distributed across the handlers |
| `MOVE`, `COPY`, `BLKMOVE`, `NXTARG`, `HAVARGS`, `NOERROR`, `SizeOK`, `HAV_ROOM`, `NoReloc`, `CopyText`, `CopyDone` | `MOVE`, `COPY`, `BLKMOVE`; matching labels retained | Range checks including the `#` endpoint, 16-bit size calculation, gap opening, BX/JG repeated `REP MOVSB`, and source deletion |
| `MOVEFILE`, `SETPTS` | `MOVEFILE`; `SETPTS` alias at its tail | Flat-pointer version of the original backward tail movement and BP/POINTER/CURRENT setup |
| `MERGE`, `MergeOK`, `MRG`, `FILEMRG`, `RESTORE`, `NAMERR` | `MERGE`, `ParseMergePath`, `OpenMergeFile`, `CLOSEGAP`; matching labels retained | Opens one gap, reads into it, drops a terminal text-mode `1Ah`, and restores the tail |
| `INSERT`, `OKIns`, `INS`, `INLP`, `MEMOK`, `MEMERRJ1`, `ENDINS`, `END_INS` | `INSERT`, `CLOSEGAP`; `INS` is `ins_source_label` because `INS` is an ML64 opcode | One gap for all inserted lines; the original BP reserve check is retained and `END_INS` closes the unused portion |
| `FILLBUF`, `ENDED` | `FILLBUF`, `ENDED` | Refill and drain the contiguous buffer before final rename |

### `EDLCMD1.ASM`

| Original routine or labels | x64 counterpart | Translation |
| --- | --- | --- |
| `APPEND`, `AppendOK`, `PARMAPP`, `COUNTLN`, `DoBackScan`, `FULLN`, `FULLN1`, `EOFCHK`, `NOMORE`, `BAD_READ`, `RET3` | `APPEND`, `LOADFILE`, `SCANEOF`; most branch names retained | Reads staged blocks, scans to line boundaries, retains unread bytes or rewinds the file, and handles EOF |
| `EWRITE`, `WRT`, `WRTADD`, `WRTADD1`, `WRTERR`, `xERROR` | `EWRITE`, `WRT`, `WRTADD`; matching labels retained | Numbered and quarter-buffer writes; compacts the remainder to START |
| `DELETE` | `DELETE`, `DELETE_RANGE` | Moves the following bytes and sentinel over the deleted range; as in DOS, DELETE ignores QFLG |
| `PAGER`, `LIST`, `display_lines` | `PAGER`, `LIST`, `DISPLAY` | Displays line ranges and advances the current line |
| `NOCOM` | `NOCOM`, `LOADBUF`, `UNQUOTE`, `REPLACE` | Edits the selected line in place |
| `SEARCH`, `search_from_curr`, `SRCH`, `NOTFND`, `PUTCURS`, `putcurs1` | `SEARCH`, `FNDFIRST`, `FNDNEXT`, `SETCURSORFOUND`; `NOTFND`/`PUTCURS` aliases | Search range, per-line continuation after LF, match display, query behavior, and current-line update |
| `REPLAC`, `replac_from_curr`, `REPLP`, `REPNXT`, `OUTCNT`, `TOOLONG` | `REPLAC`, `FNDFIRST`, `GETTEXT`, `FNDNEXT`, `REPLACEPREVIEW`, `REPLACE` | Text extraction, 16-bit remaining-count search, query preview, length check, and replacement |

### `EDLCMD2.ASM`

| Original routine or labels | x64 counterpart | Translation |
| --- | --- | --- |
| `FINDLIN`, `FINDIT`, `SCANLN`, `FINLIN`, `RET4` | `FINDLIN`; source labels retained | LF scans from the current pointer or START |
| `SHOWNUM`, `STARLIN`, `DISPONE`, `DISPLAY` | `SHOWNUM`, `DISPONE`, `DISPLAY`; `STARLIN` retained | Decimal line numbers and byte-oriented display |
| `SEND`, `OUTLN`, `StoreDone`, `StoreLF`, `Terminate` | `SEND`, `DISPLAY` | SEND is the Win32 WriteFile adapter; output-line assembly remains in DISPLAY |
| `FNDFIRST`, `GETTEXT`, `GETIT`, `OLDTXT`, `FNDNEXT`, `GETLIN` | `FNDFIRST`, `GETTEXT`, `FNDNEXT` (`GETLIN` label inside FNDNEXT) | FNDFIRST keeps the DOS 16-bit range check; FNDNEXT retains SCASB/CMPSB order and updates LSTNUM/NUMPOS incrementally |
| `REPLACE`, `DOMOV`, `COPYIN`, `MEMERR` | `REPLACE` | Moves the line tail in the correct direction and includes the sentinel in the shift |
| `LOADBUF`, `SCANEOF` | `LOADBUF`, `SCANEOF` | Copies to the fixed edit area while retaining long source lines; scans for text EOF |
| `QUERY`, `QUIT`, `DELBAK` | `QUERY`, `QUIT`, `DELBAK` | Yes/no handling, discard, and first-write backup removal |
| `UNQUOTE`, `MAKE_CNTRL`, `MAKE_CAPS`, `KILL_BL` | `UNQUOTE`, `MAKE_CNTRL`, `MAKE_CAPS`, `SKIP1` (`kill_bl` alias) | Quoted control bytes, ASCII case conversion, and separator skipping |
| `ABORTCOM`, `ABORTINS`, `ABORTMERGE` | Console-mode wrapper and ReadLine/INSERT paths | Interrupt vectors and DMA setup are replaced by Windows console/file handles |
| `CRLF`, `LF`, `ASCII`, `ASCII1`, `VAL_YN` | `msgCRLF`, `SEND`, `QUERY`, `MAKE_CAPS` | DOS console output and Y/N validation |

### `EDLPARSE.ASM`

| Original routine or labels | x64 counterpart | Translation |
| --- | --- | --- |
| `parser_command` and `parse_continue` / `parse_end` callbacks | `PARSER_COMMAND` and `CommandLineToArgvW` | Windows supplies its native wide-character argument boundaries |
| `build_fs`, `build_cont` | `build_fs` | Win32 full-path and extended-length path construction |
| `val_sw` | `val_sw` | Retains `/B` switch handling |

The `EDLPARSE.ASM` continuation labels are internal Sysparse callbacks rather than standalone EDLIN procedures. `CommandLineToArgvW` is the Windows-specific replacement; DOS drive/current-directory state does not exist in the same form on x64 Windows.

## Register correspondence

| 8086 register | x64 register | Typical retained role |
| --- | --- | --- |
| `AX` | `RAX` | Arithmetic, return values, byte work in `AL` |
| `BX` | `RBX` | Line numbers, saved indexes |
| `CX` | `RCX` | Counts and REP operations |
| `DX` | `RDX` | Pointers and secondary values |
| `SI` | `RSI` | Source pointer for string operations |
| `DI` | `RDI` | Destination pointer and SCASB scan pointer |
| `BP` | `RBP` | Saved frame/data pointer where used |
| `SP` | `RSP` | Stack; Win64 shadow space and 16-byte call alignment are added |

Win64 requires callees to preserve `RBX`, `RBP`, `RSI`, `RDI`, and `R12`–`R15`; translated procedures save the nonvolatile registers they use. Windows APIs receive arguments in `RCX`, `RDX`, `R8`, and `R9`. Those registers therefore temporarily take API argument roles at call boundaries, with 32 bytes of shadow space reserved.

## Windows adaptations and deviations

| Original DOS mechanism | Windows x64 implementation | Why this differs |
| --- | --- | --- |
| Segments, paragraph allocation, `DG:START`, 16-bit offsets | Flat 64-bit pointers inside one fixed 64-KiB `HeapAlloc` block; `EnsureBufferCapacity` performs the initial allocation and checks later requests against `LAST` | Long mode uses a flat address space and cannot address the old 16-bit data segment directly |
| Fixed DOS `LAST` and available conventional memory | `LAST` remains the final byte of the fixed allocation. Block copy, replacement, insertion, and merge retain memory-bound checks; APPEND/WRT keep the three-quarter/one-quarter thresholds | Windows does not provide DOS paragraph ownership, so a fixed 64-KiB block approximates the original segment's maximum while retaining its contiguous layout |
| DOS `READ` plus `LSEEK` to return bytes after the last complete line | `LOADFILE` stages ReadFile blocks; unconsumed bytes stay staged. If the buffer fills mid-line, `SetFilePointerEx` rewinds the staged suffix and partial line | Windows block reads can run past the last LF. Staging preserves the same logical input position without replacing the scan/copy algorithm |
| `INT 21h` open/read/write/close/rename/delete | Small Win32 handle wrappers use `CreateFileW`, `ReadFile`, `WriteFile`, `CloseHandle`, `MoveFileExW`, and `DeleteFileW` | DOS interrupts and 16-bit handles cannot run in a native x64 process |
| `INT 21h` buffered keyboard input and vector 23h | Console input mode disables processed, line, and native echo behavior; `ReadLine` echoes DOS-style characters into separate COMBUF/EDITBUF-sized buffers and turns Ctrl+C into an editor event; the old console mode is restored on exit | Windows console events and DOS interrupt vectors have different semantics. Ctrl+C must reach the editor without terminating the process |
| DOS filename bytes and 8.3 sibling names | UTF-16 paths, `GetFullPathNameW`, `\\?\` / `\\?\UNC\` prefixes, and wide file APIs | This is the requested long-filename support and stays in the OS path layer |
| DOS Sysparse callbacks and switch scanning | `CommandLineToArgvW` for process arguments; the original `/B` switch result is retained | There is no x64-compatible DOS Sysparse service |
| `FNDFIRST` text extraction through DOS offsets | `GETTEXT` receives flat x64 pointers from the caller; `FNDFIRST` retains its final 16-bit range-length check | Command text is already in Windows-owned command buffers; the byte range and search-count test still follow the source |
| `FNDNEXT` compares the old pattern directly in the DOS segment | `FNDNEXT` uses the same SCASB/CMPSB order and 16-bit SRCHCNT, with a guard against reading past `LAST` | The guard prevents an x64 access outside the allocated region; matches may still compare across the requested line-range endpoint as the DOS code does |
| DOS memory exhaustion and 16-bit multiplication | Fixed 64-KiB boundary; BLKMOVE retains 16-bit `MUL`, BX decrement, signed `JG`, and overflow checks while pointers use 64-bit addresses | Flat pointers require wider addresses; arithmetic that affects DOS results remains word-sized |
| DOS BIOS display mode and `Disp_Len` | `InitDisplaySize` reads the visible Windows console window through `GetConsoleScreenBufferInfo` | The DOS video BIOS is not present in a console process |

`ABORTMERGE`'s DMA-buffer reset has no Windows equivalent because `ReadFile` uses a file handle and caller buffer. The optional KANJI/DBCS branches in the DOS sources are not built into this byte-oriented port.

The original `INS` label is documented as `ins_source_label` in the x64 listing because `INS` names a string-input opcode in ML64 and cannot serve as a label. This is a naming-only deviation; its control-flow position is unchanged.

## Verification scope

`tests/test_edlin.ps1` runs 42 checks covering command behavior and COMOVER chaining, Ctrl+C input and insert-tail continuation, INSERT/MERGE last-byte boundaries, the `#` BLKMOVE endpoint, quote-control translation, DOS 16-bit block-size overflow, streaming APPEND and ENDED on a 200-KiB file, fixed contiguous-buffer structure, original EDITBUF input limits, replacement preview/query, repeated same-line replacement, per-line SEARCH continuation and its incremental 16-bit state, `/B` before and after the filespec, backups, Unicode names, and a 320-character extended path. It also checks that `?D` does not add a query absent from DOS EDLIN and statically checks the source BLKMOVE, MOVEFILE, FNDFIRST, and FNDNEXT instruction sequences. The x64 image is built by `build.ps1` with ML64 and has no C runtime dependency.

These are behavioral tests against the DOS source's algorithms and file-format rules. This environment does not have a 16-bit MASM/DOS linker or DOS emulator installed, so the upstream 8086 executable could not be built and run side-by-side here. The original source snapshots are included for direct comparison; no claim of byte-for-byte execution equivalence is made for the listed Windows adaptations.
