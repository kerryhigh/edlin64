; Translation notes: START, ENDTXT, LAST, POINTER and CURRENT retain the DOS
; contiguous text-buffer model. HeapAlloc supplies one fixed 64-KiB region;
; LAST enforces the original bound and memory moves remain REP MOVSB scans.
; EDLIN.ASM: MEMERR and the DOS LAST boundary.
; DOS owns the remaining DG segment up to LAST. The x64 adapter allocates one
; contiguous 64-KiB region with HeapAlloc, then checks the same fixed boundary.
EnsureBufferCapacity PROC
    sub rsp, 28h
    mov rax, gStart
    test rax, rax
    jnz ebc_existing

    mov rcx, gHeap
    xor edx, edx
    mov r8d, 10000h
    call HeapAlloc
    test rax, rax
    jz ebc_fail
    mov gStart, rax
    mov gBufferCapacity, 10000h
    mov gOneFourth, 4000h
    mov gEndText, rax
    mov gPointer, rax
    lea r10, [rax+0FFFFh]
    mov gLast, r10
    lea r10, [rax+0C000h]
    mov gThreeFourth, r10
    mov byte ptr [rax], 1Ah
    mov eax, 1
    jmp ebc_ret

ebc_existing:
    mov rax, gEndText
    sub rax, gStart
    add rax, rcx
    jc ebc_fail
    inc rax
    jc ebc_fail
    cmp rax, gBufferCapacity
    ja ebc_fail
    mov eax, 1
    jmp ebc_ret
ebc_fail:
    xor eax, eax
ebc_ret:
    add rsp, 28h
    ret
EnsureBufferCapacity ENDP

; EDLCMD2.ASM: FINDLIN.
; Inputs: BX/RBX is the requested 1-based line; zero means last line plus one.
; Outputs: DX/gFoundLine is the reached line, DI/gFoundPtr its starting byte.
; The original returns ZF for an exact numbered match; this port returns EAX=1
; for a match or the zero/EOF special case and EAX=0 when a numbered line is
; beyond EOF. The source's forward-from-POINTER and backward-from-START paths
; and LF scan order are retained.
FINDLIN PROC
    push rsi
    push rdi
    sub rsp, 28h
    mov gRequestedLine, rbx
    mov gFoundPtr, 0
    mov gFoundLine, 0
    mov rdx, gCurrent
    mov rsi, gPointer
    cmp rbx, rdx
    je fl_found
    ja fl_scan_current
    mov rsi, gStart
    mov rdx, 1
    jmp fl_scan
FINDIT:
fl_scan_current:
    ; Start at POINTER when moving forward, matching FINDIT's fast scan path.
fl_scan:
    cmp rbx, 0
    je fl_to_end
    cmp rbx, rdx
    je fl_found
SCANLN:
fl_next:
    mov rax, gEndText
    cmp rsi, rax
    jae fl_not_found
    mov rdi, rsi
    mov rcx, rax
    sub rcx, rsi
    mov al, 0Ah
    cld
FINLIN:
    repne scasb
    jnz fl_not_found
    inc rdx
    mov rsi, rdi
    cmp rbx, 0
    je fl_next
    cmp rbx, rdx
    je fl_found
    jmp fl_next
fl_to_end:
    jmp fl_next
fl_found:
    mov gFoundPtr, rsi
    mov gFoundLine, rdx
    mov eax, 1
    jmp fl_ret
fl_not_found:
    cmp rbx, 0
    jne fl_fail
    mov rax, gEndText
    mov gFoundPtr, rax
    mov gFoundLine, rdx
    mov eax, 1
    jmp fl_ret
fl_fail:
    ; FINDLIN leaves DI at ENDTXT and DX at the last reached line when BX is
    ; beyond EOF. Several original callers intentionally use that result.
    mov rax, gEndText
    mov gFoundPtr, rax
    mov gFoundLine, rdx
    xor eax, eax
RET4:
fl_ret:
    add rsp, 28h
    pop rdi
    pop rsi
    ret
FINDLIN ENDP

; EDLIN.ASM: GETNUM's # case and LASTLIN calculations use FINDLIN with BX=0.
; DX is then the last line plus one, so COUNTLINES subtracts one just as the
; source callers do after the EOF/last-line search.
COUNTLINES PROC
    push rbx
    sub rsp, 20h
    xor ebx, ebx
    call FINDLIN
    mov rax, gFoundLine
    test rax, rax
    jz cln_zero
    dec rax
cln_zero:
    mov gLineCount, rax
    mov gLastLine, rax
    add rsp, 20h
    pop rbx
    ret
COUNTLINES ENDP

; EDLIN.ASM: MOVEFILE opens a hole by moving the tail and its ^Z sentinel
; backward. The source inputs are BX=line, DI=gap start, and DX=LAST; RSI,
; RDI, and RCX retain SI, DI, and CX as the REP MOVSB source/destination/count.
; On return POINTER is the gap start and ENDTXT is one byte before the moved
; tail, matching the source's BP value. LAST remains the fixed buffer bound.
MOVEFILE PROC
    push rbp
    push rsi
    push rdi
    sub rsp, 20h
    mov gGapStart, rdi
    mov gInsertCursor, rdi
    mov gInsertIndex, rbx
    mov rsi, gEndText
    mov rcx, rsi
    sub rcx, rdi
    inc rcx
    mov rdi, rdx
    std
    rep movsb
    xchg rsi, rdi
    cld
    inc rdi
    mov rbp, rsi
SETPTS:
    mov gPointer, rdi
    mov gCurrent, rbx
    mov gEndText, rbp
    lea rax, [rbp+1]
    mov gGapTailStart, rax
    mov gGapEnd, rbp
    mov gGapOpen, 1
    mov eax, 1
    add rsp, 20h
    pop rdi
    pop rsi
    pop rbp
    ret
MOVEFILE ENDP

; EDLCMD1.ASM: DELETE's original close-the-gap operation. gLineStart is the
; destination; gLineEnd is the first byte after the deleted range.
DELETE_RANGE PROC
    push rsi
    push rdi
    sub rsp, 28h
    mov rsi, gLineEnd
    mov rdi, gLineStart
    mov rcx, gEndText
    sub rcx, rsi
    inc rcx
    cld
    rep movsb
    lea rax, [rdi-1]
    mov gEndText, rax
    mov byte ptr [rax], 1Ah
    mov rax, gPointer
    cmp rax, gLineEnd
    jb dr_ptr_inside
    mov rax, gPointer
    mov rcx, gLineEnd
    sub rcx, gLineStart
    sub rax, rcx
    mov gPointer, rax
    jmp dr_done
dr_ptr_inside:
    mov rax, gPointer
    cmp rax, gLineStart
    jb dr_done
    mov rax, gLineStart
    mov gPointer, rax
dr_done:
    call COUNTLINES
    mov eax, 1
    add rsp, 28h
    pop rdi
    pop rsi
    ret
DELETE_RANGE ENDP

; EDLCMD2.ASM: SCANEOF scans a DOS text read for ^Z with REPNE SCASB. In /B
; mode every input byte is data; physical-end handling remains in LOADBUF.
SCANEOF PROC
    push rdi
    sub rsp, 28h
    mov gReadCount, rdx
    mov gEOFReached, 0
    cmp gBinaryMode, 0
    jne se_done
    mov rdi, rcx
    mov r10, rcx
    mov rcx, rdx
    mov al, 1Ah
    cld
    repne scasb
    jnz se_done
    mov rax, rdi
    sub rax, r10
    dec rax
    mov gReadCount, rax
    mov gEOFReached, 1
    mov gHasEOFMarker, 1
se_done:
    mov eax, 1
    add rsp, 28h
    pop rdi
    ret
SCANEOF ENDP

; EDLCMD1.ASM: LOADFILE is the narrow ReadFile adaptation for APPEND. DOS
; READ filled a range at ENDTXT; this routine stages one block and SCANEOF
; applies the original text-mode ^Z rule. Unconsumed staged bytes stand for
; the DOS LSEEK rewind after SCANLN.
LOADFILE PROC
    sub rsp, 28h
    mov rcx, gFileHandle
    cmp rcx, INVALID_HANDLE_VALUE
    je lb_physical_eof
    lea rdx, gReadBuf
    mov r8d, 8192
    lea r9, gBytesRead
    mov qword ptr [rsp+20h], 0
    call ReadFile
    test eax, eax
    jz lb_read_error
    mov eax, gBytesRead
    test eax, eax
    jz lb_physical_eof
    mov eax, gBytesRead
    mov gReadBufferRawLen, rax
    lea rcx, gReadBuf
    mov edx, gBytesRead
    call SCANEOF
    mov rax, gReadCount
    mov gReadBufferLen, rax
    mov gReadBufferPos, 0
    mov rax, gEOFReached
    mov gSourceEOFPending, rax
    mov eax, 1
    jmp lb_ret
lb_physical_eof:
    mov gReadBufferPos, 0
    mov gReadBufferLen, 0
    mov gReadBufferRawLen, 0
    mov gSourceEOFPending, 1
    xor eax, eax
    jmp lb_ret
lb_read_error:
    mov gError, 1
    mov eax, -1
lb_ret:
    add rsp, 28h
    ret
LOADFILE ENDP

; EDLIN.ASM: FILLBUF refills as much of the current contiguous buffer as
; possible during ENDED. Startup separately calls APPEND with PARAM1=0, as
; the DOS source does, to leave its editing reserve.
FILLBUF PROC
    sub rsp, 28h
    mov gParam1, -1
    mov gParamCt, 1
    call APPEND
    mov gParam1, 0
    add rsp, 28h
    ret
FILLBUF ENDP

; EDLCMD2.ASM: LOADBUF copies the line at POINTER into the fixed-size edit
; work area while returning the full original line length. Long source lines
; remain intact in START; only this compatibility work area is capped.
LOADBUF PROC
    push rsi
    push rdi
    sub rsp, 28h
    mov rsi, gPointer
    mov gLineStart, rsi
    mov rdi, offset gLineBuf
    cld
    xor edx, edx
    xor r8d, r8d
lb_line_loop:
    cmp rsi, gEndText
    jae lb_line_done
    mov al, byte ptr [rsi]
    cmp al, 0Dh
    je lb_line_done
    cmp al, 0Ah
    je lb_line_done
    cmp r8d, 255
    jae lb_line_skip_store
    stosb
    inc r8d
lb_line_skip_store:
    inc rsi
    inc rdx
    jmp lb_line_loop
lb_line_done:
    mov byte ptr [rdi], 0
    mov gLineEnd, rsi
    mov gLineLen, rdx
    add rsp, 28h
    pop rdi
    pop rsi
    ret
LOADBUF ENDP

; EDLCMD2.ASM: UNQUOTE compacts quoted control sequences in an edit line.
; The quote byte is removed and the following @ through _ byte is reduced
; modulo 20h, preserving the DOS MAKE_CNTRL convention.
UNQUOTE PROC
unquote:
    push rsi
    push rdi
    push rbx
    sub rsp, 20h
    mov rdi, rsi
    mov rbx, gCmdLen
    xor r8d, r8d
