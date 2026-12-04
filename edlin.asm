; 64-bit Windows port of MS-DOS 4.0 EDLIN.
; Original source: microsoft/MS-DOS, v4.0/src/CMD/EDLIN/ (MIT licensed).
; The original module sources and their comments are retained in .\upstream\.
; This file keeps the original command flow, labels and 8086 register roles
; where the Win64 ABI permits; Win32 file/console calls replace DOS INT 21h.
;
; ORIGINAL SPECIFICATION (EDLIN.ASM):
; MODULE NAME: EDLIN.SAL
; DESCRIPTIVE NAME: LINE TEXT EDITOR
; FUNCTION: EDLIN IS A SIMPLE, LINE ORIENTED TEXT EDITOR. IT PROVIDES
;           USERS OF DOS THE ABILITY TO CREATE AND EDIT TEXT FILES.
; ENTRY POINT: EDLIN
; INPUT: DOS COMMAND LINE, EDLIN COMMANDS, TEXT
; REVISION HISTORY: MS-DOS 4.00; SYSPARSE, MESSAGE RETRIEVER, DBCS,
;                   ENHANCED VIDEO, EXTENDED OPENS, SCROLLING ERROR.
; COPYRIGHT: "MS DOS EDLIN UTILITY", VERSION 4.00 (C) COPYRIGHT 1988 Microsoft
;
; REGISTER TRANSLATION NOTES:
; DOS AX/BX/CX/DX/SI/DI/BP/SP map to RAX/RBX/RCX/RDX/RSI/RDI/RBP/RSP.
; AL/AH and the low 16/32-bit names retain their original narrow operations.
; SI/DI remain source/destination indexes for LODS/STOS/CMPS/MOVS; CX/ECX/RCX
; remains the repeat count. DS:SI and ES:DI become flat pointers in RSI/RDI.
; Win64 reserves RCX/RDX/R8/R9 for call arguments and requires 32-byte shadow
; space, so API-call boundaries may use those registers for ABI arguments.
; Segment registers, DOS interrupt calls, paragraph allocation and video/DOS
; parser services are replaced by flat Win32 handles and wide-character APIs.
;
; Long-name revision: retain the DOS basename/extension and .BAK/.$$$ workflow,
; but normalize names with GetFullPathNameW and prefix long/UNC paths with
; \\?\ or \\?\UNC\ before calling Win32 file APIs.

option casemap:none

STD_INPUT_HANDLE        equ -10
STD_OUTPUT_HANDLE       equ -11
INVALID_HANDLE_VALUE    equ -1
GENERIC_READ            equ 80000000h
GENERIC_WRITE           equ 40000000h
FILE_SHARE_READ         equ 1
OPEN_EXISTING           equ 3
CREATE_ALWAYS           equ 2
FILE_ATTRIBUTE_NORMAL   equ 80h
FILE_ATTRIBUTE_READONLY equ 1
MOVEFILE_REPLACE_EXISTING equ 1
MOVEFILE_WRITE_THROUGH  equ 8
HEAP_ZERO_MEMORY        equ 8
ENABLE_PROCESSED_INPUT  equ 1
ENABLE_LINE_INPUT       equ 2
ENABLE_ECHO_INPUT       equ 4
MAX_PATH_CHARS          equ 32760
MAX_LINE_LENGTH         equ 254
QUOTE_CHAR              equ 22h

includelib kernel32.lib
includelib shell32.lib

EXTERN GetStdHandle:PROC
EXTERN GetConsoleMode:PROC
EXTERN GetConsoleScreenBufferInfo:PROC
EXTERN SetConsoleMode:PROC
EXTERN GetCommandLineW:PROC
EXTERN GetProcessHeap:PROC
EXTERN HeapAlloc:PROC
EXTERN HeapFree:PROC
EXTERN ReadFile:PROC
EXTERN SetFilePointerEx:PROC
EXTERN WriteFile:PROC
EXTERN CreateFileW:PROC
EXTERN CloseHandle:PROC
EXTERN GetLastError:PROC
EXTERN GetFileAttributesW:PROC
EXTERN GetFullPathNameW:PROC
EXTERN MoveFileExW:PROC
EXTERN DeleteFileW:PROC
EXTERN ExitProcess:PROC
EXTERN LocalFree:PROC
EXTERN CommandLineToArgvW:PROC
EXTERN MultiByteToWideChar:PROC

