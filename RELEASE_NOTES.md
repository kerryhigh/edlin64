# EDLIN 64-bit Windows v1.0.0

This is the first release of the native AMD64 Windows assembly port based on the MIT-licensed MS-DOS 4.0 EDLIN source.

The release includes `edlin.exe` and `LICENSE.txt`. The license file carries the port copyright notice and the original IBM and Microsoft MIT notices. The repository includes the source map, build script, integration checks, and verbatim upstream source snapshots.

The executable uses Windows wide-character file APIs for Unicode and long-path support. Ctrl+C returns to the EDLIN prompt, matching the DOS command-loop behavior.
