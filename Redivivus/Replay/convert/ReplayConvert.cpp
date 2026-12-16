// Redivivus' own code, not recovered from any Blizzard binary.
//
// redivivus_replay_convert <from> <to>: rewrites a replay log of any format the reader takes in the
// current one (Replay::ConvertLog, Redivivus/Replay/ReplayLog.h), reads it back and checks that it
// holds the same records. Prints the sizes; exits 1 when the log does not read or does not read
// back the same.
#include <stdio.h>
#include <string.h>

#include <string>

#include "Redivivus/Replay/ReplayLog.h"

int main(int argc, char ** argv) {
    if (argc != 3 || !strcmp(argv[1], argv[2])) {
        fprintf(stderr, "usage: redivivus_replay_convert <from> <to>   (two different paths)\n");
        return 2;
    }
    std::string sReport, sError;
    if (!Replay::ConvertLog(argv[1], argv[2], &sReport, &sError)) {
        fprintf(stderr, "%s\n", sError.c_str());
        remove(argv[2]);
        return 1;
    }
    fputs(sReport.c_str(), stdout);
    return 0;
}