PRINTBUF macro labelName, countValue
    mov rcx, gOutHandle
    lea rdx, labelName
    mov r8d, countValue
    lea r9, gBytesWritten
    mov qword ptr [rsp+20h], 0
    call WriteFile
endm

.data
msgUsage        db "Usage: edlin <file> [/B]",13,10
lenUsage        equ $-msgUsage
msgNewFile      db "New file",13,10
lenNewFile      equ $-msgNewFile
msgPrompt       db "*"
msgPromptLen    equ $-msgPrompt
msgBadCommand   db "?",13,10
lenBadCommand   equ $-msgBadCommand
msgCannotOpen   db "File not found or cannot be opened.",13,10
lenCannotOpen   equ $-msgCannotOpen
msgCannotRead   db "Cannot read input file.",13,10
lenCannotRead   equ $-msgCannotRead
msgCannotCreate db "Cannot create temporary file.",13,10
lenCannotCreate equ $-msgCannotCreate
msgLineTooLong  db "Line too long.",13,10
lenLineTooLong  equ $-msgLineTooLong
msgWriteError   db "Write error.",13,10
lenWriteError   equ $-msgWriteError
msgInsufficientMemory db "Insufficient memory.",13,10
lenInsufficientMemory equ $-msgInsufficientMemory
msgSaved        db "Saved.",13,10
lenSaved        equ $-msgSaved
msgNoMore       db "No more lines.",13,10
lenNoMore       equ $-msgNoMore
msgSearchMiss   db "No such string.",13,10
lenSearchMiss   equ $-msgSearchMiss
msgQueryReplace db "Replace this occurrence? (Y/N) "
lenQueryReplace equ $-msgQueryReplace
msgQueryQuit    db "Abort edit (Y/N)? "
lenQueryQuit    equ $-msgQueryQuit
msgQuerySearch  db "Continue search (Y/N)? "
lenQuerySearch  equ $-msgQuerySearch
msgReadOnly     db "Read-only file.",13,10
lenReadOnly     equ $-msgReadOnly
msgCRLF         db 13,10
msgCRLFLen      equ 2
msgErase        db 8,32,8
msgEraseLen     equ 3
msgColon        db ":"
msgColonLen     equ 1
msgStar         db "*"
msgStarLen      equ 1
msgSpace        db " "
msgSpaceLen     equ 1
msgQuestion     db "?"
msgQuestionLen  equ 1
msgReplace      db "Replace?"
msgReplaceLen   equ 8
msgY            db "Y"
msgN            db "N"
msgEOF          db 1Ah
msgEOFlen       equ 1
pathExtPrefix   dw 005Ch,005Ch,003Fh,005Ch,0000h
pathUncPrefix   dw 005Ch,005Ch,003Fh,005Ch,0055h,004Eh,0043h,005Ch,0000h
suffixTemp      dw 002Eh,0024h,0024h,0024h,0000h
suffixBackup    dw 002Eh,0042h,0041h,004Bh,0000h