unq_loop:
    test rbx, rbx
    jz unq_done
    mov al, byte ptr [rsi]
    inc rsi
    dec rbx
    cmp al, QUOTE_CHAR
    jne unq_store
    test rbx, rbx
    jz unq_done
    mov al, byte ptr [rsi]
    inc rsi
    dec rbx
    call MAKE_CNTRL
unq_store:
    stosb
    inc r8
    jmp unq_loop
unq_done:
    mov gCmdLen, r8
    mov byte ptr [rdi], 0
    add rsp, 20h
    pop rbx
    pop rdi
    pop rsi
    ret
UNQUOTE ENDP

; EDLCMD2.ASM: MAKE_CNTRL maps '@'..'_' to control codes 00h..1Fh.
MAKE_CNTRL PROC
make_cntrl:
    cmp al, '@'
    jb mc_ret
    cmp al, '_'
    ja mc_ret
    and al, 1Fh
mc_ret:
    ret
MAKE_CNTRL ENDP

; EDLCMD2.ASM: MAKE_CAPS uppercases the ASCII range used by VAL_YN.
MAKE_CAPS PROC
    cmp al, 'a'
    jb mcaps_ret
    cmp al, 'z'
    ja mcaps_ret
    sub al, 20h
mcaps_ret:
    ret
MAKE_CAPS ENDP

; EDLCMD2.ASM: GETTEXT copies a ^Z/CR-terminated string while interpreting
; quote-control pairs. RCX is the source, RDX the destination; the returned
; length is in RAX and gTextNextPtr corresponds to the original SI result.
GETTEXT PROC
    push rbx
    push rsi
    push rdi
    sub rsp, 20h
    mov rsi, rcx
    mov rdi, rdx
    xor ebx, ebx
    mov gTextTerminator, 0
gt_loop:
    mov al, byte ptr [rsi]
    test al, al
    jz gt_nul
    cmp al, 0Dh
    je gt_cr
    cmp al, 1Ah
    je gt_eof
    inc rsi
    cmp al, QUOTE_CHAR
    jne gt_store
    mov al, byte ptr [rsi]
    test al, al
    jz gt_nul
    inc rsi
    call MAKE_CNTRL
gt_store:
    cmp al, 0Dh
    je gt_cr
    cmp rbx, MAX_LINE_LENGTH
    jae gt_long
    stosb
    inc rbx
    jmp gt_loop
gt_nul:
    mov gTextTerminator, 0
    jmp gt_done
gt_cr:
    mov gTextTerminator, 0Dh
    inc rsi
    jmp gt_done
gt_eof:
    mov gTextTerminator, 1Ah
    inc rsi
    jmp gt_done
gt_long:
    mov eax, -1
    jmp gt_ret
gt_done:
    mov byte ptr [rdi], 0
    mov gTextLen, rbx
    mov gTextNextPtr, rsi
    mov rax, rbx
gt_ret:
    add rsp, 20h
    pop rdi
    pop rsi
    pop rbx
    ret
GETTEXT ENDP

; EDLCMD2.ASM: console input wrapper replacing DOS function 0Ah. Processed
; Ctrl+C is disabled by EnableCtrlCInput, so 03h reaches this parser as data.
GET_INPUT_BYTE PROC
    push rsi
    push rdi
    sub rsp, 28h
    mov rax, gInputPos
    cmp rax, gInputLen
    jb gib_have
    mov rcx, gInHandle
    lea rdx, gInputBuf
    mov r8d, 4096
    lea r9, gBytesRead
    mov qword ptr [rsp+20h], 0
    call ReadFile
    test eax, eax
    jz gib_eof
    mov eax, gBytesRead
    test eax, eax
    jz gib_eof
    mov gInputPos, 0
    mov gInputLen, rax
gib_have:
    mov rax, gInputPos
    lea rsi, gInputBuf
    mov al, byte ptr [rsi+rax]
    mov gInByte, al
    inc gInputPos
    mov eax, 1
    jmp gib_ret
gib_eof:
    xor eax, eax
gib_ret:
    add rsp, 28h
    pop rdi
    pop rsi
    ret
GET_INPUT_BYTE ENDP

ReadLine PROC
    push rsi
    push rdi
    sub rsp, 28h
    mov gCmdLen, 0
    mov gCtrlC, 0
rl_loop:
    call GET_INPUT_BYTE
    test eax, eax
    jz rl_eof
    mov al, gInByte
    mov gInputByte, al
    cmp gSkipLineFeed, 0
    je rl_check
    mov gSkipLineFeed, 0
    cmp al, 0Ah
    je rl_loop
rl_check:
    cmp al, 0Dh
    je rl_cr
    cmp al, 0Ah
    je rl_lf
    cmp al, 03h
    je rl_ctrl_c
    cmp al, 08h
    jne rl_append
    cmp gCmdLen, 0
    je rl_loop
    dec gCmdLen
    cmp gConsoleModeSet, 0
    je rl_loop
    lea rcx, msgErase
    mov edx, msgEraseLen
    call SEND
    jmp rl_loop
rl_append:
    mov rax, gCmdLen
    cmp rax, gLineInputMax
    jae rl_loop
    mov rsi, gLineInputPtr
    mov cl, gInputByte
    mov byte ptr [rsi+rax], cl
    inc gCmdLen
    cmp gConsoleModeSet, 0
    je rl_loop
    lea rcx, gInputByte
    mov edx, 1
    call SEND
    jmp rl_loop
rl_cr:
    mov gSkipLineFeed, 1
    cmp gConsoleModeSet, 0
    je rl_done
    lea rcx, msgCRLF
    mov edx, msgCRLFLen
    call SEND
    jmp rl_done
rl_lf:
    cmp gConsoleModeSet, 0
    je rl_done
    lea rcx, msgCRLF
    mov edx, msgCRLFLen
    call SEND
    jmp rl_done
rl_ctrl_c:
    mov gCtrlC, 1
    mov gCmdLen, 0
    cmp gConsoleModeSet, 0
    je rl_done
    lea rcx, msgCRLF
    mov edx, msgCRLFLen
    call SEND
    jmp rl_done
rl_eof:
    cmp gCmdLen, 0
    je rl_none
rl_done:
    mov rax, gCmdLen
    mov rsi, gLineInputPtr
    mov byte ptr [rsi+rax], 0
    mov eax, 1
    jmp rl_ret
rl_none:
    xor eax, eax
rl_ret:
    add rsp, 28h
    pop rdi
    pop rsi
    ret
ReadLine ENDP

SEND PROC
    sub rsp, 28h
    mov gEmitPtr, rcx
    mov gEmitLen, rdx
    test rdx, rdx
    jz send_done
    mov rcx, gOutHandle
    mov rdx, gEmitPtr
    mov r8, gEmitLen
    lea r9, gBytesWritten
    mov qword ptr [rsp+20h], 0
    call WriteFile
send_done:
    add rsp, 28h
    ret
SEND ENDP

; EDLCMD2.ASM: SHOWNUM.
; Source input BX is the line number; the current line gets '*', other lines
; get a blank marker. This emits the source's decimal line-number field and
; punctuation while using RCX for the internal x64 argument.
SHOWNUM PROC
    push rsi
    push rdi
    sub rsp, 28h
    mov gTempLineCount, rcx
    lea rdi, gNumBuf+31
    mov byte ptr [rdi], 0
    mov rax, gTempLineCount
    test rax, rax
    jnz sn_digits
    dec rdi
    mov byte ptr [rdi], '0'
    jmp sn_prefix
sn_digits:
    mov r8d, 10
sn_divide:
    ; DIV RDX:RAX requires a fresh high half on every decimal digit. The
    ; source's 16-bit formatter resets DX for each pass before adding '0'.
    xor edx, edx
    div r8
    add dl, '0'
    dec rdi
    mov byte ptr [rdi], dl
    test rax, rax
    jnz sn_divide
sn_prefix:
STARLIN:
    mov rax, gTempLineCount
    cmp rax, gCurrent
    jne sn_not_current
    mov byte ptr [rdi-2], '*'
    mov byte ptr [rdi-1], ' '
    jmp sn_send
sn_not_current:
    mov byte ptr [rdi-2], ' '
    mov byte ptr [rdi-1], ' '
sn_send:
    mov byte ptr [gNumBuf+31], ':'
    mov byte ptr [gNumBuf+32], ' '
    lea rcx, [rdi-2]
    lea rdx, [gNumBuf+33]
    sub rdx, rcx
    call SEND
    add rsp, 28h
    pop rdi
    pop rsi
    ret
SHOWNUM ENDP

; EDLCMD2.ASM: DISPLAY/OUTLN.
; Source inputs BX/SI/DI are the first line, buffer pointer, and line count;
; this flat-pointer adapter receives the range in gDisplayStart/gDisplayEnd.
; Each line is prefixed by SHOWNUM, bytes are read through LF, control bytes
; become caret pairs, and the displayed work area remains capped at 254 bytes.
DISPLAY PROC
    push rbx
    push rsi
    push rdi
    sub rsp, 20h
    mov rbx, gDisplayStart
    test rbx, rbx
    jnz disp_find
    mov rbx, 1
disp_find:
    call FINDLIN
    test eax, eax
    jz disp_done
    mov rax, gFoundPtr
    mov gFoundPtr, rax
    mov rax, gDisplayStart
    test rax, rax
    jnz disp_set_line
    mov rax, 1
disp_set_line:
    mov gTempLineCount, rax
disp_line:
    mov rax, gTempLineCount
    cmp rax, gDisplayEnd
    ja disp_done
    mov rax, gFoundPtr
    cmp rax, gEndText
    jae disp_done
    mov rcx, gTempLineCount
    call SHOWNUM
    mov rsi, gFoundPtr
    lea rdi, gOutLineBuf
    xor r8d, r8d
disp_char:
    cmp rsi, gEndText
    jae disp_line_end
    mov al, byte ptr [rsi]
    inc rsi
    cmp al, 1Ah
    je disp_line_end
    cmp al, 0Ah
    je disp_store
    cmp al, 0Dh
    je disp_store
    cmp al, 09h
    je disp_store
    cmp al, ' '
    jae disp_store
    mov byte ptr [rdi], '^'
    inc rdi
    inc r8d
    cmp r8d, 254
    jae disp_truncated
    mov ah, al
    or ah, 40h
    mov al, ah
    jmp disp_store
disp_store:
    cmp r8d, 254
    jae disp_truncated
    mov byte ptr [rdi], al
    inc rdi
    inc r8d
    cmp al, 0Ah
    jne disp_char
    jmp disp_line_end
