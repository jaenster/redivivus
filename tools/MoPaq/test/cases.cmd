@echo off
rem cases.cmd - every comparison case, run once with the original tools and once with the rebuilt ones.
rem run.sh lays the stage out and calls this from the stage directory (under wine or on Windows):
rem   bin\orig\*.exe, bin\ours\*.exe   the two builds under the same names
rem   bin\ours64\mpqcmp.exe           optional x64 rebuild of mpqcmp: when present, the rebuilt side of
rem                                    every mpqcmp case runs it (the originals are x64)
rem   work\orig, work\ours             one side each: in\ big\ cfg\ testsig\ intl\ (inputs), out\ x\ log\ (results)
rem   arch\                            what the reader cases read: the original mopaq's archives
rem   real\                            optional read-only Blizzard archives (Patch_D2.mpq, d2data.mpq, ...)
rem A case leaves log\<case>.out, .err, .rc on each side, plus whatever it wrote into out\ or x\<case>\.
rem compare.ts compares the two sides. Arguments go through the variable A, so they can hold quotes.
setlocal
cd /d "%~dp0"
set "ROOT=%CD%"
set "ARCH=%ROOT%\arch"
set "REAL=%ROOT%\real"
for %%S in (orig ours) do (
  for %%D in (out x log fr) do if not exist "work\%%S\%%D" mkdir "work\%%S\%%D"
)
if not exist arch mkdir arch

rem ---------------------------------------------------------------- banners and help
set "A=" & call :w h_mopaq mopaq
set "A=-?" & call :w h_mopaq_help mopaq
set "A=-h" & call :w h_modump modump
set "A=" & call :w h_mocheck mocheck
set "A=" & call :w h_moextract moextract
set "A=" & call :w h_mounpaq mounpaq
set "A=-h" & call :w h_mpqcmp mpqcmp
set "A=-h" & call :w h_mpqcrc mpqcrc
set "A=" & call :w h_sig Signature