.data?
gHeap           dq ?
gInHandle       dq ?
gOutHandle      dq ?
gFileHandle     dq ?
gMergeHandle    dq ?
gTempHandle     dq ?
gArgv           dq ?
gArgc           dd ?
gBytesRead      dd ?
gBytesWritten   dd ?
gLastError      dd ?
gExitCode       dd ?
gConsoleMode    dd ?
gConsoleInfo    dw 11 dup (?)
gDisplayRows    dq ?
gListSpan       dq ?
gPageSpan       dq ?
gListBack       dq ?
gConsoleModeSet db ?
gCtrlC          db ?
gCancelCommand  db ?
gInputPos       dq ?
gInputLen       dq ?
gLineLen        dq ?
gLineCount      dq ?
gBufferCapacity dq ?
gOneFourth      dq ?
gStart          dq ?
gEndText        dq ?
gLast           dq ?
gThreeFourth    dq ?
gPointer        dq ?
gFoundPtr       dq ?
gFoundLine      dq ?
gRequestedLine  dq ?
gPtr1           dq ?
gPtr2           dq ?
gPtr3           dq ?
gCopySize       dw ?
gCopyLen        dw ?
gGapStart       dq ?
gGapEnd         dq ?
gGapTailStart   dq ?
gInsertCursor   dq ?
gGapOpen        dq ?
gMoveFlag       dq ?
gEOFReached     dq ?
gMergeSize      dq ?
gMergeRead      dq ?
gLineStart      dq ?
gLineEnd        dq ?
gLastLine       dq ?
gCommandIndex   dq ?
gTempLineCount  dq ?
gReadCount      dq ?
gReadBufferPos  dq ?
gReadBufferLen  dq ?
gReadBufferRawLen dq ?
gAppendTarget   dq ?
gAppendLineTarget dq ?
gAppendLineCount dq ?
gAppendLastLF   dq ?
gAppendCopyCount dq ?
gAppendFoundLF  db ?
gSourceEOF      dq ?
gSourceEOFPending dq ?
gAppendMode     dq ?
gSeekDistance   dq ?
gEOFByte        db ?
gFourth         db ?
gDelFlag        db ?
gQueryResult    db ?
gCurrent        dq ?
gDirty          dq ?
gEnding         dq ?
gBinaryMode     dq ?
gHasEOFMarker   dq ?
gWasExisting    dq ?
gReadOnly       dq ?
gInsertIndex    dq ?
gInputByte      db ?
gSkipLineFeed   db ?
gError          db ?
gQuery          db ?
gFound          db ?
gInByte         db ?
gParam1         dq ?
gParam2         dq ?
gParam3         dq ?
gParam4         dq ?
gParamCt        dq ?
gParsePtr       dq ?
gRestPtr        dq ?
gParseValue     dq ?
gParseBad       dq ?
gCommand        db ?
gCmdLen         dq ?
gLineInputPtr   dq ?
gLineInputMax   dq ?
gEmitPtr        dq ?
gEmitLen        dq ?
gWritePtr       dq ?
gWriteLen       dq ?
gPathArg        dq ?
gNormInput      dq ?
gNormFull       dq ?
gNormOutput     dq ?
gNormLength     dq ?
gPathLength     dq ?
gStemLength     dq ?
gLastSep        dq ?
gDotIndex       dq ?
gWriteEnd       dq ?
gSearchStart    dq ?
; EDLCMD2.ASM: SRCHCNT and LSTNUM are 16-bit DOS counters; NUMPOS is a pointer.
gSearchRemain   dw ?
gSearchLineNo   dw ?
gSearchLineStart dq ?
gSearchLen      dq ?
gSearchPtr      dq ?
gTextLen        dq ?
gTextNextPtr    dq ?
gHaveSearchText dq ?
gHaveReplaceText dq ?
gReplaceLen     dq ?
gTextTerminator db ?
gOldLen         dq ?
gNewPtr         dq ?
gNewLen         dq ?
gTotalMatches   dq ?
gDisplayStart   dq ?
gDisplayEnd     dq ?
gQuestionPtr    dq ?
gQuestionLen    dq ?
gInsertCount    dq ?
gMergeWide      dw 4096 dup (?)
gAttr           dq ?
gTempValue      dq ?
gInputBuf       db 4096 dup (?)
gReadBuf        db 8192 dup (?)
gLineBuf        db 256 dup (?)
; EDLIN.ASM: COMBUF is 82h bytes (128-byte DOS line input plus its header).
gCmdBuf         db 130 dup (?)
; EDLIN.ASM: EDITBUF is 258 bytes; its 255-byte DOS input limit allows 254 text bytes.
gEditBuf        db 258 dup (?)
gQueryBuf       db 130 dup (?)
gNumBuf         db 64 dup (?)
gMergeAnsi      db 4096 dup (?)
gMergeAnsiLen   dq ?
gSearchBuf      db 256 dup (?)
gReplaceBuf     db 256 dup (?)
gFullPath       dw 32768 dup (?)
gPath           dw 32768 dup (?)
gTempPath       dw 32768 dup (?)
gBackupPath     dw 32768 dup (?)
gFullPath2      dw 32768 dup (?)
gPath2          dw 32768 dup (?)