disp_truncated:
    ; Skip the rest of the logical line without changing the text buffer.
    cmp al, 0Ah
    je disp_line_end
    cmp rsi, gEndText
    jae disp_line_end
    mov al, byte ptr [rsi]
    inc rsi
    cmp al, 0Ah
    jne disp_truncated
disp_line_end:
    lea rax, gOutLineBuf
    cmp rdi, rax
    je disp_add_crlf
    cmp byte ptr [rdi-1], 0Ah
    je disp_emit
disp_add_crlf:
    mov byte ptr [rdi], 0Dh
    inc rdi
    mov byte ptr [rdi], 0Ah
    inc rdi
disp_emit:
    mov byte ptr [rdi], 0
    mov rax, gFoundPtr
    mov gFoundPtr, rsi
    mov rcx, offset gOutLineBuf
    mov rdx, rdi
    sub rdx, rcx
    call SEND
    inc gTempLineCount
    jmp disp_line
disp_done:
    add rsp, 20h
    pop rdi
    pop rsi
    pop rbx
    ret
DISPLAY ENDP

DISPONE PROC
    mov gDisplayStart, rbx
    mov gDisplayEnd, rbx
    call DISPLAY
    ret
DISPONE ENDP

WriteTempBytes PROC
    sub rsp, 28h
    mov gWritePtr, rcx
    mov gWriteLen, rdx
    test rdx, rdx
    jz wtb_ok
    mov rcx, gTempHandle
    mov rdx, gWritePtr
    mov r8, gWriteLen
    lea r9, gBytesWritten
    mov qword ptr [rsp+20h], 0
    call WriteFile
    test eax, eax
    jz wtb_fail
    mov eax, gBytesWritten
    cmp rax, gWriteLen
    jne wtb_fail
wtb_ok:
    mov eax, 1
    jmp wtb_ret
wtb_fail:
    xor eax, eax
wtb_ret:
    add rsp, 28h
    ret
WriteTempBytes ENDP

; EDLIN.ASM: SKIP1 skips the separators used between line arguments.
SKIP1 PROC
kill_bl:
    push rsi
    mov rsi, gParsePtr
ss_loop:
    mov al, byte ptr [rsi]
    cmp al, ' '
    je ss_advance
    cmp al, 09h
    jne ss_done
ss_advance:
    inc rsi
    jmp ss_loop
ss_done:
    mov gParsePtr, rsi
    pop rsi
    ret
SKIP1 ENDP

; EDLIN.ASM: GETNUM preserves the original decimal, ., #, +N, and -N forms.
; The 16-bit accumulator and DX>=6553 test intentionally retain DOS overflow
; behavior; RBX and RSI correspond to BX and SI in the source.
GETNUM PROC
    push rbx
    push rsi
    push rdi
    sub rsp, 20h
    mov rsi, gParsePtr
    xor edx, edx
    xor ecx, ecx
    mov al, byte ptr [rsi]
    cmp al, '.'
    je gn_current
    cmp al, '#'
    je gn_last
    cmp al, '+'
    je gn_forward
    cmp al, '-'
    je gn_backward
    mov r8d, 0
gn_digits:
    mov al, byte ptr [rsi]
    cmp al, '0'
    jb gn_number_end
    cmp al, '9'
    ja gn_number_end
    cmp dx, 6553
    jae gn_bad
    mov r8d, 1
    sub al, '0'
    mov bx, dx
    shl dx, 1
    shl dx, 1
    add dx, bx
    shl dx, 1
    cbw
    add dx, ax
    inc rsi
    jmp gn_digits
gn_number_end:
    test r8d, r8d
    jz gn_none
    test dx, dx
    jz gn_bad
    mov gParsePtr, rsi
    movzx eax, dx
    mov gParseValue, rax
    mov eax, 1
    jmp gn_ret
gn_current:
    cmp gFourth, 0
    jne gn_bad
    movzx eax, word ptr gCurrent
    mov gParseValue, rax
    inc rsi
    mov gParsePtr, rsi
    mov eax, 1
    jmp gn_ret
gn_last:
    cmp gFourth, 0
    jne gn_bad
    call COUNTLINES
    mov rax, gLastLine
    inc rax
    mov gParseValue, rax
    inc rsi
    mov gParsePtr, rsi
    mov eax, 1
    jmp gn_ret
gn_forward:
    cmp gFourth, 0
    jne gn_bad
    inc rsi
    mov gParsePtr, rsi
    call GETNUM
    test eax, eax
    jz gn_bad
    movzx edx, word ptr gCurrent
    add dx, word ptr gParseValue
    movzx eax, dx
    mov gParseValue, rax
    mov eax, 1
    jmp gn_ret
gn_backward:
    cmp gFourth, 0
    jne gn_bad
    inc rsi
    mov gParsePtr, rsi
    call GETNUM
    test eax, eax
    jz gn_bad
    movzx ebx, word ptr gCurrent
    sub bx, word ptr gParseValue
    ja gn_back_ok
    mov bx, 1
gn_back_ok:
    movzx eax, bx
    mov gParseValue, rax
    mov eax, 1
    jmp gn_ret
gn_none:
    mov gParsePtr, rsi
    xor eax, eax
    jmp gn_ret
gn_bad:
    mov gParseBad, 1
    xor eax, eax
gn_ret:
    add rsp, 20h
    pop rdi
    pop rsi
    pop rbx
    ret
GETNUM ENDP

; EDLIN.ASM: COMMAND/PARSE clear PARAM1..PARAM4, parse line numbers, query
; marker and command letter, then leave SI-equivalent RESTPTR on the tail.
PARSE PROC
    push rsi
    push rdi
    sub rsp, 28h
    mov gParam1, 0
    mov gParam2, 0
    mov gParam3, 0
    mov gParam4, 0
    mov gParamCt, 0
    mov gQuery, 0
    mov gFourth, 0
    mov gParseBad, 0
    mov rsi, gParsePtr
    test rsi, rsi
    jnz parse_start
    lea rsi, gCmdBuf
parse_start:
    mov gParsePtr, rsi
    call SKIP1
    mov rsi, gParsePtr
    cmp byte ptr [rsi], 0
    jne parse_args
    mov gCommand, 0Dh
    mov gRestPtr, rsi
    mov eax, 1
    jmp parse_ret
parse_args:
    mov gParsePtr, rsi
parse_arg_loop:
    call SKIP1
    mov rsi, gParsePtr
    mov al, byte ptr [rsi]
    cmp al, '.'
    je parse_number
    cmp al, '#'
    je parse_number
    cmp al, '+'
    je parse_number
    cmp al, '-'
    je parse_number
    cmp al, '0'
    jb parse_after_args
    cmp al, '9'
    ja parse_after_args
parse_number:
    mov rax, gParamCt
    cmp rax, 3
    ja parse_bad
    jb parse_getnum
    mov gFourth, 1
parse_getnum:
    call GETNUM
    cmp gParseBad, 0
    jne parse_bad
    test eax, eax
    jz parse_after_args
    mov rax, gParamCt
    cmp rax, 0
    jne parse_param2
    mov rdx, gParseValue
    mov gParam1, rdx
    jmp parse_param_done
parse_param2:
    cmp rax, 1
    jne parse_param3
    mov rdx, gParseValue
    mov gParam2, rdx
    jmp parse_param_done
parse_param3:
    cmp rax, 2
    jne parse_param4
    mov rdx, gParseValue
    mov gParam3, rdx
    jmp parse_param_done
parse_param4:
    mov rdx, gParseValue
    mov gParam4, rdx
parse_param_done:
    inc gParamCt
    mov rsi, gParsePtr
    cmp byte ptr [rsi], ','
    jne parse_after_args
    inc rsi
    mov gParsePtr, rsi
    jmp parse_arg_loop
parse_after_args:
    call SKIP1
    mov rsi, gParsePtr
    cmp byte ptr [rsi], '?'
    jne parse_command
    mov gQuery, 1
    inc rsi
    mov gParsePtr, rsi
    call SKIP1
    mov rsi, gParsePtr
parse_command:
    mov al, byte ptr [rsi]
    test al, al
    jnz parse_have_command
    mov al, 0Dh
    mov gRestPtr, rsi
    jmp parse_store_command
parse_have_command:
    cmp al, 'a'
    jb parse_store_command
    cmp al, 'z'
    ja parse_store_command
    sub al, 20h
parse_store_command:
    mov gCommand, al
    inc rsi
    mov gRestPtr, rsi
    mov eax, 1
    jmp parse_ret
parse_bad:
    xor eax, eax
parse_ret:
    add rsp, 28h
    pop rdi
    pop rsi
    ret
PARSE ENDP

; EDLIN.ASM: DISPATCH uses the original sequential COMTAB/TABLE relationship.
DISPATCH PROC
    push rsi
    push rdi
    sub rsp, 28h
    mov rax, gParam2
    test rax, rax
    jz dispatch_range_ok
    cmp rax, gParam1
    jb dispatch_bad
dispatch_range_ok:
    cmp gReadOnly, 0
    je dispatch_lookup
    mov al, gCommand
    cmp al, 'A'
    je dispatch_lookup
    cmp al, 'E'
    je dispatch_lookup
    cmp al, 'L'
    je dispatch_lookup
    cmp al, 'P'
    je dispatch_lookup
    cmp al, 'Q'
    je dispatch_lookup
    cmp al, 'S'
    je dispatch_lookup
    cmp al, 'W'
    je dispatch_lookup
    PRINTBUF msgReadOnly, lenReadOnly
    jmp dispatch_ret
dispatch_lookup:
    lea rdi, COMTAB
    mov al, gCommand
    mov ecx, 15
    cld
    repne scasb
    jnz dispatch_bad
    mov rax, rdi
    lea rdx, COMTAB
    sub rax, rdx
    dec rax
    mov gCommandIndex, rax
    lea rsi, COMTABLE
    call qword ptr [rsi+rax*8]
    jmp dispatch_ret
dispatch_bad:
    PRINTBUF msgBadCommand, lenBadCommand
dispatch_ret:
    add rsp, 28h
    pop rdi
    pop rsi
    ret
DISPATCH ENDP

; EDLCMD1.ASM: APPEND scans input into START until the requested line count,
; THREE4TH threshold, or LAST boundary. LOADFILE stages ReadFile blocks; any
; bytes read past a line boundary stay staged, which is equivalent to DOS's
; backward LSEEK without losing the contiguous-buffer scan and line rules.
APPEND PROC
    push rbx
    push rsi
    push rdi
    sub rsp, 30h
    cmp gParamCt, 1
    ja append_bad
AppendOK:
    mov gError, 0
    cmp gSourceEOF, 0
    jne append_no_more
    mov rax, gParam1
    cmp rax, -1
    je append_fill
    test rax, rax
    jg append_numbered

    ; A missing count reads through THREE4TH and completes that line.
    mov rax, gEndText
    cmp rax, gThreeFourth
    jae append_done
    mov gAppendMode, 1
    mov gAppendLineTarget, 0
    mov rax, gThreeFourth
    mov gAppendTarget, rax
    jmp append_setup