rem ---------------------------------------------------------------- mopaq: one archive per case
set "A=out\w01 in\a.txt" & call :w w01_default mopaq
set "A=out\w02.mpq in\*" & call :w w02_wildcard mopaq
set "A=-R out\w03.mpq in\*" & call :w w03_recurse mopaq
set "A=-r -R out\w04.mpq in\*" & call :w w04_paths_recurse mopaq
set "A=-r out\w05.mpq in\sub\deep\b2.txt in\a.txt" & call :w w05_paths mopaq
set "A=-Z out\w06.mpq in\*" & call :w w06_zlib mopaq
set "A=-c- out\w07.mpq in\*" & call :w w07_nocomp mopaq
set "A=-e- out\w08.mpq in\*" & call :w w08_noenc mopaq
set "A=-x- out\w09.mpq in\*" & call :w w09_noattrib mopaq
set "A=-b- out\w10.mpq in\*" & call :w w10_nodatetime mopaq
set "A=-l- out\w11.mpq in\*" & call :w w11_nolist mopaq
set "A=-C out\w12.mpq in\*" & call :w w12_compat mopaq
set "A=-z0 out\w13.mpq in\*.wav in\sub\deep\c.wav" & call :w w13_wav0 mopaq
set "A=-z1 out\w14.mpq in\*.wav" & call :w w14_wav1 mopaq
set "A=-z3 out\w15.mpq in\*.wav" & call :w w15_wav3 mopaq
set "A=-Z -z2 out\w16.mpq in\*.wav" & call :w w16_zlib_wav2 mopaq
set "A=-z1 in\tone16m.wav -z3 out\w17.mpq in\tone8s.wav" & call :w w17_wav_mixed mopaq
set "A=-c-.txt -e+.bin -c+.jpg -e-.wav out\w18.mpq in\*" & call :w w18_ext_flags mopaq
set "A=-h16 out\w19.mpq in\*" & call :w w19_hash16 mopaq
set "A=-h4096 out\w20.mpq in\*" & call :w w20_hash4096 mopaq
set "A=out\w21.mpq -L1031 in\a.txt -L0 in\text60k.txt -L1036 in\a.txt" & call :w w21_locale mopaq
set "A=-Z -O1 out\w22.mpq in\*" & call :w w22_zlib_size mopaq
set "A=-Z -O2 out\w23.mpq in\*" & call :w w23_zlib_speed mopaq
set "A=-P512 out\w24.mpq in\*" & call :w w24_pad mopaq
set "A=-pin\pic.jpg out\w25.mpq in\a.txt in\text60k.txt" & call :w w25_prepend mopaq
set "A=-ocfg\order.txt out\w26.mpq in\*" & call :w w26_order mopaq
set "A=-ncfg\links.txt out\w27.mpq in\*" & call :w w27_hardlink mopaq
set "A=@cfg\resp.rsp" & call :w w28_respfile mopaq
rem add, delete, compact
set "A=out\w29.mpq in\a.txt" & call :w w29a_create mopaq
set "A=-a out\w29.mpq in\text60k.txt in\rand70k.bin" & call :w w29b_add mopaq
set "A=-d out\w29.mpq rand70k.bin" & call :w w29c_delete mopaq
set "A=-t out\w29.mpq" & call :w w29d_compact mopaq
rem freshen: a file changes between the two runs
set "C=copy /y in\a.txt fr\f.txt" & call :both
set "C=copy /y in\text60k.txt fr\g.txt" & call :both
set "A=-b- out\w31.mpq fr\*" & call :w w31a_create mopaq
set "C=copy /y cfg\v2.txt fr\f.txt" & call :both
set "A=-b- -fc out\w31.mpq fr\*" & call :w w31b_freshen_crc mopaq
set "A=-b- -ff out\w31.mpq fr\*" & call :w w31c_freshen_time mopaq
set "A=-b- -f out\w31.mpq fr\*" & call :w w31d_freshen mopaq
set "A=-q out\w32.mpq in\*" & call :w w32_quiet mopaq
set "A=-v out\w33.mpq in\*" & call :w w33_verbose mopaq
set "A=out\w34.mpq big\big.bin in\a.txt" & call :w w34_big mopaq
set "A=-Z out\w35.mpq big\big.bin" & call :w w35_big_zlib mopaq
set "A=-stestsig\mpqsign.blob out\w36.mpq in\*" & call :w w36_signed mopaq
rem tampered: the signed archive with a file added afterwards, so its signature no longer covers it
set "C=copy /y out\w36.mpq out\w36t.mpq" & call :both
set "A=-a out\w36t.mpq cfg\v2.txt" & call :w w36t_tamper mopaq
set "A=-e- -c- out\w37.mpq in\*" & call :w w37_raw mopaq
set "A=-r -R -Z -e- out\w38.mpq in\*" & call :w w38_paths_zlib_noenc mopaq
rem nested archives: the inner ones are the original's w01 and w06, so both sides nest the same bytes and file times
if not exist work\orig\nest mkdir work\orig\nest
if not exist work\ours\nest mkdir work\ours\nest
for %%S in (orig ours) do copy /y work\orig\out\w01.MPQ work\%%S\nest\inner1.mpq >nul
for %%S in (orig ours) do copy /y work\orig\out\w06.mpq work\%%S\nest\inner2.mpq >nul
set "A=out\w39.mpq nest\inner1.mpq in\a.txt" & call :w w39_nested_mpq mopaq
set "A=out\w40.mpq nest\inner2.mpq in\a.txt" & call :w w40_nested_mpq2 mopaq
rem a non-ASCII name (UTF-8 on the command line, stored as given)
set "A=out\w43.mpq intl\*" & call :w w43_non_ascii mopaq
set "A=-v out\w44.mpq in\a.txt intl\*" & call :w w44_non_ascii_verbose mopaq
set "A=-Z -x- -b- -l- out\w41.mpq in\* big\big.bin" & call :w w41_combo mopaq
set "A=out\w42.mpq in\nothere.txt" & call :w w42_missing_input mopaq
set "A=-d out\w42b.mpq a.txt" & call :w w42b_delete_no_archive mopaq

rem the reader cases read the original mopaq's archives, so both builds read the same bytes
for %%F in (work\orig\out\*.mpq) do copy /y "%%F" arch\ >nul