.data
COMTAB          db 13,";ACDEILMPQRSTW"
align 8
COMTABLE        dq NOCOM,NOCOM,APPEND,COPY,DELETE,ENDED,INSERT,LIST,MOVE,PAGER,QUIT,REPLAC,SEARCH,MERGE,EWRITE
gOutLineBuf     db 512 dup (?)

.code
PUBLIC start
; EDLIN.ASM: EDLIN/SIMPED through the DOS open/load and command loop.
; The 8086 startup kept the filename and line state in DG; these globals keep
; the same logical state while Win32 handles replace RD_HANDLE/WRT_HANDLE.
start PROC
    push rbx
    push rsi
    push rdi
    push rbp
    push r12
    push r13
    push r14
    push r15
    sub rsp, 48h

    call GetProcessHeap
    mov gHeap, rax
    mov ecx, STD_INPUT_HANDLE
    call GetStdHandle
    mov gInHandle, rax
    mov ecx, STD_OUTPUT_HANDLE
    call GetStdHandle
    mov gOutHandle, rax
    call InitDisplaySize
    mov gTempHandle, INVALID_HANDLE_VALUE
    mov gFileHandle, INVALID_HANDLE_VALUE
    mov gMergeHandle, INVALID_HANDLE_VALUE
    mov gCurrent, 1

    call PARSER_COMMAND
    test eax, eax
    jnz args_ok
    cmp gArgv, 0
    je usage_exit
    jmp usage_exit_free
args_ok:
    mov rcx, gPathArg
    mov gNormInput, rcx
    lea rax, gFullPath
    mov gNormFull, rax
    lea rax, gPath
    mov gNormOutput, rax
    call build_fs
    cmp eax, 1
    jne path_error_exit
    call BuildSiblingPaths
    cmp eax, 1
    jne path_error_exit

    xor ecx, ecx
    call EnsureBufferCapacity
    test eax, eax
    jz memory_error_exit
    mov rax, gStart
    mov gEndText, rax
    mov gPointer, rax
    mov byte ptr [rax], 1Ah
    mov gCurrent, 1
    mov gLineCount, 0

    lea rcx, gPath
    call CreateInputFile
    cmp rax, INVALID_HANDLE_VALUE
    jne file_opened
    cmp gLastError, 2
    jne open_error_exit
    mov gWasExisting, 0
    mov gSourceEOF, 1
    mov gHasEOFMarker, 0
    PRINTBUF msgNewFile, lenNewFile
    jmp create_temp

file_opened:
    mov gWasExisting, 1
    mov gFileHandle, rax
    lea rcx, gPath
    call GetFileAttributesW
    cmp eax, -1
    je load_existing
    mov gAttr, rax
    test eax, FILE_ATTRIBUTE_READONLY
    jz load_existing
    mov gReadOnly, 1
load_existing:
    ; EDLIN.ASM startup sets PARAM1=0 and calls APPEND, leaving room in the
    ; allocated segment. Keep the input handle open so later APPEND/FILLBUF
    ; calls can continue at the exact file position.
    mov gParam1, 0
    mov gParamCt, 1
    mov gEnding, 1
    call APPEND
    mov gEnding, 0
    cmp gError, 0
    jne load_error_exit