append_numbered:
PARMAPP:
    mov gAppendMode, 3
    mov gAppendLineTarget, rax
    mov rax, gLast
    sub rax, 2
    mov gAppendTarget, rax
    jmp append_setup

append_fill:
    mov gAppendMode, 2
    mov gAppendLineTarget, 0
    mov rax, gLast
    sub rax, 2
    mov gAppendTarget, rax

append_setup:
COUNTLN:
    mov gAppendLineCount, 0
    mov rax, gEndText
    mov gAppendLastLF, rax
append_next_byte:
    mov rax, gReadBufferPos
    cmp rax, gReadBufferLen
    jb append_have_byte
    cmp gSourceEOFPending, 0
    jne append_mark_eof
    call LOADFILE
    cmp eax, -1
    je append_read_error
    cmp eax, 0
    je append_mark_eof
    jmp append_next_byte

append_have_byte:
    lea rsi, gReadBuf
    mov rax, gReadBufferPos
    add rsi, rax
    mov rdi, rsi
    mov rcx, gReadBufferLen
    sub rcx, gReadBufferPos
    mov al, 0Ah
    cld
    repne scasb
    jnz append_copy_remainder
    mov rax, rdi
    sub rax, rsi
    mov gAppendCopyCount, rax
    mov gAppendFoundLF, 1
    jmp append_copy_line
append_copy_remainder:
    mov rax, gReadBufferLen
    sub rax, gReadBufferPos
    mov gAppendCopyCount, rax
    mov gAppendFoundLF, 0
append_copy_line:
    mov rdx, gEndText
    add rdx, gAppendCopyCount
    mov rcx, gLast
    sub rcx, 2
    cmp rdx, rcx
    ja append_full_boundary
    lea rsi, gReadBuf
    mov rax, gReadBufferPos
    add rsi, rax
    mov rdi, gEndText
    mov rcx, gAppendCopyCount
    cld
    rep movsb
    mov gEndText, rdi
    mov byte ptr [rdi], 1Ah
    mov rax, gReadBufferPos
    add rax, gAppendCopyCount
    mov gReadBufferPos, rax
    cmp gAppendFoundLF, 0
    je append_check_stop
    mov gAppendLastLF, rdi
    inc gAppendLineCount
    cmp gAppendMode, 3
    jne append_check_stop
    mov rax, gAppendLineCount
    cmp rax, gAppendLineTarget
    jae append_done

append_check_stop:
    mov rax, gEndText
    cmp rax, gAppendTarget
    jb append_next_byte
    cmp gAppendMode, 1
    jne append_full_boundary
    cmp byte ptr [rax-1], 0Ah
    je append_done
    jmp append_next_byte

append_full_boundary:
DoBackScan:
    mov rax, gEndText
    cmp rax, gAppendLastLF
    jne append_rewind_partial
    cmp gAppendMode, 2
    je append_done
    jmp append_memory
append_rewind_partial:
    ; The read-ahead block can extend beyond LAST. Rewind both its unread
    ; suffix and the unfinished line so the next APPEND resumes after LF.
    mov rax, gReadBufferRawLen
    sub rax, gReadBufferPos
    mov rdx, gEndText
    sub rdx, gAppendLastLF
    add rax, rdx
    test rax, rax
    jz append_memory
    neg rax
    mov gSeekDistance, rax
    mov rcx, gFileHandle
    cmp rcx, INVALID_HANDLE_VALUE
    je append_memory
    lea rdx, gSeekDistance
    mov r8d, 1
    xor r9d, r9d
    call SetFilePointerEx
    test eax, eax
    jz append_read_error
    mov gReadBufferPos, 0
    mov gReadBufferLen, 0
    mov gReadBufferRawLen, 0
    mov gSourceEOFPending, 0
    mov rax, gAppendLastLF
    mov gEndText, rax
    mov byte ptr [rax], 1Ah
    cmp gAppendMode, 2
    je append_done
    jmp append_memory

FULLN:
append_mark_eof:
    mov gSourceEOF, 1
    mov gSourceEOFPending, 0
    mov gHasEOFMarker, 1
    mov gReadBufferPos, 0
    mov gReadBufferLen, 0
    mov gReadBufferRawLen, 0
    mov rcx, gFileHandle
    cmp rcx, INVALID_HANDLE_VALUE
    je append_fix_last_line
    call CloseHandle
    mov gFileHandle, INVALID_HANDLE_VALUE
append_fix_last_line:
    mov rax, gEndText
    cmp gBinaryMode, 0
    je append_check_final_lf
    cmp rax, gStart
    jbe append_check_final_lf
    cmp byte ptr [rax-1], 1Ah
    jne append_check_final_lf
    dec rax
    mov gEndText, rax
    mov byte ptr [rax], 1Ah
append_check_final_lf:
    mov rax, gEndText
    cmp rax, gStart
    jbe append_eof_count
    cmp byte ptr [rax-1], 0Ah
    je append_eof_count
    lea rax, [rax+2]
    cmp rax, gLast
    ja append_memory
    mov ecx, 2
    call EnsureBufferCapacity
    test eax, eax
    jz append_memory
    mov rdi, gEndText
    mov byte ptr [rdi], 0Dh
    inc rdi
    mov byte ptr [rdi], 0Ah
    inc rdi
    mov gEndText, rdi
    mov byte ptr [rdi], 1Ah
FULLN1:
EOFCHK:
append_eof_count:
    cmp gAppendMode, 3
    jne append_done
    mov rax, gAppendLineCount
    cmp rax, gAppendLineTarget
    jae append_done
    cmp gEnding, 0
    jne append_done
    PRINTBUF msgNoMore, lenNoMore
    jmp append_done

append_read_error:
BAD_READ:
    mov gError, 1
    cmp gEnding, 0
    jne append_done
    PRINTBUF msgCannotRead, lenCannotRead
    jmp append_done
append_memory:
    mov gError, 1
    cmp gEnding, 0
    jne append_done
    PRINTBUF msgInsufficientMemory, lenInsufficientMemory
    jmp append_done
append_no_more:
NOMORE:
    cmp gEnding, 0
    jne append_done
    PRINTBUF msgNoMore, lenNoMore
    jmp append_done
append_bad:
    PRINTBUF msgBadCommand, lenBadCommand
append_done:
RET3:
    call COUNTLINES
    mov eax, 1
    add rsp, 30h
    pop rdi
    pop rsi
    pop rbx
    ret
APPEND ENDP

; EDLCMD1.ASM: LIST uses FINDLIN and DISPLAY; missing endpoints default to the
; preceding screenful and current display length, as in the source routine.
LIST PROC
    push rbx
    sub rsp, 30h
    cmp gParamCt, 2
    ja list_bad
    call COUNTLINES
    mov rax, gParam1
    test rax, rax
    jnz list_have_start
    mov rax, gCurrent
    cmp rax, gListBack
    ja list_subtract
    mov rax, 1
    jmp list_set_start
list_subtract:
    sub rax, gListBack
list_have_start:
    test rax, rax
    jnz list_set_start
list_set_start:
    mov gDisplayStart, rax
    mov rax, gParam2
    test rax, rax
    jnz list_have_end
    mov rax, gDisplayStart
    add rax, gListSpan
    jmp list_set_end
list_have_end:
list_set_end:
    cmp rax, gLineCount
    jbe list_end_ok
    mov rax, gLineCount
list_end_ok:
    mov gDisplayEnd, rax
    cmp rax, gDisplayStart
    jb list_bad
    call DISPLAY
    jmp list_ret
list_bad:
    PRINTBUF msgBadCommand, lenBadCommand
list_ret:
    add rsp, 30h
    pop rbx
    ret
LIST ENDP

; EDLCMD1.ASM: PAGER defaults to CURRENT+1 except at the first line.
PAGER PROC
    push rbx
    sub rsp, 30h
    cmp gParamCt, 2
    ja pager_bad
    call COUNTLINES
    mov rax, gParam1
    test rax, rax
    jnz pager_start
    mov rax, gCurrent
    cmp rax, 1
    je pager_start
    inc rax
pager_start:
    mov gDisplayStart, rax
    mov rcx, gParam2
    test rcx, rcx
    jnz pager_end
    mov rcx, rax
    add rcx, gPageSpan
pager_end:
    cmp rcx, gLineCount
    jbe pager_end_ok
    mov rcx, gLineCount
pager_end_ok:
    cmp rcx, rax
    jb pager_ret
    mov gDisplayEnd, rcx
    call DISPLAY
    mov rbx, gDisplayEnd
    call FINDLIN
    test eax, eax
    jz pager_ret
    mov rax, gFoundPtr
    mov gPointer, rax
    mov rax, gFoundLine
    mov gCurrent, rax
    jmp pager_ret
pager_bad:
    PRINTBUF msgBadCommand, lenBadCommand
pager_ret:
    add rsp, 30h
    pop rbx
    ret
PAGER ENDP

; EDLCMD1.ASM: NOCOM edits one line when the command is CR or ';'.
NOCOM PROC
    push rbx
    push rsi
    push rdi
    sub rsp, 30h
    cmp gParamCt, 1
    ja nocom_bad
    mov rbx, gParam1
    test rbx, rbx
    jnz nocom_find
    mov rbx, gCurrent
    inc rbx
nocom_find:
    call FINDLIN
    test eax, eax
    jz nocom_ret
    mov rax, gFoundLine
    mov gCurrent, rax
    mov rax, gFoundPtr
    mov gPointer, rax
    cmp rax, gEndText
    jae nocom_ret
    call LOADBUF
    mov rax, gLineLen
    mov gOldLen, rax
    mov gDisplayStart, rbx
    mov gDisplayEnd, rbx
    call DISPLAY
    lea rax, gEditBuf
    mov gLineInputPtr, rax
    mov gLineInputMax, 254
    call ReadLine
    test eax, eax
    jz nocom_ret
    cmp gCtrlC, 0
    jne nocom_ret
    test rax, rax
    lea rsi, gEditBuf
    cmp byte ptr [rsi], 1Ah
    je nocom_ret
    cmp gCmdLen, 0
    je nocom_ret
    call UNQUOTE
    mov rax, gCmdLen
    cmp rax, MAX_LINE_LENGTH
    ja nocom_long
    mov gNewLen, rax
    lea rax, gEditBuf
    mov gNewPtr, rax
    mov rcx, gNewLen
    mov rdx, gOldLen
    mov rsi, gNewPtr
    mov rdi, gLineStart
    call REPLACE
    cmp eax, 2
    je nocom_ret
    test eax, eax
    jz nocom_long
    mov gDirty, 1
    call COUNTLINES
    jmp nocom_ret
nocom_long:
    PRINTBUF msgLineTooLong, lenLineTooLong
    jmp nocom_ret
nocom_bad:
    PRINTBUF msgBadCommand, lenBadCommand
