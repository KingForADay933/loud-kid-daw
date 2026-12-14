# SQLite 3.50.4 amalgamation (public domain: https://sqlite.org/copyright.html), for the sound
# browser's library index (Spec 20). Made from the official source mirror
# (github.com/sqlite/sqlite, tag version-3.50.4) with `./configure && make sqlite3.c`.
# Built as a small static library so the C file compiles once.
add_library(CampusSqlite STATIC sqlite3.c)
target_include_directories(CampusSqlite PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(CampusSqlite PRIVATE
    SQLITE_THREADSAFE=1
    SQLITE_DEFAULT_WAL_SYNCHRONOUS=1
    SQLITE_OMIT_LOAD_EXTENSION
    SQLITE_OMIT_DEPRECATED
    SQLITE_DQS=0)
set_target_properties(CampusSqlite PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(CampusSqlite PRIVATE /W0)
else()
    target_compile_options(CampusSqlite PRIVATE -w)
    find_package(Threads REQUIRED)
    target_link_libraries(CampusSqlite PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
endif()