create_temp:
    lea rcx, gTempPath
    call CreateTempFile
    cmp rax, INVALID_HANDLE_VALUE
    je create_error_exit
    mov gTempHandle, rax
    call EnableCtrlCInput

COMMAND:
ABORTCOM:
main_loop:
    PRINTBUF msgPrompt, msgPromptLen
    lea rax, gCmdBuf
    mov gLineInputPtr, rax
    mov gLineInputMax, 127
    call ReadLine
    cmp eax, 0
    je discard_exit
    cmp gCtrlC, 0
    jne main_loop
    lea rax, gCmdBuf
    mov gParsePtr, rax
command_parse:
    call PARSE
    cmp eax, 1
    jne bad_command
    call DISPATCH
    cmp gCtrlC, 0
    je command_after_dispatch
    ; EDLIN.ASM's ABORTINS calls END_INS and jumps to COMOVER. Preserve that
    ; continuation so commands after a semicolon still run after Ctrl+C.
    cmp gCommand, 'I'
    jne main_loop
    mov gCtrlC, 0
command_after_dispatch:
COMOVER:
    ; Original COMOVER resumes at COMLINE. A CR returns to COMMAND; semicolon
    ; and ^Z are consumed before parsing the next command on the same line.
    mov rax, gRestPtr
    mov gParsePtr, rax
    call SKIP1
    mov rsi, gParsePtr
    mov al, byte ptr [rsi]
    test al, al
    jz main_loop
    cmp al, 0Dh
    je main_loop
    cmp al, 1Ah
    je command_delimiter
    cmp al, ';'
    jne command_parse
command_delimiter:
    inc rsi
    mov gParsePtr, rsi
    jmp command_parse

bad_command:
    PRINTBUF msgBadCommand, lenBadCommand
    jmp main_loop

usage_exit:
    PRINTBUF msgUsage, lenUsage
    mov ecx, 2
    jmp exit_process
usage_exit_free:
    mov rcx, gArgv
    call LocalFree
    PRINTBUF msgUsage, lenUsage
    mov ecx, 2
    jmp exit_process
path_error_exit:
    PRINTBUF msgCannotOpen, lenCannotOpen
    mov ecx, 1
    jmp exit_process
open_error_exit:
    PRINTBUF msgCannotOpen, lenCannotOpen
    mov ecx, 1
    jmp exit_process
load_error_exit:
    mov rcx, gFileHandle
    cmp rcx, INVALID_HANDLE_VALUE
    je load_error_print
    call CloseHandle
load_error_print:
    PRINTBUF msgCannotRead, lenCannotRead
    mov ecx, 1
    jmp exit_process
create_error_exit:
    PRINTBUF msgCannotCreate, lenCannotCreate
    mov ecx, 1
    jmp exit_process
memory_error_exit:
    PRINTBUF msgInsufficientMemory, lenInsufficientMemory
    mov ecx, 1
    jmp exit_process

discard_exit:
    mov rcx, gTempHandle
    cmp rcx, INVALID_HANDLE_VALUE
    je discard_file
    call CloseHandle
discard_file:
    lea rcx, gTempPath
    call DeleteFileW
    xor ecx, ecx
exit_process:
    call ExitWithCode
start ENDP

; EDLIN.ASM: DOS exit paths (AH=EXIT, INT 21h), with console state restored.
ExitWithCode PROC
    mov gExitCode, ecx
    sub rsp, 28h
    call RestoreConsoleInput
    mov rcx, gFileHandle
    cmp rcx, INVALID_HANDLE_VALUE
    je ewc_close_merge
    call CloseHandle
    mov gFileHandle, INVALID_HANDLE_VALUE
ewc_close_merge:
    mov rcx, gMergeHandle
    cmp rcx, INVALID_HANDLE_VALUE
    je ewc_free_buffer
    call CloseHandle
    mov gMergeHandle, INVALID_HANDLE_VALUE
