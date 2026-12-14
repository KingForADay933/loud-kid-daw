# SQLite

`sqlite3.c` and `sqlite3.h` are the SQLite 3.50.4 amalgamation, which is in the public domain
(https://sqlite.org/copyright.html), so it sits fine inside an AGPLv3 program.

Made from the official source mirror, https://github.com/sqlite/sqlite at tag `version-3.50.4`:

    ./configure --disable-tcl && make sqlite3.c

Campus uses it for the sound browser's library index (Spec 20). To update, regenerate both
files from a newer release tag the same way and change the version here and in CMakeLists.txt.
