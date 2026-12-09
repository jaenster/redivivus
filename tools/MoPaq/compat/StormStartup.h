// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// The 2024 StormStartup.h made StormStaticEntryPoint the image entry (it only calls the CRT's
// wmainCRTStartup) and pulled in bc's main.win32.inl, whose wmain calls _bcMain, which converts the
// arguments to UTF-8 and calls the application's bcMain. compat/bc.cpp provides wmain and _bcMain.
#pragma once

int bcMain(int argc, char **argv);
int _bcMain();