nocom_ret:
    add rsp, 30h
    pop rdi
    pop rsi
    pop rbx
    ret
NOCOM ENDP

; EDLCMD2.ASM: QUERY/VAL_YN semantics. Empty input (CR) means yes; Ctrl+C
; cancels the command and returns to the EDLIN prompt instead of exiting.
QUERY PROC
    push rsi
    push rdi
    sub rsp, 28h
query_again:
    mov rcx, gQuestionPtr
    mov rdx, gQuestionLen
    call SEND
    lea rax, gQueryBuf
    mov gLineInputPtr, rax
    mov gLineInputMax, 127
    call ReadLine
    test eax, eax
    jz query_no
    cmp gCtrlC, 0
    jne query_cancel
    cmp gCmdLen, 0
    je query_yes
    lea rsi, gQueryBuf
    mov al, byte ptr [rsi]
    call MAKE_CAPS
    cmp al, 'Y'
    je query_yes
    cmp al, 'N'
    je query_no
    PRINTBUF msgCRLF, msgCRLFLen
    jmp query_again
query_yes:
    mov eax, 1
    jmp query_ret
query_no:
    xor eax, eax
    jmp query_ret
query_cancel:
    mov eax, 2
query_ret:
    mov gQueryResult, al
    PRINTBUF msgCRLF, msgCRLFLen
    movzx eax, byte ptr gQueryResult
    add rsp, 28h
    pop rdi
    pop rsi
    ret
QUERY ENDP

; EDLCMD1.ASM: DELETE validates the line range then moves the following bytes
; down over it, retaining the ^Z byte at the new ENDTXT location.
DELETE PROC
    push rbx
    push rsi
    push rdi
    sub rsp, 30h
    cmp gParamCt, 2
    ja delete_bad
    call COUNTLINES
    mov rbx, gParam1
    test rbx, rbx
    jnz delete_first
    mov rbx, gCurrent
    mov gParam1, rbx
delete_first:
    mov rax, gParam2
    test rax, rax
    jnz delete_range
    mov rax, rbx
    mov gParam2, rax
delete_range:
    mov rbx, gParam1
    cmp rbx, gParam2
    ja delete_bad
    call FINDLIN
    test eax, eax
    jz delete_ret
    mov rax, gFoundPtr
    mov gLineStart, rax
    mov rax, gParam1
    mov gCurrent, rax
    mov rax, gLineStart
    mov gPointer, rax
    mov rbx, gParam2
    inc rbx
    call FINDLIN
    mov rax, gFoundPtr
    mov gLineEnd, rax
    call DELETE_RANGE
    mov gDirty, 1
    jmp delete_ret
delete_bad:
    PRINTBUF msgBadCommand, lenBadCommand
delete_ret:
    call COUNTLINES
    add rsp, 30h
    pop rdi
    pop rsi
    pop rbx
    ret
DELETE ENDP

; EDLCMD2.ASM: REPLACE.
; Inputs CX=new length, DX=old length, SI=new text, DI=old text. The source
; changes ENDTXT by CX-DX, includes the ^Z byte in the tail move, and uses the
; SI/DI comparison to choose forward or backward REP MOVSB. The fixed DOS LAST
; boundary is checked before expansion; no buffer relocation occurs.
REPLACE PROC
    push rsi
    push rdi
    sub rsp, 28h
    mov gNewLen, rcx
    mov gOldLen, rdx
    mov gNewPtr, rsi
    mov gLineStart, rdi
    mov rax, rdi
    add rax, rdx
    mov gLineEnd, rax
    cmp rcx, rdx
    jbe rp_move_tail
    mov rax, gEndText
    sub rax, gOldLen
    add rax, gNewLen
    jc rp_fail
    cmp rax, gLast
    jae rp_fail
    sub rcx, rdx
    call EnsureBufferCapacity
    test eax, eax
    jz rp_fail
    mov rdi, gLineStart
    mov rsi, gNewPtr
    mov rdx, gOldLen
    mov rcx, gNewLen
rp_move_tail:
    mov rax, gLineStart
    add rax, gOldLen
    mov rsi, rax
    mov rdi, gLineStart
    add rdi, gNewLen
    mov rax, gEndText
    sub rax, rsi
    mov rcx, rax
    cmp rsi, rdi
    ja rp_forward
    test rcx, rcx
    jz rp_tail_done
    add rsi, rcx
    dec rsi
    add rdi, rcx
    dec rdi
    inc rcx
    std
    rep movsb
    cld
    jmp rp_tail_done
rp_forward:
    test rcx, rcx
    jz rp_tail_done
    inc rcx
    cld
    rep movsb
rp_tail_done:
    mov rax, gEndText
    sub rax, gOldLen
    add rax, gNewLen
    mov gEndText, rax
    mov byte ptr [rax], 1Ah
    mov rdi, gLineStart
    mov rsi, gNewPtr
    mov rcx, gNewLen
    test rcx, rcx
    jz rp_ok
    cld
    rep movsb
rp_ok:
    mov eax, 1
    jmp rp_ret
rp_fail:
    PRINTBUF msgInsufficientMemory, lenInsufficientMemory
    mov eax, 2
rp_ret:
    cld
    add rsp, 28h
    pop rdi
    pop rsi
    ret
REPLACE ENDP

; Source-compatible register-translation wrappers for the COMTAB entries.
COPY PROC
    mov gMoveFlag, 0
    jmp BLKMOVE
COPY ENDP

MOVE PROC
    mov gMoveFlag, 1
    jmp BLKMOVE
MOVE ENDP

; EDLIN.ASM: BLKMOVE.
; Original algorithm: validate the line range; set PTR_1/PTR_2; calculate
; COPYSIZ; multiply by PARAM4 in 16-bit AX/DX and reject nonzero DX; verify
; LAST-ENDTXT has room; open the gap with SI/CX/DI and backward REP MOVSB;
; relocate PTR_1/PTR_2 only when PTR_3 is at or before PTR_1; repeat the
; forward REP MOVSB using BX and the original signed JG test; for MOVE, close
; the source range; then set CURRENT/POINTER to PARAM3. The pointers are flat
; 64-bit addresses, while CopyLen/CopySiz, MUL, BX decrement, and JG retain
; their original 16-bit sizes and flag-dependent behavior.
BLKMOVE PROC
    push rbx
    push rsi
    push rdi
    sub rsp, 30h
    cmp gMoveFlag, 0
    jne bm_move_args
    cmp gParamCt, 3
    jb bm_bad
    cmp gParamCt, 4
    ja bm_bad
    jmp bm_args_ok
bm_move_args:
    cmp gParamCt, 3
    jne bm_bad
bm_args_ok:
    call COUNTLINES
    mov rbx, gParam3
    test rbx, rbx
    jz bm_bad
    mov rbx, gParam1
    test rbx, rbx
    jnz bm_find_first
    mov rbx, gCurrent
    mov gParam1, rbx
bm_find_first:
NXTARG:
    cmp rbx, 1
    jb bm_bad
    call FINDLIN
    test eax, eax
    jz bm_bad
    mov rax, gFoundPtr
    mov gPtr1, rax
    mov rbx, gParam2
    test rbx, rbx
    jnz bm_find_after
    mov rbx, gCurrent
    mov gParam2, rbx
bm_find_after:
HAVARGS:
    cmp rbx, gParam1
    jb bm_bad
    mov rax, gLineCount
    inc rax
    cmp rbx, rax
    ja bm_bad
    inc rbx
    call FINDLIN
    ; The DOS source does not test FINDLIN here. If PARAM2 is # (last+1),
    ; this leaves PTR_2 at ENDTXT and the later copy includes the final text.
    mov rax, gFoundPtr
    mov gPtr2, rax
    mov rbx, gParam3
    mov rax, gLineCount
    inc rax
    cmp rbx, rax
    ja bm_bad
    cmp rbx, 1
    jb bm_bad
    cmp rbx, gParam1
    jbe bm_dest_valid
    cmp rbx, gParam2
    jbe bm_bad
bm_dest_valid:
NOERROR:
    mov rbx, gParam3
    call FINDLIN
    test eax, eax
    jz bm_bad
    mov rax, gFoundPtr
    mov gPtr3, rax
    mov rax, gPtr2
    sub rax, gPtr1
    mov cx, ax
    mov word ptr gCopyLen, cx
    test cx, cx
    jz bm_bad
    mov ax, word ptr gParam4
    or ax, ax
    jz bm_size_default
    mul word ptr gCopyLen
    or dx, dx
    jnz bm_memory
    mov word ptr gCopySize, ax
    jmp bm_size_ready
bm_size_default:
    mov ax, word ptr gCopyLen
    mov word ptr gCopySize, ax
SizeOK:
bm_size_ready:
HAV_ROOM:
    mov rax, gLast
    sub rax, gEndText
    mov cx, ax
    cmp cx, word ptr gCopySize
    jb bm_memory
    ; Source MOV SI,ENDTXT / MOV CX,SI / SUB CX,DI / INC CX / MOV DI,SI
    ; / ADD DI,COPYSIZ / MOV ENDTXT,DI / STD / REP MOVSB.
    mov rdi, gPtr3
    mov rsi, gEndText
    mov rcx, rsi
    sub rcx, rdi
    inc rcx
    mov rdi, rsi
    movzx rax, word ptr gCopySize
    add rdi, rax
    mov gEndText, rdi
    std
    rep movsb
    cld
    mov rax, gPtr3
    cmp rax, gPtr1
    ja bm_no_reloc
    movzx rcx, word ptr gCopySize
    mov rax, gPtr1
    add rax, rcx
    mov gPtr1, rax
    mov rax, gPtr2
    add rax, rcx
    mov gPtr2, rax
NoReloc:
bm_no_reloc:
    mov rdi, gPtr3
    mov bx, word ptr gParam4
CopyText:
bm_copy_loop:
    mov cx, word ptr gCopyLen
    mov rsi, gPtr1
    cld
    rep movsb
    sub bx, 1
    jg bm_copy_loop
CopyDone:
bm_copied:
    cmp gMoveFlag, 0
    je bm_set_current
    mov rax, gPtr1
    mov gLineStart, rax
    mov rax, gPtr2
    mov gLineEnd, rax
    call DELETE_RANGE
    mov rax, gParam3
    cmp rax, gParam1
    jbe bm_move_current
    mov rdx, gParam2
    sub rdx, gParam1
    inc rdx
    sub rax, rdx
bm_move_current:
    mov gParam3, rax
bm_set_current:
    mov rax, gStart
    mov gPointer, rax
    mov gCurrent, 1
    mov rbx, gParam3
    call FINDLIN
    test eax, eax
    jz bm_done
    mov rax, gFoundPtr
    mov gPointer, rax
    mov rax, gFoundLine
    mov gCurrent, rax
    mov gDirty, 1
bm_done:
    jmp bm_ret
bm_memory:
    PRINTBUF msgInsufficientMemory, lenInsufficientMemory
    jmp bm_ret
