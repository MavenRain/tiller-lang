# SQLite 3.54.1

`sqlite-3540100.zip` contains the SQLite amalgamation and public header from
the local errand-lang vendor tree. The two files are unmodified and retain
their original public domain notices. The archive is a local repack of these
two files using `zip -X -j`. The build uses no network or system SQLite.

Source ID from the header

```
2026-10-16 14:45:20 555e07ef33f69a0957d24d8e555b702464a131d6f1607f4c3c1e4551e8e6ca76
```

SHA-256 checksums

```
99718d2e19077c97bc2a5b6482fab90e0ed2e8404819ebe044d9c29494e792f9  sqlite-3540100.zip
0c657666d819f261cc4007526ad57e1669de9949df7a8ea847aa284a2bf0ee52  sqlite3.c
d6c84557261893439b341d2e6c35187ae3ea24fbfd843ad94616f72d89242b8c  sqlite3.h
```

The compiler process is single threaded. SQLite uses standard C allocation
even on macOS. Extension loading, double-quoted string literals, compiler
intrinsics and global memory statistics are disabled. See the Makefile.
