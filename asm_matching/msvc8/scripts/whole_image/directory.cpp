// Unpaired directory helper at 005170e7. The same search is in
// D2HellRoot.cpp's sFindMPQOnCd. VC8 chooses EAX for szText under LTCG.
namespace Storm { namespace Source { namespace SSTR {
char * __stdcall SStrChr(char * pszSrc, char c);
}}}
namespace D2Hell {
void GetModuleDirectory(char * szText) {
    GetModuleFileNameA(NULL, szText, MAX_PATH);
    szText[MAX_PATH - 1] = '\0';
    char * last = szText;
    while (*last && Storm::Source::SSTR::SStrChr(last + 1, '\\')) {
        last = Storm::Source::SSTR::SStrChr(last + 1, '\\');
    }
    *last = '\0';
}
}