bm_bad:
    PRINTBUF msgBadCommand, lenBadCommand
bm_ret:
    add rsp, 30h
    pop rdi
    pop rsi
    pop rbx
    ret
BLKMOVE ENDP

; EDLIN.ASM: INSERT/INLP and END_INS. MOVEFILE moves the tail (including ^Z)
; to LAST once and leaves ENDTXT at BP, the byte before the shifted tail.
; Accepted lines fill the gap only while the post-LF cursor is <= BP, preserving
; the source's reserved byte; END_INS then moves the tail back over the gap.
; Ctrl+Z ends insertion; Ctrl+C returns to the command loop without exiting.
INSERT PROC
    push rbx
    push rsi
    push rdi
    sub rsp, 30h
    cmp gParamCt, 1
    ja ins_bad
    mov rbx, gParam1
    test rbx, rbx
    jnz ins_find
    mov rbx, gCurrent
ins_find:
OKIns:
; The DOS source labels this branch INS. INS is an x86 opcode in ML64,
; so retain the source name in this comment and use an assembler-safe label.
ins_source_label:
    call COUNTLINES
    mov rax, gLineCount
    inc rax
    cmp rbx, 1
    jb ins_bad
    cmp rbx, rax
    ja ins_bad
    call FINDLIN
    test eax, eax
    jz ins_bad
    mov rax, gFoundPtr
    mov gGapStart, rax
    mov gInsertIndex, rbx
    mov gInsertCount, 0
    mov gGapOpen, 0
    mov rax, gGapStart
    mov gInsertCursor, rax

    ; MOVEFILE uses the source's DX=LAST and DI=gap-start convention. It
    ; leaves ENDTXT at BP (one byte before the shifted tail) until END_INS.
    mov rdi, gGapStart
    mov rdx, gLast
    mov rbx, gInsertIndex
    call MOVEFILE
    test eax, eax
    jz ins_memory
    mov gMergeSize, 0
ins_loop:
INLP:
    mov rax, gInsertCursor
    mov gPointer, rax
    mov rax, gInsertIndex
    mov gCurrent, rax
    mov rcx, gInsertIndex
    call SHOWNUM
    PRINTBUF msgColon, msgColonLen
    PRINTBUF msgSpace, msgSpaceLen
    lea rax, gEditBuf
    mov gLineInputPtr, rax
    mov gLineInputMax, 254
    call ReadLine
    test eax, eax
    jz ins_end
    cmp gCtrlC, 0
    jne ins_end
    lea rsi, gEditBuf
    cmp byte ptr [rsi], 1Ah
    je ins_end
    call UNQUOTE
    mov rax, gCmdLen
    cmp rax, MAX_LINE_LENGTH
    ja ins_long
    add rax, 2
    mov rdx, gInsertCursor
    add rdx, rax
    cmp rdx, gGapEnd
    ja ins_memory
    mov rcx, gCmdLen
    lea rsi, gEditBuf
    mov rdi, gInsertCursor
    test rcx, rcx
    jz ins_crlf
    cld
    rep movsb
ins_crlf:
    mov byte ptr [rdi], 0Dh
    inc rdi
    mov byte ptr [rdi], 0Ah
    inc rdi
    mov gInsertCursor, rdi
MEMOK:
    inc gInsertCount
    inc gInsertIndex
    mov gDirty, 1
    jmp ins_loop
ins_long:
    PRINTBUF msgLineTooLong, lenLineTooLong
    jmp ins_loop
MEMERRJ1:
ins_memory:
    call END_INS
    PRINTBUF msgInsufficientMemory, lenInsufficientMemory
    jmp ins_done
ABORTINS:
ins_end:
    call END_INS
ins_done:
    cmp gInsertCount, 0
    je ins_set_current
ins_set_current:
    mov rax, gInsertCursor
    mov gPointer, rax
    mov rax, gInsertIndex
    mov gCurrent, rax
    jmp ins_epilogue
ENDINS:
END_INS:
    call CLOSEGAP
    ret
ins_epilogue:
    add rsp, 30h
    pop rdi
    pop rsi
    pop rbx
    ret
ins_bad:
    PRINTBUF msgBadCommand, lenBadCommand
    jmp ins_epilogue
INSERT ENDP

; EDLIN.ASM: END_INS moves the tail from BP+1 back to the insertion cursor.
; The shared flat-pointer version also serves MERGE's RESTORE path.
CLOSEGAP PROC
    push rsi
    push rdi
    sub rsp, 28h
    cmp gGapOpen, 0
    je cg_ret
    mov rsi, gGapTailStart
    mov rdi, gInsertCursor
    mov rcx, gLast
    sub rcx, rsi
    inc rcx
    cld
    rep movsb
    lea rax, [rdi-1]
    mov gEndText, rax
    mov byte ptr [rax], 1Ah
    mov gGapOpen, 0
cg_ret:
    add rsp, 28h
    pop rdi
    pop rsi
    ret
CLOSEGAP ENDP

; EDLCMD1.ASM: EWRITE and WRT. A numbered W writes that many complete lines;
; an unnumbered W writes through the first line boundary after the point that
; leaves one quarter of the allocated buffer available. Remaining bytes move
; back to START, including the ^Z sentinel.
EWRITE PROC
    cmp gParamCt, 1
    ja ew_bad
    jmp WRT
ew_bad:
    sub rsp, 28h
    PRINTBUF msgBadCommand, lenBadCommand
    add rsp, 28h
ew_ret:
    ret
EWRITE ENDP

WRT PROC
    push rbx
    sub rsp, 30h
    mov rbx, gParam1
    test rbx, rbx
    jnz wrt_lines
    mov rax, gEndText
    sub rax, gStart
    mov rdx, gOneFourth
    cmp rax, rdx
    jbe wrt_ret
    sub rax, rdx
    mov rsi, gStart
    add rsi, rax
wrt_partial_scan:
    cmp rsi, gEndText
    jae wrt_ret
    cmp byte ptr [rsi], 0Ah
    je wrt_partial_end
    inc rsi
    jmp wrt_partial_scan
wrt_partial_end:
    inc rsi
    mov gWriteEnd, rsi
    jmp WRTADD
wrt_all:
    mov rax, gEndText
    mov gWriteEnd, rax
    jmp WRTADD
wrt_lines:
    cmp rbx, -1
    je wrt_all
    cmp rbx, gLineCount
    ja wrt_bad
    test rbx, rbx
    jz wrt_ret
    inc rbx
    call FINDLIN
    test eax, eax
    jz wrt_bad
    mov rax, gFoundPtr
    mov gWriteEnd, rax
WRTADD:
wrt_write:
    mov rax, gWriteEnd
    sub rax, gStart
    test rax, rax
    jz wrt_ret
    cmp gDelFlag, 0
    jne wrt_backup_deleted
    call DELBAK
wrt_backup_deleted:
WRTADD1:
    mov rcx, gStart
    mov rdx, gWriteEnd
    sub rdx, rcx
    call WriteTempBytes
    test eax, eax
    jz wrt_error
    mov rax, gStart
    mov gLineStart, rax
    mov rax, gWriteEnd
    mov gLineEnd, rax
    call DELETE_RANGE
    mov rax, gStart
    mov gPointer, rax
    mov gCurrent, 1
    mov gDirty, 1
    jmp wrt_ret
WRTERR:
xERROR:
wrt_error:
    PRINTBUF msgWriteError, lenWriteError
    mov ecx, 1
    call ExitWithCode
wrt_bad:
    PRINTBUF msgBadCommand, lenBadCommand
wrt_ret:
    add rsp, 30h
    pop rbx
    ret
WRT ENDP

; EDLCMD2.ASM: DELBAK removes the prior backup on the first partial write.
DELBAK PROC
    sub rsp, 28h
    mov gDelFlag, 1
    lea rcx, gBackupPath
    call DeleteFileW
    add rsp, 28h
    ret
DELBAK ENDP

; EDLIN.ASM: ENDED flushes the remaining contiguous text, writes the original
; EOF marker when present, then performs the DOS .BAK/.temporary rename order.
ENDED PROC
    push rsi
    push rdi
    sub rsp, 28h
    cmp gParamCt, 0
    jne end_bad
    cmp gReadOnly, 0
    je end_write
    cmp gDirty, 0
    jne end_readonly
    mov rcx, gTempHandle
    call CloseHandle
    mov gTempHandle, INVALID_HANDLE_VALUE
    lea rcx, gTempPath
    call DeleteFileW
    xor ecx, ecx
    call ExitWithCode
end_write:
    mov gEnding, 1
end_drain_buffer:
    mov gParam1, -1
    mov gParamCt, 1
    call WRT
    cmp gError, 0
    jne end_io_error
    cmp gSourceEOF, 0
    jne end_write_marker
    call FILLBUF
    cmp gError, 0
    jne end_io_error
    jmp end_drain_buffer
end_write_marker:
    cmp gHasEOFMarker, 0
    je end_close_temp
    lea rcx, msgEOF
    mov edx, 1
    call WriteTempBytes
    test eax, eax
    jz end_io_error
end_close_temp:
    mov rcx, gTempHandle
    call CloseHandle
    mov gTempHandle, INVALID_HANDLE_VALUE
    cmp gWasExisting, 0
    je end_install
    lea rcx, gBackupPath
    call DeleteFileW
    lea rcx, gPath
    lea rdx, gBackupPath
    mov r8d, MOVEFILE_REPLACE_EXISTING
    call MoveFileExW
    test eax, eax
    jz end_rename_error
end_install:
    lea rcx, gTempPath
    lea rdx, gPath
    mov r8d, MOVEFILE_REPLACE_EXISTING or MOVEFILE_WRITE_THROUGH
    call MoveFileExW
    test eax, eax
    jnz end_saved
    cmp gWasExisting, 0
    je end_rename_error
    lea rcx, gBackupPath
    lea rdx, gPath
    mov r8d, MOVEFILE_REPLACE_EXISTING
    call MoveFileExW
    jmp end_rename_error
end_saved:
    PRINTBUF msgSaved, lenSaved
    xor ecx, ecx
    call ExitWithCode
end_readonly:
    PRINTBUF msgReadOnly, lenReadOnly
    jmp end_ret
end_io_error:
    PRINTBUF msgWriteError, lenWriteError
    mov ecx, 1
    call ExitWithCode
end_rename_error:
    PRINTBUF msgCannotCreate, lenCannotCreate
    lea rcx, gTempPath
    call DeleteFileW
    mov ecx, 1
    call ExitWithCode
end_bad:
    PRINTBUF msgBadCommand, lenBadCommand
end_ret:
    add rsp, 28h
    pop rdi
    pop rsi
    ret
ENDED ENDP