rem ---------------------------------------------------------------- readers on each archive
for %%M in (w02 w03 w04 w05 w06 w07 w08 w09 w11 w12 w13 w14 w15 w18 w19 w21 w24 w25 w26 w27 w28 w29 w31 w34 w35 w36 w36t w38 w39 w41 w43) do call :readers %%M
rem mpqcmp: equal, different, nested, options
set "A=%ARCH%\w02.mpq %ARCH%\w02.mpq" & call :w c01_equal mpqcmp
set "A=%ARCH%\w02.mpq %ARCH%\w06.mpq" & call :w c02_zlib mpqcmp
set "A=%ARCH%\w02.mpq %ARCH%\w03.mpq" & call :w c03_recurse mpqcmp
set "A=%ARCH%\w02.mpq %ARCH%\w11.mpq" & call :w c04_nolist mpqcmp
set "A=-c- %ARCH%\w02.mpq %ARCH%\w07.mpq" & call :w c05_nocrc mpqcmp
set "A=-d- %ARCH%\w02.mpq %ARCH%\w08.mpq" & call :w c06_nodiff mpqcmp
set "A=-o %ARCH%\w02.mpq %ARCH%\w18.mpq" & call :w c07_obese mpqcmp
set "A=-v %ARCH%\w03.mpq %ARCH%\w04.mpq" & call :w c08_verbose mpqcmp
set "A=%ARCH%\w39.mpq %ARCH%\w40.mpq" & call :w c09_nested mpqcmp
set "A=-r- %ARCH%\w39.mpq %ARCH%\w40.mpq" & call :w c10_nested_norec mpqcmp
set "A=-l cfg\list.txt %ARCH%\w02.mpq %ARCH%\w29.mpq" & call :w c11_listfile mpqcmp
set "A=%ARCH%\w36.mpq %ARCH%\w36t.mpq" & call :w c12_tampered mpqcmp
rem modump options
set "A=-d0 %ARCH%\w02.mpq" & call :w d01_d0 modump
set "A=-d1 %ARCH%\w02.mpq" & call :w d02_d1 modump
set "A=-d2 %ARCH%\w06.mpq" & call :w d03_d2 modump
set "A=-d3 %ARCH%\w12.mpq" & call :w d04_d3 modump
set "A=-d4 %ARCH%\w13.mpq" & call :w d05_d4 modump
set "A=-v %ARCH%\w04.mpq" & call :w d06_verbose modump
set "A=-r %ARCH%\w39.mpq" & call :w d07_recursive modump
set "A=-x-hb %ARCH%\w02.mpq" & call :w d08_no_hash_block modump
set "A=-x-a+f %ARCH%\w21.mpq" & call :w d09_files_only modump
set "A=-l cfg\list.txt %ARCH%\w11.mpq" & call :w d10_ext_listfile modump
rem mounpaq: named files, locales, compressed data, verify
set "A=%ARCH%\w02.mpq a.txt text60k.txt rand70k.bin empty.dat sector4096.bin" & call :x u01_named mounpaq
set "A=-v %ARCH%\w13.mpq tone16m.wav tone8s.wav c.wav" & call :x u02_verify_wav mounpaq
set "A=-c %ARCH%\w06.mpq text60k.txt rand70k.bin" & call :x u03_compressed mounpaq
set "A=-l1031 %ARCH%\w21.mpq a.txt -l1036 a.txt -l0 text60k.txt" & call :x u04_locale mounpaq
set "A=-q %ARCH%\w04.mpq in\sub\deep\b2.txt in/sub/deep/b2.txt in\a.txt" & call :x u05_paths mounpaq
set "A=%ARCH%\w34.mpq big.bin" & call :x u06_big mounpaq
set "A=%ARCH%\w02.mpq nothere.txt" & call :x u07_missing mounpaq
set "A=%ARCH%\w27.mpq alias.txt alias2.txt" & call :x u08_hardlinks mounpaq
rem which spelling of a nested name each Storm finds. mopaq stores / (w03: sub/a1.txt from the wildcard,
rem w05: in/sub/deep/b2.txt from -r). A name it finds fails later, at creating the file, because the
rem directory does not exist: "unable to create file" means found, "Unable to open file" means not found
set "A=%ARCH%\w03.mpq sub/a1.txt" & call :x u09_slash_name_slash mounpaq
set "A=%ARCH%\w03.mpq sub\a1.txt" & call :x u10_slash_name_backslash mounpaq
set "A=%ARCH%\w05.mpq in/sub/deep/b2.txt" & call :x u11_backslash_name_slash mounpaq
set "A=%ARCH%\w05.mpq in\sub\deep\b2.txt" & call :x u12_backslash_name_backslash mounpaq
rem moextract with an external listfile
set "A=%ARCH%\w11.mpq ..\..\cfg\list.txt" & call :x e01_ext_listfile moextract
set "A=-v %ARCH%\w02.mpq" & call :x e02_verify_flag_first moextract
set "A=%ARCH%\w02.mpq -v" & call :x e03_verify_flag_last moextract