ewc_free_buffer:
    mov r8, gStart
    test r8, r8
    jz ewc_no_buffer
    mov rcx, gHeap
    xor edx, edx
    call HeapFree
    mov gStart, 0
ewc_no_buffer:
    mov ecx, gExitCode
    call ExitProcess
    add rsp, 28h
    ret
ExitWithCode ENDP

; EDLIN.ASM: ABORTCOM/ABORTINS install INT 23h around commands and insert.
; Win32 processed input supplies Ctrl-C; save the prior console mode here.
EnableCtrlCInput PROC
    sub rsp, 28h
    mov rcx, gInHandle
    lea rdx, gConsoleMode
    call GetConsoleMode
    test eax, eax
    jz eci_done
    mov eax, gConsoleMode
    and eax, NOT (ENABLE_PROCESSED_INPUT OR ENABLE_LINE_INPUT OR ENABLE_ECHO_INPUT)
    mov edx, eax
    mov rcx, gInHandle
    call SetConsoleMode
    test eax, eax
    jz eci_done
    mov gConsoleModeSet, 1
eci_done:
    add rsp, 28h
    ret
EnableCtrlCInput ENDP

; EDLCMD1.ASM: EDLIN_DISP_GET/EDLIN_DISP_COUNT read video dimensions in DOS.
; The Windows console window supplies the visible row count instead.
InitDisplaySize PROC
    sub rsp, 28h
    mov gDisplayRows, 25
    mov gListSpan, 21
    mov gPageSpan, 22
    mov gListBack, 11
    mov rcx, gOutHandle
    lea rdx, gConsoleInfo
    call GetConsoleScreenBufferInfo
    test eax, eax
    jz ids_done
    movzx eax, word ptr [gConsoleInfo+16]
    movzx ecx, word ptr [gConsoleInfo+12]
    sub eax, ecx
    inc eax
    cmp eax, 5
    jb ids_done
    mov gDisplayRows, rax
    mov rdx, rax
    sub rdx, 4
    mov gListSpan, rdx
    mov rdx, rax
    sub rdx, 3
    mov gPageSpan, rdx
    shr rdx, 1
    mov gListBack, rdx
ids_done:
    add rsp, 28h
    ret
InitDisplaySize ENDP

; EDLIN.ASM: END_INS restores command-level abort behavior.
; Win32 has no per-process INT 23h vector; restore the prior console mode.
RestoreConsoleInput PROC
    sub rsp, 28h
    cmp gConsoleModeSet, 0
    je rci_done
    mov rcx, gInHandle
    mov edx, gConsoleMode
    call SetConsoleMode
    mov gConsoleModeSet, 0
rci_done:
    add rsp, 28h
    ret
RestoreConsoleInput ENDP

; EDLPARSE.ASM: val_sw recognizes the source's optional /B switch.
; CommandLineToArgvW supplies native Windows argument boundaries.
val_sw PROC
    sub rsp, 28h
    xor eax, eax
    test rcx, rcx
    jz ibs_done
    mov ax, word ptr [rcx]
    cmp ax, 002Fh
    jne ibs_done
    mov ax, word ptr [rcx+2]
    cmp ax, 0042h
    je ibs_b
    cmp ax, 0062h
    jne ibs_done
ibs_b:
    cmp word ptr [rcx+4], 0
    jne ibs_done
    mov eax, 1
ibs_done:
    add rsp, 28h
    ret
val_sw ENDP

; EDLIN.ASM: NOTBAK + EXT_OPEN1 open the input file for read/write access.
; CreateFileW requests read access; the read-only attribute is checked
; separately, following the DOS chmod check after access denied.
CreateInputFile PROC
    push rsi
    push rdi
    sub rsp, 38h
    lea rcx, gPath
    mov edx, GENERIC_READ
    mov r8d, FILE_SHARE_READ
    xor r9d, r9d
    mov qword ptr [rsp+20h], OPEN_EXISTING
    mov qword ptr [rsp+28h], FILE_ATTRIBUTE_NORMAL
    mov qword ptr [rsp+30h], 0
    call CreateFileW
    cmp rax, INVALID_HANDLE_VALUE
    jne cif_ret
    call GetLastError
    mov gLastError, eax
    mov rax, INVALID_HANDLE_VALUE