; EDLCMD2.ASM: QUIT asks through VAL_YN semantics before removing .$$$.
QUIT PROC
    push rsi
    push rdi
    sub rsp, 28h
    cmp gParamCt, 0
    jne quit_bad
    lea rax, msgQueryQuit
    mov gQuestionPtr, rax
    mov gQuestionLen, lenQueryQuit
    call QUERY
    cmp eax, 2
    je quit_ret
    test eax, eax
    jz quit_ret
    mov rcx, gTempHandle
    cmp rcx, INVALID_HANDLE_VALUE
    je quit_delete
    call CloseHandle
    mov gTempHandle, INVALID_HANDLE_VALUE
quit_delete:
    lea rcx, gTempPath
    call DeleteFileW
    xor ecx, ecx
    call ExitWithCode
quit_bad:
    PRINTBUF msgBadCommand, lenBadCommand
quit_ret:
    add rsp, 28h
    pop rdi
    pop rsi
    ret
QUIT ENDP

; EDLIN.ASM: MERGE opens one gap at the selected line, reads the second file
; into that gap, and restores the following text behind it. It reads exactly
; ENDTXT-POINTER bytes and accepts only when that count is greater than AX;
; an equal/full read is the source's insufficient-memory path. As in DOS, a
; terminal text-mode ^Z is not merged.
MERGE PROC
    push rbx
    push rsi
    push rdi
    sub rsp, 30h
    cmp gParamCt, 1
    ja merge_bad
MergeOK:
    call ParseMergePath
    test eax, eax
    jz merge_bad
    call OpenMergeFile
    cmp rax, INVALID_HANDLE_VALUE
    je merge_bad
    mov gMergeHandle, rax
    mov rbx, gParam1
    test rbx, rbx
    jnz merge_find
    mov rbx, gCurrent
merge_find:
MRG:
    mov gInsertIndex, rbx
    call FINDLIN
    test eax, eax
    jz merge_close_bad
    mov rax, gFoundPtr
    mov gGapStart, rax
    mov rdi, gGapStart
    mov rdx, gLast
    mov rbx, gInsertIndex
    call MOVEFILE
    test eax, eax
    jz merge_memory_error

    ; The original routine performs one DOS READ into the opened gap with
    ; CX=ENDTXT-POINTER. MOVEFILE leaves ENDTXT at BP, so one byte remains
    ; reserved before the shifted tail. A full read is the source's overflow
    ; case (DX must be strictly greater than the returned AX byte count).
    mov rax, gGapEnd
    sub rax, gGapStart
    jc merge_memory_error
    mov rcx, gMergeHandle
    mov rdx, gGapStart
    mov r8d, eax
    lea r9, gBytesRead
    mov qword ptr [rsp+20h], 0
    call ReadFile
    test eax, eax
    jz merge_read_error
    mov eax, gBytesRead
    mov gMergeRead, rax
    mov rax, gGapEnd
    sub rax, gGapStart
    cmp rax, gMergeRead
    jbe merge_overflow

    mov rax, gMergeRead
    test rax, rax
    jz merge_empty
    cmp gBinaryMode, 0
    jne merge_copy_tail
    mov rdx, gGapStart
    add rdx, rax
    cmp byte ptr [rdx-1], 1Ah
    jne merge_copy_tail
    dec rax
    mov gMergeRead, rax
    test rax, rax
    jz merge_empty
FILEMRG:
RESTORE:
merge_copy_tail:
    mov rax, gGapStart
    add rax, gMergeRead
    mov rdi, rax
    mov rsi, gGapTailStart
    mov rcx, gLast
    sub rcx, rsi
    inc rcx
    cld
    rep movsb
    lea rax, [rdi-1]
    mov gEndText, rax
    mov byte ptr [rax], 1Ah
    mov gGapOpen, 0
    mov gMergeSize, 1
    jmp merge_restore_success

merge_empty:
    call CLOSEGAP
    jmp merge_restore_success

merge_restore_success:
    mov rcx, gMergeHandle
    call CloseHandle
    mov gMergeHandle, INVALID_HANDLE_VALUE
    mov rax, gGapStart
    mov gPointer, rax
    mov rax, gInsertIndex
    mov gCurrent, rax
    cmp gMergeSize, 0
    je merge_ret
    mov gDirty, 1
    jmp merge_ret

merge_overflow:
    call CLOSEGAP
    mov rcx, gMergeHandle
    call CloseHandle
    mov gMergeHandle, INVALID_HANDLE_VALUE
    PRINTBUF msgInsufficientMemory, lenInsufficientMemory
    jmp merge_ret
merge_read_error:
    call CLOSEGAP
    mov rcx, gMergeHandle
    call CloseHandle
    mov gMergeHandle, INVALID_HANDLE_VALUE
    PRINTBUF msgCannotRead, lenCannotRead
    jmp merge_ret
merge_memory_error:
    call CLOSEGAP
    mov rcx, gMergeHandle
    cmp rcx, INVALID_HANDLE_VALUE
    je merge_memory_print
    call CloseHandle
    mov gMergeHandle, INVALID_HANDLE_VALUE
merge_memory_print:
    PRINTBUF msgInsufficientMemory, lenInsufficientMemory
    jmp merge_ret
merge_close_bad:
    mov rcx, gMergeHandle
    call CloseHandle
    mov gMergeHandle, INVALID_HANDLE_VALUE
NAMERR:
merge_bad:
    PRINTBUF msgBadCommand, lenBadCommand
merge_ret:
    add rsp, 30h
    pop rdi
    pop rsi
    pop rbx
    ret
MERGE ENDP

ParseMergePath PROC
    push rsi
    push rdi
    sub rsp, 38h
    mov rax, gRestPtr
    mov gParsePtr, rax
    call SKIP1
    mov rsi, gParsePtr
    mov rdi, offset gMergeAnsi
    xor ecx, ecx
    mov al, byte ptr [rsi]
    cmp al, '"'
    jne pmp_unquoted
    inc rsi
pmp_quoted_loop:
    mov al, byte ptr [rsi]
    test al, al
    jz pmp_finish
    cmp al, '"'
    je pmp_finish
    cmp ecx, 4095
    jae pmp_fail
    stosb
    inc ecx
    inc rsi
    jmp pmp_quoted_loop
pmp_unquoted:
    mov al, byte ptr [rsi]
    test al, al
    jz pmp_finish
    cmp al, ' '
    je pmp_finish
    cmp al, 9
    je pmp_finish
    cmp al, ';'
    je pmp_finish
    cmp al, 0Dh
    je pmp_finish
    cmp ecx, 4095
    jae pmp_fail
    stosb
    inc ecx
    inc rsi
    jmp pmp_unquoted
pmp_finish:
    cmp byte ptr [rsi], '"'
    jne pmp_rest_ready
    inc rsi
pmp_rest_ready:
    mov gRestPtr, rsi
    test ecx, ecx
    jz pmp_fail
    mov byte ptr [rdi], 0
    mov gMergeAnsiLen, rcx
    xor ecx, ecx
    xor edx, edx
    lea r8, gMergeAnsi
    mov r9d, -1
    lea rax, gMergeWide
    mov qword ptr [rsp+20h], rax
    mov qword ptr [rsp+28h], 4096
    call MultiByteToWideChar
    test eax, eax
    jz pmp_fail
    lea rax, gMergeWide
    mov gNormInput, rax
    lea rax, gFullPath2
    mov gNormFull, rax
    lea rax, gPath2
    mov gNormOutput, rax
    call build_fs
    jmp pmp_ret
pmp_fail:
    xor eax, eax
pmp_ret:
    add rsp, 38h
    pop rdi
    pop rsi
    ret
ParseMergePath ENDP

OpenMergeFile PROC
    push rsi
    push rdi
    sub rsp, 38h
    lea rcx, gPath2
    mov edx, GENERIC_READ
    mov r8d, FILE_SHARE_READ
    xor r9d, r9d
    mov qword ptr [rsp+20h], OPEN_EXISTING
    mov qword ptr [rsp+28h], FILE_ATTRIBUTE_NORMAL
    mov qword ptr [rsp+30h], 0
    call CreateFileW
    add rsp, 38h
    pop rdi
    pop rsi
    ret
OpenMergeFile ENDP

; EDLCMD2.ASM: FNDFIRST's final range check. GETTEXT and FINDLIN are performed
; by SEARCH/REPLAC before entry; this retains its 16-bit SRCHCNT >= OLDLEN test.
FNDFIRST PROC
    mov rax, gFoundPtr
    sub rax, gSearchStart
    mov word ptr gSearchRemain, ax
    movzx ecx, word ptr gSearchRemain
    test cx, cx
    jz ff_not_found
    movzx eax, word ptr gSearchLen
    cmp cx, ax
    jb ff_not_found
    mov eax, 1
    ret
ff_not_found:
    xor eax, eax
    ret
FNDFIRST ENDP

; EDLCMD2.ASM: FNDNEXT. LSTFND, SRCHCNT, LSTNUM, and NUMPOS stay live between
; calls. REPNE SCASB finds TXT1[0], REPE CMPSB verifies its tail, then GETLIN
; advances the line state with an LF scan from NUMPOS. A Windows boundary guard
; only prevents CMPSB from reading beyond LAST; the DOS search-count behavior,
; including a candidate whose tail crosses the requested range endpoint, stays.
FNDNEXT PROC
    push rbx
    push rsi
    push rdi
    sub rsp, 20h
    mov gFound, 0
    mov rdi, gSearchStart
    movzx ecx, word ptr gSearchRemain
    mov rax, gSearchPtr
    mov al, byte ptr [rax]
fnd_SCAN:
    or rdi, rdi
    cld
    repne scasb
    jnz fnd_done
    mov dx, cx
    mov rbx, rdi
    ; The last byte compared must stay inside the fixed 64-KiB allocation.
    mov rax, gSearchLen
    dec rax
    add rax, rbx
    dec rax
    cmp rax, gLast
    jbe fnd_compare
    movzx ecx, dx
    mov rdi, rbx
    jmp fnd_SCAN
fnd_compare:
    mov rsi, gSearchPtr
    inc rsi
    mov rdi, rbx
    movzx ecx, word ptr gSearchLen
    dec cx
    cmp al, al
    cld
    repe cmpsb
    movzx ecx, dx
    mov rdi, rbx
    jnz fnd_SCAN
    mov word ptr gSearchRemain, cx
    lea rax, [rdi-1]
    mov gFoundPtr, rax
    mov gSearchStart, rdi
    ; GETLIN: count LF bytes only from the previously saved NUMPOS.
    mov rax, rdi
    sub rax, gSearchLineStart
    movzx ecx, ax
    mov rdi, gSearchLineStart
    movzx edx, word ptr gSearchLineNo
    mov al, 10
fnd_GETLIN:
    inc dx
    mov rbx, rdi
    repne scasb
    jz fnd_GETLIN
    dec dx
    mov word ptr gSearchLineNo, dx
    mov gSearchLineStart, rbx
    movzx eax, dx
    mov gFoundLine, rax
    mov gFound, 1
