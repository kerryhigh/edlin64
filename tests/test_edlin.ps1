$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root 'edlin.exe'
if (-not (Test-Path -LiteralPath $exe)) {
    throw "Executable not found: $exe. Run build.ps1 first."
}

$tempRoot = Join-Path ([IO.Path]::GetTempPath()) ('edlin-tests-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $tempRoot | Out-Null
$eof = [char]0x1A
$passed = 0

function New-TestDirectory([string]$Name) {
    $directory = Join-Path $tempRoot $Name
    New-Item -ItemType Directory -Path $directory | Out-Null
    return $directory
}

function Invoke-Edlin([string]$Path, [string]$InputText, [switch]$Binary, [switch]$SwitchBeforePath, [string]$WorkingDirectory) {
    $startInfo = [Diagnostics.ProcessStartInfo]::new()
    $startInfo.FileName = $exe
    if ($WorkingDirectory) {
        $startInfo.WorkingDirectory = $WorkingDirectory
    }
    else {
        $startInfo.WorkingDirectory = Split-Path -Parent $Path
    }
    $startInfo.UseShellExecute = $false
    $startInfo.CreateNoWindow = $true
    $startInfo.RedirectStandardInput = $true
    $startInfo.RedirectStandardOutput = $true
    $startInfo.RedirectStandardError = $true
    if ($Binary -and $SwitchBeforePath) { [void]$startInfo.ArgumentList.Add('/B') }
    [void]$startInfo.ArgumentList.Add($Path)
    if ($Binary -and -not $SwitchBeforePath) { [void]$startInfo.ArgumentList.Add('/B') }

    $process = [Diagnostics.Process]::new()
    $process.StartInfo = $startInfo
    if (-not $process.Start()) { throw 'Could not start edlin.exe.' }
    $stdoutTask = $process.StandardOutput.ReadToEndAsync()
    $stderrTask = $process.StandardError.ReadToEndAsync()
    $inputBytes = [Text.Encoding]::ASCII.GetBytes($InputText)
    $process.StandardInput.BaseStream.Write($inputBytes, 0, $inputBytes.Length)
    $process.StandardInput.Close()
    if (-not $process.WaitForExit(10000)) {
        $process.Kill()
        throw "Timed out: edlin.exe $Path"
    }
    $stdout = $stdoutTask.GetAwaiter().GetResult()
    $stderr = $stderrTask.GetAwaiter().GetResult()
    $exitCode = $process.ExitCode
    $process.Dispose()
    if ($exitCode -ne 0) {
        throw "edlin.exe exited $exitCode for '$Path'.`n$stdout`n$stderr"
    }
    return [pscustomobject]@{ StdOut = $stdout; StdErr = $stderr }
}

function Assert-TextFile([string]$Path, [string]$Expected) {
    if (-not (Test-Path -LiteralPath $Path)) { throw "Expected file missing: $Path" }
    $actual = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($Path))
    if ($actual -cne $Expected) {
        throw "File mismatch: $Path`nExpected: $($Expected.Replace("`r", '<CR>').Replace("`n", '<LF>'))`nActual:   $($actual.Replace("`r", '<CR>').Replace("`n", '<LF>'))"
    }
}

function Assert-Contains([string]$Text, [string]$Needle, [string]$Name) {
    if (-not $Text.Contains($Needle)) { throw "'$Name' output did not contain '$Needle'. Output: $Text" }
}

function Complete-Test([string]$Name) {
    $script:passed++
    Write-Output "PASS $Name"
}

