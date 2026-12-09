// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// bc's program entry: the tool defines bcMain; wmain (compat/bc.cpp) converts the arguments to UTF-8
// and calls it.
#pragma once

int bcMain(int argc, char *argv[]);