cif_ret:
    add rsp, 38h
    pop rdi
    pop rsi
    ret
CreateInputFile ENDP

; EDLIN.ASM: MAKFIL + EXT_OPEN2 create the sibling .$$$ scratch file.
CreateTempFile PROC
    push rsi
    push rdi
    sub rsp, 38h
    lea rcx, gTempPath
    mov edx, GENERIC_WRITE
    xor r8d, r8d
    xor r9d, r9d
    mov qword ptr [rsp+20h], CREATE_ALWAYS
    mov qword ptr [rsp+28h], FILE_ATTRIBUTE_NORMAL
    mov qword ptr [rsp+30h], 0
    call CreateFileW
    cmp rax, INVALID_HANDLE_VALUE
    jne ctf_ret
ctf_ret:
    add rsp, 38h
    pop rdi
    pop rsi
    ret
CreateTempFile ENDP

; Windows-only long-name adaptation for EDLIN.ASM PATH_NAME / EXT_OPEN1.
; GetFullPathNameW supplies a normalized UTF-16 path instead of DOS's
; 128-byte filespec; long and UNC names receive Win32 extended prefixes.
build_fs PROC
    push rsi
    push rdi
    sub rsp, 28h
    mov rcx, gNormInput
    mov edx, MAX_PATH_CHARS
    mov r8, gNormFull
    xor r9d, r9d
    call GetFullPathNameW
    test rax, rax
    jz mep_fail
    cmp rax, MAX_PATH_CHARS-16
    jae mep_fail
    mov gNormLength, rax
    mov rsi, gNormFull
    mov rdi, gNormOutput
    cmp word ptr [rsi], 005Ch
    jne mep_drive
    cmp word ptr [rsi+2], 005Ch
    jne mep_drive
    cmp word ptr [rsi+4], 003Fh
    jne mep_unc
    cmp word ptr [rsi+6], 005Ch
    jne mep_unc
    mov rcx, gNormLength
    inc rcx
    rep movsw
    jmp mep_ok
mep_unc:
    mov ax, 005Ch
    stosw
    stosw
    mov ax, 003Fh
    stosw
    mov ax, 005Ch
    stosw
    mov ax, 0055h
    stosw
    mov ax, 004Eh
    stosw
    mov ax, 0043h
    stosw
    mov ax, 005Ch
    stosw
    add rsi, 4
    mov rcx, gNormLength
    sub rcx, 2
    inc rcx
    rep movsw
    jmp mep_ok
mep_drive:
    mov ax, 005Ch
    stosw
    stosw
    mov ax, 003Fh
    stosw
    mov ax, 005Ch
    stosw
    mov rcx, gNormLength
    inc rcx
    rep movsw
mep_ok:
    mov eax, 1
    jmp mep_ret
mep_fail:
    xor eax, eax
mep_ret:
    add rsp, 28h
    pop rdi
    pop rsi
    ret
build_fs ENDP

; EDLIN.ASM: MakeBak builds TEMP_PATH with the original extension replaced by
; .BAK and .$$$. These names remain beside the target in this port.
BuildSiblingPaths PROC
    push rsi
    push rdi
    sub rsp, 28h
    lea rcx, gPath
    call lstrlenW
    mov gPathLength, rax
    cmp rax, MAX_PATH_CHARS-8
    jae bsp_fail
    mov gLastSep, 0
    mov gDotIndex, -1
    xor r8d, r8d
    lea rsi, gPath
bsp_scan:
    mov ax, word ptr [rsi]
    test ax, ax
    jz bsp_scanned
    cmp ax, 005Ch
    je bsp_sep
    cmp ax, 002Fh
    jne bsp_dot