try {
    $d = New-TestDirectory 'insert-list-exit-lfn'
    $path = Join-Path $d 'Long file Ω.txt'
    $inputText = "I`r`nfirst`r`nsecond`r`n$([char]0x1A)`r`nL`r`nE`r`n"
    $run = Invoke-Edlin $path $inputText
    Assert-TextFile $path "first`r`nsecond`r`n"
    Assert-Contains $run.StdOut 'first' 'I/L/E'
    Complete-Test 'I, L, E, Unicode and spaced file name'

    $d = New-TestDirectory 'long-path'
    $segment = 'segment-' + ('x' * 55)
    $longDirectory = $d
    while ($longDirectory.Length -le 280) {
        $longDirectory = Join-Path $longDirectory $segment
        [IO.Directory]::CreateDirectory('\\?\' + $longDirectory) | Out-Null
    }
    $longPath = Join-Path $longDirectory 'Long file Ω.txt'
    if ($longPath.Length -le 260) { throw "Long-path test path is too short: $($longPath.Length)" }
    $extendedPath = '\\?\' + $longPath
    $backupPath = Join-Path $longDirectory 'Long file Ω.BAK'
    $extendedBackup = '\\?\' + $backupPath
    [IO.File]::WriteAllText($extendedPath, "before`r`n", [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $longPath "1Rbefore$([char]0x1A)after`r`nE`r`n" -WorkingDirectory $tempRoot)
    $actual = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($extendedPath))
    if ($actual -cne "after`r`n$eof") { throw 'Long-path edit did not save the expected contents and DOS EOF marker.' }
    $backup = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($extendedBackup))
    if ($backup -cne "before`r`n") { throw 'Long-path save did not create the expected .BAK file.' }
    Complete-Test "extended path ($($longPath.Length) characters), edit and backup"

    $d = New-TestDirectory 'line-limit-insert'
    $path = Join-Path $d 'a.txt'
    $line254 = 'x' * 254
    [void](Invoke-Edlin $path "I`r`n$line254`r`n$([char]0x1A)`r`nE`r`n")
    Assert-TextFile $path "$line254`r`n"
    Complete-Test '254-byte inserted line accepted'

    $d = New-TestDirectory 'line-limit-reject'
    $path = Join-Path $d 'a.txt'
    $line255 = 'x' * 255
    [void](Invoke-Edlin $path "I`r`n$line255`r`nok`r`n$([char]0x1A)`r`nE`r`n")
    Assert-TextFile $path "$line254`r`nok`r`n"
    Complete-Test '255-byte insert follows DOS 254-byte EDITBUF input cap'

    $d = New-TestDirectory 'insert-buffer-boundary'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "base`r`n", [Text.Encoding]::ASCII)
    $insertInput = [Text.StringBuilder]::new(65536)
    [void]$insertInput.Append("I`r`n")
    for ($i = 0; $i -lt 255; $i++) { [void]$insertInput.Append($line254).Append("`r`n") }
    [void]$insertInput.Append(('y' * 247)).Append("`r`nE`r`n")
    [void](Invoke-Edlin $path $insertInput.ToString())
    Assert-TextFile $path ((($line254 + "`r`n") * 255) + "base`r`n$eof")
    Complete-Test 'INSERT retains the DOS LAST sentinel reserve at the exact boundary'

    $d = New-TestDirectory 'quoted-control'
    $path = Join-Path $d 'a.txt'
    $quotedLine = '"A'
    [void](Invoke-Edlin $path "I`r`n$quotedLine`r`n$([char]0x1A)`r`nE`r`n")
    $expectedControl = [byte[]](0x01, 0x0D, 0x0A)
    $actualControl = [IO.File]::ReadAllBytes($path)
    if (-not [Linq.Enumerable]::SequenceEqual([byte[]]$expectedControl, [byte[]]$actualControl)) {
        throw 'A quoted @-through-_ control character was not unquoted like DOS EDLIN.'
    }
    Complete-Test 'quoted control character follows UNQUOTE/MAKE_CNTRL'

    $d = New-TestDirectory 'line-limit-load'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, (('x' * 256) + "`r`n"), [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "E`r`n")
    $line256 = 'x' * 256
    Assert-TextFile $path "$line256`r`n$eof"
    Complete-Test 'loaded 256-byte line preserved in contiguous buffer'

    $d = New-TestDirectory 'append'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "alpha`r`nbeta`r`n", [Text.Encoding]::ASCII)
    $run = Invoke-Edlin $path "A`r`nE`r`n"
    Assert-TextFile $path "alpha`r`nbeta`r`n$eof"
    Assert-Contains $run.StdOut 'No more lines.' 'A'
    Complete-Test 'A append at EOF'

    $d = New-TestDirectory 'copy'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "one`r`ntwo`r`n", [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "1,1,3C`r`nE`r`n")
    Assert-TextFile $path "one`r`ntwo`r`none`r`n$eof"
    Complete-Test 'C copy'

    $d = New-TestDirectory 'copy-repeat'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "one`r`ntwo`r`n", [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "1,1,3,2C`r`nE`r`n")
    Assert-TextFile $path "one`r`ntwo`r`none`r`none`r`n$eof"
    Complete-Test 'C copy count from fourth parameter'

    $d = New-TestDirectory 'copy-end-range'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "one`r`ntwo`r`n", [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "2,#,1C`r`nE`r`n")
    Assert-TextFile $path "two`r`none`r`ntwo`r`n$eof"
    Complete-Test 'C retains the FINDLIN end pointer for a # range endpoint'

    $d = New-TestDirectory 'copy-word-overflow'
    $path = Join-Path $d 'a.txt'
    $longLine = 'x' * 254
    [IO.File]::WriteAllText($path, "$longLine`r`n", [Text.Encoding]::ASCII)
    $run = Invoke-Edlin $path "1,1,2,256C`r`nE`r`n"
    Assert-TextFile $path "$longLine`r`n$eof"
    Assert-Contains $run.StdOut 'Insufficient memory.' '16-bit BLKMOVE size overflow'
    Complete-Test 'C retains the DOS 16-bit multiply overflow bound'

    $d = New-TestDirectory 'copy-before'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "one`r`ntwo`r`nthree`r`n", [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "3,3,1M`r`nE`r`n")
    Assert-TextFile $path "three`r`none`r`ntwo`r`n$eof"
    Complete-Test 'M move range before its source'

    $d = New-TestDirectory 'delete'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "one`r`ntwo`r`nthree`r`n", [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "2D`r`nE`r`n")
    Assert-TextFile $path "one`r`nthree`r`n$eof"
    Complete-Test 'D delete'

    $d = New-TestDirectory 'move'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "one`r`ntwo`r`n", [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "1,1,3M`r`nE`r`n")
    Assert-TextFile $path "two`r`none`r`n$eof"
    Complete-Test 'M move'

    $d = New-TestDirectory 'page-search'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "red`r`nneedle`r`nblue`r`n", [Text.Encoding]::ASCII)
    $run = Invoke-Edlin $path "1L`r`n2Sneedle`r`nP`r`nE`r`n"
    Assert-TextFile $path "red`r`nneedle`r`nblue`r`n$eof"
    Assert-Contains $run.StdOut 'needle' 'L/S/P'
    Assert-Contains $run.StdOut 'blue' 'P'
    Complete-Test 'L, S, P'

    $d = New-TestDirectory 'search-next-line'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "needle and needle`r`nneedle`r`n", [Text.Encoding]::ASCII)
    $run = Invoke-Edlin $path "1,2?Sneedle`r`nY`r`nY`r`nE`r`n"
    Assert-TextFile $path "needle and needle`r`nneedle`r`n$eof"
    $promptCount = [regex]::Matches($run.StdOut, 'Continue search').Count
    if ($promptCount -ne 2) {
        throw "?S should prompt once for each matched line, not each occurrence on a line (got $promptCount prompts)."
    }
    Complete-Test '?S advances to the next LF after each displayed match'

    $d = New-TestDirectory 'append-count-streaming'
    $path = Join-Path $d 'many-lines.txt'
    $builder = [Text.StringBuilder]::new(200000)
    for ($i = 0; $i -lt 20000; $i++) { [void]$builder.Append(("L{0:D7}`r`n" -f $i)) }
    $sourceText = $builder.ToString()
    [IO.File]::WriteAllText($path, $sourceText, [Text.Encoding]::ASCII)
    $run = Invoke-Edlin $path "5A`r`n4921L`r`nE`r`n"
    $expectedLarge = [Text.Encoding]::ASCII.GetBytes($sourceText + $eof)
    $actualLarge = [IO.File]::ReadAllBytes($path)
    if (-not [Linq.Enumerable]::SequenceEqual([byte[]]$expectedLarge, [byte[]]$actualLarge)) {
        throw 'APPEND plus ENDED did not preserve the complete streamed source file.'
    }
    Assert-Contains $run.StdOut 'L0004920' 'numbered APPEND'
    Complete-Test 'A N reads requested lines past the initial three-quarter buffer'

    $d = New-TestDirectory 'replace'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "old text`r`n", [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "1Rold$([char]0x1A)new`r`nE`r`n")
    Assert-TextFile $path "new text`r`n$eof"
    Complete-Test 'R replace'

    $d = New-TestDirectory 'replace-same-line'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "old old old`r`n", [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "1Rold$([char]0x1A)new`r`nE`r`n")
    Assert-TextFile $path "new new new`r`n$eof"
    Complete-Test 'R retains incremental FNDNEXT matches on the same line'

    $d = New-TestDirectory 'replace-expand'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "a old z`r`n", [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "1Rold$([char]0x1A)much-longer-replacement`r`nE`r`n")
    Assert-TextFile $path "a much-longer-replacement z`r`n$eof"
    Complete-Test 'R expanding replacement moves the tail backward'

    $d = New-TestDirectory 'merge'
    $path = Join-Path $d 'target.txt'
    $mergePath = Join-Path $d 'merge piece.txt'
    [IO.File]::WriteAllText($path, "alpha`r`nbeta`r`n", [Text.Encoding]::ASCII)
    [IO.File]::WriteAllText($mergePath, "inserted`r`n", [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "T`"merge piece.txt`"`r`nE`r`n")
    Assert-TextFile $path "inserted`r`nalpha`r`nbeta`r`n$eof"
    Complete-Test 'T merge with spaced source name'

    $d = New-TestDirectory 'merge-buffer-boundary'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "base`r`n", [Text.Encoding]::ASCII)
    [IO.File]::WriteAllText((Join-Path $d 'merge.txt'), ('m' * 65528), [Text.Encoding]::ASCII)
    $run = Invoke-Edlin $path "Tmerge.txt`r`nE`r`n"
    Assert-TextFile $path "base`r`n$eof"
    Assert-Contains $run.StdOut 'Insufficient memory' 'merge full-buffer boundary'
    Complete-Test 'MERGE rejects a read that exactly fills the DOS reserved gap'

    $d = New-TestDirectory 'merge-buffer-fit'
    $path = Join-Path $d 'a.txt'
    $mergeText = 'm' * 65527
    [IO.File]::WriteAllText($path, "base`r`n", [Text.Encoding]::ASCII)
    [IO.File]::WriteAllText((Join-Path $d 'merge.txt'), $mergeText, [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "Tmerge.txt`r`nE`r`n")
    Assert-TextFile $path ($mergeText + "base`r`n$eof")
    Complete-Test 'MERGE accepts the largest source read below the reserved boundary'

    $d = New-TestDirectory 'write'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "one`r`ntwo`r`nthree`r`n", [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "1W`r`nE`r`n")
    Assert-TextFile $path "one`r`ntwo`r`nthree`r`n$eof"
    Assert-TextFile (Join-Path $d 'a.BAK') "one`r`ntwo`r`nthree`r`n"
    Complete-Test 'W write plus E commit and BAK'

    $d = New-TestDirectory 'query-delete'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "cat`r`ncat`r`n", [Text.Encoding]::ASCII)
    $run = Invoke-Edlin $path "1,2?D`r`nE`r`n"
    Assert-TextFile $path $eof
    if ($run.StdOut.Contains('Delete this line?')) { throw 'DOS EDLIN ignores QFLG for DELETE.' }
    Complete-Test '?D retains DOS behavior (DELETE ignores QFLG)'

    $d = New-TestDirectory 'delete-range-past-eof'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "one`r`ntwo`r`nthree`r`n", [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "2,99D`r`nE`r`n")
    Assert-TextFile $path "one`r`n$eof"
    Complete-Test 'D uses FINDLIN end pointer for an oversized range'

    $d = New-TestDirectory 'query-replace'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "old`r`nold`r`n", [Text.Encoding]::ASCII)
    $run = Invoke-Edlin $path "1?Rold$([char]0x1A)new`r`nY`r`nN`r`nE`r`n"
    Assert-TextFile $path "new`r`nold`r`n$eof"
    Assert-Contains $run.StdOut 'new' '?R preview'
    Complete-Test '?R query replace'

    $d = New-TestDirectory 'quit-confirm'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "keep`r`n", [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "Q`r`nN`r`nQ`r`nY`r`n")
    Assert-TextFile $path "keep`r`n"
    Complete-Test 'Q discard confirmation'

    $d = New-TestDirectory 'semicolon'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "keep`r`nold`r`n", [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path ";`r`nchanged`r`nE`r`n")
    Assert-TextFile $path "keep`r`nchanged`r`n$eof"
    Complete-Test '; NOCOM edits the next line'

    $d = New-TestDirectory 'command-chain'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "first`r`nsecond`r`nthird`r`n", [Text.Encoding]::ASCII)
    $run = Invoke-Edlin $path "2D;1L`r`nE`r`n"
    Assert-TextFile $path "first`r`nthird`r`n$eof"
    Assert-Contains $run.StdOut 'first' 'same-line command chain'
    Complete-Test 'COMOVER chains commands after semicolons'

    $d = New-TestDirectory 'command-chain-query'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "old`r`nold`r`nthird`r`n", [Text.Encoding]::ASCII)
    $queryChain = "1,2?Rold$eof" + "new$eof;1L`r`nY`r`nN`r`nE`r`n"
    $run = Invoke-Edlin $path $queryChain
    Assert-TextFile $path "new`r`nold`r`nthird`r`n$eof"
    Assert-Contains $run.StdOut 'new' 'query preserves command tail'
    Complete-Test 'query input preserves the pending command line'

    $d = New-TestDirectory 'command-chain-merge'
    $path = Join-Path $d 'target.txt'
    $mergePath = Join-Path $d 'merge piece.txt'
    [IO.File]::WriteAllText($path, "alpha`r`nbeta`r`n", [Text.Encoding]::ASCII)
    [IO.File]::WriteAllText($mergePath, "inserted`r`n", [Text.Encoding]::ASCII)
    $run = Invoke-Edlin $path "T`"merge piece.txt`";1L;E`r`n"
    Assert-TextFile $path "inserted`r`nalpha`r`nbeta`r`n$eof"
    Assert-Contains $run.StdOut 'inserted' 'merge preserves command tail'
    Complete-Test 'quoted MERGE path continues through COMOVER'

    $d = New-TestDirectory 'blank-command'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "first`r`nsecond`r`n", [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "2`r`nupdated`r`nE`r`n")
    Assert-TextFile $path "first`r`nupdated`r`n$eof"
    Complete-Test 'bare line number dispatches CR/NOCOM'

    $d = New-TestDirectory 'ctrl-c-insert'
    $path = Join-Path $d 'a.txt'
    $inputText = "I`r`nkept`r`n$([char]3)E`r`n"
    [void](Invoke-Edlin $path $inputText)
    Assert-TextFile $path "kept`r`n"
    Complete-Test 'Ctrl+C ends insert and returns to command prompt'

    $d = New-TestDirectory 'ctrl-c-insert-chain'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "one`r`nkeep`r`n", [Text.Encoding]::ASCII)
    $chainInput = "I;2D`r`ninserted`r`n$([char]3)E`r`n"
    [void](Invoke-Edlin $path $chainInput)
    Assert-TextFile $path "inserted`r`nkeep`r`n$eof"
    Complete-Test 'Ctrl+C in insert resumes the original COMOVER command tail'

    $d = New-TestDirectory 'ctrl-c-prompt'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "keep`r`n", [Text.Encoding]::ASCII)
    $run = Invoke-Edlin $path "$([char]3)L`r`nE`r`n"
    Assert-TextFile $path "keep`r`n$eof"
    Assert-Contains $run.StdOut 'keep' 'Ctrl+C at prompt'
    Complete-Test 'Ctrl+C at command prompt reprompts'

    $d = New-TestDirectory 'ctrl-c-query'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllText($path, "one`r`ntwo`r`n", [Text.Encoding]::ASCII)
    $ctrlCQuery = "1,2?Rone$eof" + "new$eof`r`n$([char]3)E`r`n"
    [void](Invoke-Edlin $path $ctrlCQuery)
    Assert-TextFile $path "one`r`ntwo`r`n$eof"
    Complete-Test 'Ctrl+C cancels a query command'

    $d = New-TestDirectory 'binary-z'
    $path = Join-Path $d 'a.txt'
    $bytes = [byte[]](0x61, 0x0D, 0x0A, 0x1A, 0x0D, 0x0A, 0x62, 0x0D, 0x0A)
    [IO.File]::WriteAllBytes($path, $bytes)
    [void](Invoke-Edlin $path "E`r`n" -Binary)
    $actualBytes = [IO.File]::ReadAllBytes($path)
    $expectedBytes = [byte[]](@($bytes) + @(0x1A))
    if (-not [Linq.Enumerable]::SequenceEqual([byte[]]$expectedBytes, [byte[]]$actualBytes)) {
        throw 'Binary mode changed Ctrl+Z data.'
    }
    Complete-Test '/B preserves Ctrl+Z bytes'

    $d = New-TestDirectory 'binary-switch-before-path'
    $path = Join-Path $d 'a.txt'
    [IO.File]::WriteAllBytes($path, $bytes)
    [void](Invoke-Edlin $path "E`r`n" -Binary -SwitchBeforePath)
    $actualBytes = [IO.File]::ReadAllBytes($path)
    if (-not [Linq.Enumerable]::SequenceEqual([byte[]]$expectedBytes, [byte[]]$actualBytes)) {
        throw 'The /B switch before the filespec did not retain Ctrl+Z bytes.'
    }
    Complete-Test 'SYSPARSE-style /B switch before the filespec'

    $d = New-TestDirectory 'streaming-partial-write'
    $path = Join-Path $d 'large.txt'
    $builder = [Text.StringBuilder]::new(75000)
    for ($i = 0; $i -lt 25000; $i++) { [void]$builder.Append("q`r`n") }
    $largeText = $builder.ToString()
    [IO.File]::WriteAllText($path, $largeText, [Text.Encoding]::ASCII)
    [void](Invoke-Edlin $path "W`r`nE`r`n")
    Assert-TextFile $path "$largeText$eof"
    Assert-TextFile (Join-Path $d 'large.BAK') $largeText
    Complete-Test 'fixed contiguous buffer, partial W shift, and streamed E commit'

    $assembly = (Get-Content (Join-Path $root 'edlin.asm') -Raw) + (Get-Content (Join-Path $root 'edlin_core.inc') -Raw)
    if ($assembly -match 'gLineTable|gLineDescriptor|EnsureLineCapacity') {
        throw 'The active x64 translation still contains a line descriptor table.'
    }
    if ($assembly -match 'HeapReAlloc|gBlockRepeat|gLoopIndex') {
        throw 'The active translation widened or dynamically relocated original buffer state.'
    }
    foreach ($symbol in @('gStart', 'gEndText', 'gLast', 'APPEND PROC', 'BLKMOVE PROC', 'MOVEFILE PROC', 'INSERT PROC', 'MERGE PROC')) {
        if (-not $assembly.Contains($symbol)) { throw "Missing contiguous-buffer source symbol: $symbol" }
    }
    if ($assembly -notmatch '(?im)^\s*rep movsb\s*$') { throw 'The active translation has no REP MOVSB byte-copy operations.' }
    if ($assembly -notmatch '(?is)mul word ptr gCopyLen.*?mov cx, word ptr gCopyLen\s+mov rsi, gPtr1\s+cld\s+rep movsb\s+sub bx, 1\s+jg bm_copy_loop') {
        throw 'BLKMOVE no longer retains the source 16-bit multiply and signed BX/JG repeat loop.'
    }
    if ($assembly -notmatch '(?is)MOVEFILE PROC.*?std\s+rep movsb\s+xchg rsi, rdi\s+cld\s+inc rdi\s+mov rbp, rsi\s+SETPTS:') {
        throw 'MOVEFILE no longer follows the source backward move and SETPTS order.'
    }
    if ($assembly -notmatch '(?is)FNDFIRST PROC.*?mov word ptr gSearchRemain, ax.*?cmp cx, ax') {
        throw 'FNDFIRST no longer retains the DOS 16-bit range-count check.'
    }
    if ($assembly -notmatch '(?is)FNDNEXT PROC.*?repne scasb.*?mov dx, cx.*?repe cmpsb.*?mov word ptr gSearchRemain, cx.*?fnd_GETLIN:.*?repne scasb') {
        throw 'FNDNEXT no longer follows the source scan, tail compare, and incremental GETLIN sequence.'
    }
    Complete-Test 'source audit confirms contiguous START/ENDTXT/LAST architecture'

    Write-Output "PASS all $passed EDLIN integration checks"
    $safeRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd([IO.Path]::DirectorySeparatorChar) + [IO.Path]::DirectorySeparatorChar
    $safeTarget = [IO.Path]::GetFullPath($tempRoot)
    if (-not $safeTarget.StartsWith($safeRoot, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing to remove test files outside the temporary directory: $safeTarget"
    }
    Remove-Item -LiteralPath $safeTarget -Recurse -Force
}
catch {
    Write-Error "Test failed. Scratch files preserved at: $tempRoot`n$_"
    exit 1
}