rem ---------------------------------------------------------------- real Blizzard archives (read-only)
for %%R in (Patch_D2 d2data ver-IX86-1) do if exist "real\%%R.mpq" call :real %%R
if exist real\d2data.mpq if exist real\Patch_D2.mpq (
  set "A=-l cfg\d2list.txt %REAL%\d2data.mpq %REAL%\Patch_D2.mpq" & call :w b_cmp_d2data_patch mpqcmp
)
rem the same question for a Blizzard archive, whose names are stored with backslashes
if exist real\Patch_D2.mpq (
  set "A=%REAL%\Patch_D2.mpq data\global\excel\armor.txt" & call :x u13_blizzard_name_backslash mounpaq
  set "A=%REAL%\Patch_D2.mpq data/global/excel/armor.txt" & call :x u14_blizzard_name_slash mounpaq
)

rem ---------------------------------------------------------------- Signature
set "A=Random 256" & call :w s01_random Signature
set "A=MakeKey 512 out\made512.bin" & call :w s02_makekey512 Signature
set "A=MakeKey 1024 out\made1024.bin" & call :w s03_makekey1024 Signature
set "A=MakePublic testsig\sig512.bin out\sig.pub" & call :w s04_makepublic Signature
set "A=Export testsig\sig512.bin out\sig_export.h" & call :w s05_export Signature
set "C=copy /y in\rand70k.bin out\map.w3x" & call :both
set "A=GetHash out\map.w3x testsig\sig512.bin" & call :w s06_gethash Signature
set "A=GetHash out\map.w3x testsig\sig512.bin --noname" & call :w s07_gethash_noname Signature
set "A=GetHash out\map.w3x testsig\sig512.bin --name=Maps\Test.w3x" & call :w s08_gethash_name Signature
set "A=GetHash out\map.w3x testsig\sig512.bin --bogus" & call :w s09_gethash_badopt Signature
set "A=EncryptRSA 0123456789ABCDEF testsig\sig512.bin" & call :w s10_encrypt Signature
set "A=Sign out\map.w3x testsig\sig512.bin" & call :w s11_sign Signature
set "A=Verify out\map.w3x testsig\sig512.bin" & call :w s12_verify Signature
set "C=copy /y in\text60k.txt out\named.w3x" & call :both
set "A=Sign out\named.w3x testsig\sig512.bin --name=Maps\Named.w3x" & call :w s13_sign_name Signature
set "A=Verify out\named.w3x testsig\sig512.bin --name=Maps\Named.w3x" & call :w s14_verify_name Signature
set "A=Verify out\named.w3x testsig\sig512.bin" & call :w s15_verify_wrongname Signature
set "C=copy /y in\a.txt out\noname.w3x" & call :both
set "A=Sign out\noname.w3x testsig\sig512.bin --noname" & call :w s16_sign_noname Signature
set "A=Verify out\noname.w3x testsig\sig512.bin --noname" & call :w s17_verify_noname Signature
rem SignAppend: the hash of a file, encrypted with the key, appended (the original's output feeds both)
set "C=copy /y in\text60k.txt out\app.w3x" & call :both
set "A=GetHash out\app.w3x testsig\sig512.bin" & call :w s18_gethash_app Signature
set "HASH="
for /f "usebackq delims=" %%h in ("work\orig\log\s18_gethash_app.out") do set "HASH=%%h"
set "A=EncryptRSA %HASH% testsig\sig512.bin" & call :w s19_encrypt_hash Signature
set "ENC="
for /f "usebackq delims=" %%h in ("work\orig\log\s19_encrypt_hash.out") do set "ENC=%%h"
set "A=SignAppend %ENC% out\app.w3x" & call :w s20_signappend Signature
set "A=Verify out\app.w3x testsig\sig512.bin" & call :w s21_verify_appended Signature
rem cross-verification: each build verifies what the other signed, and signs with the key the other made
copy /y work\orig\out\map.w3x arch\signed_by_orig.w3x >nul
copy /y work\ours\out\map.w3x arch\signed_by_ours.w3x >nul
set "A=Verify %ARCH%\signed_by_orig.w3x testsig\sig512.bin --name=out\map.w3x" & call :w s22_verify_orig_signed Signature
set "A=Verify %ARCH%\signed_by_ours.w3x testsig\sig512.bin --name=out\map.w3x" & call :w s23_verify_ours_signed Signature
copy /y arch\signed_by_orig.w3x arch\tampered.w3x >nul
>>arch\tampered.w3x echo x
set "A=Verify %ARCH%\tampered.w3x testsig\sig512.bin --name=out\map.w3x" & call :w s24_verify_tampered Signature
if exist work\orig\out\made512.bin copy /y work\orig\out\made512.bin arch\made_by_orig.bin >nul
if exist work\ours\out\made512.bin copy /y work\ours\out\made512.bin arch\made_by_ours.bin >nul
set "C=copy /y in\a.txt out\k1.w3x" & call :both
set "C=copy /y in\a.txt out\k2.w3x" & call :both
set "A=Sign out\k1.w3x %ARCH%\made_by_orig.bin" & call :w s25_sign_origkey Signature
set "A=Sign out\k2.w3x %ARCH%\made_by_ours.bin" & call :w s26_sign_ourskey Signature
copy /y work\orig\out\k2.w3x arch\k2_orig.w3x >nul
copy /y work\ours\out\k1.w3x arch\k1_ours.w3x >nul
set "A=Verify %ARCH%\k1_ours.w3x %ARCH%\made_by_orig.bin --name=out\k1.w3x" & call :w s27_verify_k1_ours Signature
set "A=Verify %ARCH%\k2_orig.w3x %ARCH%\made_by_ours.bin --name=out\k2.w3x" & call :w s28_verify_k2_orig Signature
set "A=MakePublic %ARCH%\made_by_ours.bin out\made_by_ours.pub" & call :w s29_makepublic_ourskey Signature
set "A=Bogus" & call :w s30_bad_action Signature
goto :eof

rem ================================================================ subroutines
:readers
set "A=%ARCH%\%1.mpq" & call :w r_%1_modump modump
set "A=-s %ARCH%\%1.mpq" & call :w r_%1_modump_s modump
set "A=%ARCH%\%1.mpq in\*" & call :w r_%1_mocheck mocheck
set "A=%ARCH%\%1.mpq" & call :w r_%1_mpqcrc mpqcrc
set "A=%ARCH%\%1.mpq" & call :x r_%1_moextract moextract
goto :eof

:real
set "A=-s %REAL%\%1.mpq" & call :w b_%1_modump_s modump
set "A=-x-f %REAL%\%1.mpq" & call :w b_%1_modump_tables modump
set "A=%REAL%\%1.mpq cfg\d2list.txt" & call :w b_%1_mocheck mocheck
set "A=-l cfg\d2list.txt %REAL%\%1.mpq %REAL%\%1.mpq" & call :w b_%1_mpqcmp_self mpqcmp
set "A=%REAL%\%1.mpq ..\..\cfg\d2list.txt" & call :x b_%1_moextract moextract
goto :eof

rem :w <case> <tool>  run in the side's root (work\<side>)
:w
call :side orig %1 %2 .
call :side ours %1 %2 .
goto :eof

rem :x <case> <tool>  run in an empty directory, work\<side>\x\<case>
:x
call :side orig %1 %2 x
call :side ours %1 %2 x
goto :eof

:side
pushd "%ROOT%\work\%1"
if "%4"=="x" (
  if not exist "x\%2" mkdir "x\%2"
  cd "x\%2"
)
set "EXE=%ROOT%\bin\%1\%3.exe"
if "%1"=="ours" if "%3"=="mpqcmp" if exist "%ROOT%\bin\ours64\mpqcmp.exe" set "EXE=%ROOT%\bin\ours64\mpqcmp.exe"
"%EXE%" %A% >"%ROOT%\work\%1\log\%2.out" 2>"%ROOT%\work\%1\log\%2.err" <nul
>"%ROOT%\work\%1\log\%2.rc" echo %ERRORLEVEL%
popd
goto :eof

rem :both  run the command in C in each side's root
:both
pushd "%ROOT%\work\orig"
%C% >nul
popd
pushd "%ROOT%\work\ours"
%C% >nul
popd
goto :eof
