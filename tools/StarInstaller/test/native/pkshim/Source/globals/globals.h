// Stand-in for the tree's Source/globals/globals.h (the generated Game.exe global data header) when
// pkware.cpp builds the PKWARE DCL for the test (found first on the include path). implode.cpp uses
// one global from it: the address after its 256-entry gaPKWARE_DistCodeTable, where Game.exe puts
// the library's copyright string, as the end of the loop that copies the table (ASCII mode only).
// It is the end of that table.
#pragma once
#define s_PKWARE_Data_Compression_Library_f_0074be60 (gaPKWARE_DistCodeTable + 256)