fnd_done:
    movzx eax, byte ptr gFound
    add rsp, 20h
    pop rdi
    pop rsi
    pop rbx
    ret
FNDNEXT ENDP

; EDLCMD1.ASM: SEARCH sets LSTFND/LSTNUM, displays each match and honors QFLG.
SEARCH PROC
    push rbx
    push rsi
    push rdi
    sub rsp, 30h
    cmp gParamCt, 2
    ja search_bad
    mov rax, gRestPtr
    mov gParsePtr, rax
    call SKIP1
    mov rcx, gParsePtr
    lea rdx, gLineBuf
    call GETTEXT
    cmp rax, -1
    je search_bad
    mov rdx, gTextNextPtr
    mov gRestPtr, rdx
    mov rax, gTextLen
    test rax, rax
    jnz search_save_pattern
    cmp gHaveSearchText, 0
    je search_bad
    jmp search_have_pattern
search_save_pattern:
    mov gSearchLen, rax
    mov gHaveSearchText, 1
    mov rcx, rax
    lea rsi, gLineBuf
    lea rdi, gSearchBuf
    cld
    rep movsb
    mov byte ptr [rdi], 0
search_have_pattern:
    lea rax, gSearchBuf
    mov gSearchPtr, rax
    call COUNTLINES
    mov rbx, gParam1
    test rbx, rbx
    jnz search_start_line
    mov rbx, gCurrent
    inc rbx
search_start_line:
    call FINDLIN
    test eax, eax
    jz search_miss
    mov rax, gFoundPtr
    mov gSearchStart, rax
    mov gSearchLineStart, rax
    mov ax, word ptr gFoundLine
    mov word ptr gSearchLineNo, ax
    mov rbx, gParam2
    test rbx, rbx
    jnz search_end_param
    mov rbx, gLineCount
search_end_param:
    cmp rbx, gLineCount
    ja search_bad
    inc rbx
    call FINDLIN
    test eax, eax
    jz search_miss
    call FNDFIRST
    test eax, eax
    jz search_miss
search_next:
    call FNDNEXT
    test eax, eax
    jz search_miss
    mov rax, gFoundLine
    mov gDisplayStart, rax
    mov gDisplayEnd, rax
    call DISPLAY
    ; SRCH scans through the next LF before QUERY. That makes a continued
    ; search resume on the following line, even when this line has more hits.
    mov rdi, gSearchStart
    movzx ecx, word ptr gSearchRemain
    mov al, 10
    cld
    repne scasb
    jnz search_miss
    mov gSearchStart, rdi
    mov word ptr gSearchRemain, cx
    mov gSearchLineStart, rdi
    inc word ptr gSearchLineNo
    cmp gQuery, 0
    je search_put_cursor
    lea rax, msgQuerySearch
    mov gQuestionPtr, rax
    mov gQuestionLen, lenQuerySearch
    call QUERY
    cmp eax, 1
    je search_next
search_put_cursor:
    ; PUTCURS1 uses LSTNUM-1 because SRCH advanced LSTNUM before asking.
    mov ax, word ptr gSearchLineNo
    dec ax
    movzx eax, ax
    mov gFoundLine, rax
    call SETCURSORFOUND
    jmp search_ret
NOTFND:
search_miss:
    PRINTBUF msgSearchMiss, lenSearchMiss
    jmp search_ret
search_bad:
    PRINTBUF msgBadCommand, lenBadCommand
search_ret:
    add rsp, 30h
    pop rdi
    pop rsi
    pop rbx
    ret
SEARCH ENDP

; EDLIN.ASM: SETCURSORFOUND maps LSTNUM/LSTFND back to CURRENT/POINTER.
SETCURSORFOUND PROC
PUTCURS:
    push rbx
    sub rsp, 20h
    mov rax, gStart
    mov gPointer, rax
    mov gCurrent, 1
    mov rbx, gFoundLine
    call FINDLIN
    test eax, eax
    jz scf_ret
    mov rax, gFoundPtr
    mov gPointer, rax
    mov rax, gFoundLine
    mov gCurrent, rax
scf_ret:
    add rsp, 20h
    pop rbx
    ret
SETCURSORFOUND ENDP

; EDLCMD1.ASM: REPLP/OUTCNT construct the proposed line before ?R asks for a
; decision. This copies its prefix, TXT2, and suffix into a bounded output
; area while the editable text remains in START.
REPLACEPREVIEW PROC
    push rbx
    push rsi
    push rdi
    sub rsp, 20h
    mov rcx, gFoundLine
    call SHOWNUM
    call LOADBUF
    lea rdi, gOutLineBuf
    mov rsi, gLineStart
    mov rax, gPtr3
    sub rax, rsi
    mov rcx, rax
    cld
    rep movsb
    mov rsi, gNewPtr
    mov rcx, gNewLen
    rep movsb
    mov rsi, gPtr3
    add rsi, gSearchLen
    mov rax, gLineEnd
    sub rax, rsi
    jbe rp_no_suffix
    mov rcx, rax
    rep movsb
rp_no_suffix:
    mov byte ptr [rdi], 0Dh
    inc rdi
    mov byte ptr [rdi], 0Ah
    inc rdi
    mov rcx, offset gOutLineBuf
    mov rdx, rdi
    sub rdx, rcx
    call SEND
    mov eax, 1
    add rsp, 20h
    pop rdi
    pop rsi
    pop rbx
    ret
REPLACEPREVIEW ENDP

; EDLCMD1.ASM: REPLAC obtains TXT1/TXT2 through GETTEXT. A Ctrl+Z separates
; old and new strings; omitted strings reuse the prior text as in FNDFIRST.
; EDLCMD2.ASM: REPLACE performs the actual contiguous tail move.
REPLAC PROC
    push rbx
    push rsi
    push rdi
    sub rsp, 30h
    cmp gParamCt, 2
    ja replace_bad
    mov rax, gRestPtr
    mov gParsePtr, rax
    call SKIP1
    mov rcx, gParsePtr
    lea rdx, gLineBuf
    call GETTEXT
    cmp rax, -1
    je replace_bad
    mov rdx, gTextNextPtr
    mov gRestPtr, rdx
    mov rax, gTextLen
    test rax, rax
    jnz repl_save_old
    cmp gHaveSearchText, 0
    je replace_bad
    jmp repl_have_old
repl_save_old:
    mov gSearchLen, rax
    mov gHaveSearchText, 1
    mov rcx, rax
    lea rsi, gLineBuf
    lea rdi, gSearchBuf
    cld
    rep movsb
    mov byte ptr [rdi], 0
repl_have_old:
    cmp gTextTerminator, 1Ah
    jne repl_reuse_new
    mov rcx, gTextNextPtr
    lea rdx, gLineBuf
    call GETTEXT
    cmp rax, -1
    je replace_bad
    mov rdx, gTextNextPtr
    mov gRestPtr, rdx
    mov rax, gTextLen
    mov gNewLen, rax
    mov gReplaceLen, rax
    mov gHaveReplaceText, 1
    mov rcx, rax
    lea rsi, gLineBuf
    lea rdi, gReplaceBuf
    cld
    rep movsb
    mov byte ptr [rdi], 0
    jmp repl_texts_ready
repl_reuse_new:
    cmp gHaveReplaceText, 0
    jne repl_previous_new
    mov gNewLen, 0
    mov gReplaceLen, 0
    mov byte ptr [gReplaceBuf], 0
    jmp repl_texts_ready
repl_previous_new:
    mov rax, gReplaceLen
    mov gNewLen, rax
repl_texts_ready:
    lea rax, gSearchBuf
    mov gSearchPtr, rax
    lea rax, gReplaceBuf
    mov gNewPtr, rax
    mov gTotalMatches, 0
    mov rbx, gParam1
    test rbx, rbx
    jnz repl_start_line
    mov rbx, gCurrent
    inc rbx
repl_start_line:
    call FINDLIN
    test eax, eax
    jz repl_miss
    mov rax, gFoundPtr
    mov gSearchStart, rax
    mov gSearchLineStart, rax
    mov ax, word ptr gFoundLine
    mov word ptr gSearchLineNo, ax
    mov rbx, gParam2
    test rbx, rbx
    jnz repl_end_param
    call COUNTLINES
    mov rbx, gLineCount
repl_end_param:
    cmp rbx, gLineCount
    ja replace_bad
    inc rbx
    call FINDLIN
    test eax, eax
    jz repl_miss
    call FNDFIRST
    test eax, eax
    jz repl_miss
REPLP:
repl_next:
    call FNDNEXT
    test eax, eax
    jz repl_finished
    mov rax, gFoundPtr
    mov gPtr3, rax
    call SETCURSORFOUND
    mov rax, gPtr3
    mov gFoundPtr, rax
    call LOADBUF
    mov rax, gLineLen
    sub rax, gSearchLen
    add rax, gNewLen
    cmp rax, MAX_LINE_LENGTH
    ja repl_too_long
    cmp gQuery, 0
    je repl_apply
    call REPLACEPREVIEW
    mov rax, gPtr3
    mov gFoundPtr, rax
    lea rax, msgQueryReplace
    mov gQuestionPtr, rax
    mov gQuestionLen, lenQueryReplace
    call QUERY
    mov gQueryResult, al
    mov rax, gPtr3
    mov gFoundPtr, rax
    movzx eax, byte ptr gQueryResult
    cmp eax, 2
    jne repl_query_answer
    mov gCancelCommand, 1
    jmp repl_ret
REPNXT:
repl_query_answer:
    test eax, eax
    jz repl_next
repl_apply:
    mov rax, gNewLen
    cmp rax, MAX_LINE_LENGTH
    ja repl_too_long
    ; REPLP advances LSTFND past the new text and subtracts OLDLEN-1
    ; from SRCHCNT before calling the source REPLACE routine.
    movzx eax, word ptr gSearchRemain
    mov cx, word ptr gSearchLen
    dec cx
    sub ax, cx
    jae repl_some_left
    xor eax, eax
repl_some_left:
    mov word ptr gSearchRemain, ax
    mov rax, gFoundPtr
    add rax, gNewLen
    mov gSearchStart, rax
    mov rcx, gNewLen
    mov rdx, gSearchLen
    mov rsi, gNewPtr
    mov rdi, gFoundPtr
    call REPLACE
    cmp eax, 2
    je repl_ret
    test eax, eax
    jz repl_too_long
    inc gTotalMatches
    mov gDirty, 1
    jmp repl_next
repl_finished:
    cmp gTotalMatches, 0
    jne repl_ret
repl_miss:
    PRINTBUF msgSearchMiss, lenSearchMiss
    jmp repl_ret
repl_too_long:
    PRINTBUF msgLineTooLong, lenLineTooLong
    jmp repl_ret
replace_bad:
    PRINTBUF msgBadCommand, lenBadCommand
repl_ret:
    call COUNTLINES
    add rsp, 30h
    pop rdi
    pop rsi
    pop rbx
    ret
REPLAC ENDP