bsp_sep:
    mov gLastSep, r8
    mov gDotIndex, -1
    jmp bsp_next
bsp_dot:
    cmp ax, 002Eh
    jne bsp_next
    mov gDotIndex, r8
bsp_next:
    add rsi, 2
    inc r8
    jmp bsp_scan
bsp_scanned:
    mov rax, gDotIndex
    test rax, rax
    js bsp_noext
    cmp rax, gLastSep
    jbe bsp_noext
    mov gStemLength, rax
    mov r10, gPathLength
    sub r10, rax
    cmp r10, 4
    jne bsp_extension_ok
    lea rsi, gPath
    lea rsi, [rsi+rax*2]
    mov ax, word ptr [rsi+2]
    and ax, 0FFDFh
    cmp ax, 'B'
    jne bsp_extension_ok
    mov ax, word ptr [rsi+4]
    and ax, 0FFDFh
    cmp ax, 'A'
    jne bsp_extension_ok
    mov ax, word ptr [rsi+6]
    and ax, 0FFDFh
    cmp ax, 'K'
    je bsp_fail
bsp_extension_ok:
    jmp bsp_build
bsp_noext:
    mov rax, gPathLength
    mov gStemLength, rax
bsp_build:
    lea rsi, gPath
    lea rdi, gTempPath
    mov rcx, gStemLength
    rep movsw
    mov rsi, offset suffixTemp
    mov rcx, 4
    rep movsw
    lea rsi, gPath
    lea rdi, gBackupPath
    mov rcx, gStemLength
    rep movsw
    mov rsi, offset suffixBackup
    mov rcx, 4
    rep movsw
    mov eax, 1
    jmp bsp_ret
bsp_fail:
    xor eax, eax
bsp_ret:
    add rsp, 28h
    pop rdi
    pop rsi
    ret
BuildSiblingPaths ENDP

lstrlenW PROC
    push rsi
    push rdi
    sub rsp, 28h
    mov rsi, rcx
    xor eax, eax
llw_loop:
    cmp word ptr [rsi+rax*2], 0
    je llw_done
    inc rax
    jmp llw_loop
llw_done:
    add rsp, 28h
    pop rdi
    pop rsi
    ret
lstrlenW ENDP

; EDLPARSE.ASM: parser_command requires one filespec and accepts at most one
; /B switch. CommandLineToArgvW replaces SYSPARSE's command-tail control
; blocks while keeping that argument contract explicit. SYSPARSE accepts its
; optional switch independently of the filespec's position, so scan both.
PARSER_COMMAND PROC
    push rsi
    sub rsp, 30h
    call GetCommandLineW
    mov rcx, rax
    lea rdx, gArgc
    call CommandLineToArgvW
    test rax, rax
    jz pc_fail
    mov gArgv, rax
    mov rsi, gArgv
    mov gPathArg, 0
    mov gBinaryMode, 0
    mov r10d, gArgc
    cmp r10d, 2
    jb pc_fail
    add rsi, 8
    sub r10d, 1
pc_next_arg:
    test r10d, r10d
    jz pc_args_done
    mov rcx, qword ptr [rsi]
    mov gTempValue, rcx
    call val_sw
    cmp eax, 1
    jne pc_filespec
    cmp gBinaryMode, 0
    jne pc_fail
    mov gBinaryMode, 1
    jmp pc_advance
pc_filespec:
    cmp gPathArg, 0
    jne pc_fail
    mov rax, gTempValue
    mov gPathArg, rax
pc_advance:
    add rsi, 8
    dec r10d
    jmp pc_next_arg
pc_args_done:
    cmp gPathArg, 0
    je pc_fail
pc_ok:
    mov eax, 1
    jmp pc_ret
pc_fail:
    xor eax, eax
pc_ret:
    add rsp, 30h
    pop rsi
    ret
PARSER_COMMAND ENDP

include edlin_core.inc

END
