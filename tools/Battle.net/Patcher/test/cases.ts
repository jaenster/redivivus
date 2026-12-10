// The cases. Each one starts from a clone of the 1.00 install prefix (install100.ts), may change the
// install first (`prep`), then does one or more runs, and is captured once at the end.
//
// A run is one of two kinds:
//   patch     the patch executable, as a user starts it: the side's Prepatch stub (padded with zeros
//             to a multiple of 512 bytes) with the archive appended, in C:\patch, started with the
//             command line "C:\patch\<name>.exe" in C:\patch. The stub extracts BNUpdate.exe and
//             Patch.txt into the install directory and starts the BNUpdate.exe IN THE ARCHIVE: with
//             the original archive that is the original BNUpdate, whatever the side.
//   bnupdate  the side's BNUpdate.exe on its own, started exactly the way the stub starts it
//             (README.md, "The launch contract"): BNUpdate.exe and the archive's Patch.txt in
//             C:\D2Install, the patch executable (ORIGINAL stub + the archive) in C:\patch, the
//             HKCU\Software\Battle.net\Patch values the stub writes, then CreateProcessA(NULL,
//             "C:\D2Install\BNUpdate", ..., NORMAL_PRIORITY_CLASS, NULL, "C:\D2Install").
// `archive` names a test archive run.sh makes in the stage (archives.ts): 110 and 114d are the
// shipped ones, carved from D2Patch_110.exe and D2Patch_114d.exe; lod110 is carved from
// LODPatch_110.exe and runs behind the side's Lord of Destruction stub, as LODPatch_110.exe (lod114d
// the same from LODPatch_114d.exe); the others are edits of 110. A bnupdate run of a lod archive gets
// the LoD stub's launch values (SrcData d2exp.mpq;d2char.mpq) and the original LoD stub.
export type Run = { kind: 'patch' | 'bnupdate'; archive: string; rules?: string };
// `base` lod107: the case starts from the Lord of Destruction 1.07 fixture (PATCHER_LOD107, README.md
// "The Lord of Destruction 1.07 install") instead of the 1.00 install; without the fixture the case is skipped.
export type Case = { name: string; why: string; base?: 'lod107'; prep?: 'game107' | 'lodexp'; runs: Run[] };

// the driver's rules for every run (drive.c): the registry the updater is started with, the game the
// updater starts when it is done (recorded, then terminated: it must not run), the time limits
export const BASE_RULES = `
regsnap BNUpdate.exe HKCU\\Software\\Battle.net\\Patch
kill "Diablo II.exe"
kill Game.exe
first 30000
quiet 3000
limit 600000
`;

// the values the stub writes before it starts BNUpdate (recorded from the original stub, 0x401d80
// region; the prepatch-unpack case compares them on every run), for archive `name`
export const launchValues = (exeName: string, lod = false) => [
  ['DstData', 1, 'C:\\D2Install\\Patch_D2.mpq\0'],
  ['KeepFiles', 4, '\x01\0\0\0'],
  ['Launcher', 1, 'C:\\D2Install\\Diablo II.exe\0'],
  ['Patches', 7, `C:\\patch\\${exeName}\0\0`],
  // the LoD stub's (recorded by lod-unpack-110)
  ['SrcData', 1, lod ? 'C:\\D2Install\\d2exp.mpq;C:\\D2Install\\d2char.mpq\0' : 'C:\\D2Install\\d2data.mpq;C:\\D2Install\\d2sfx.mpq\0'],
] as const;

export const CASES: Case[] = [
  { name: 'apply-110', why: 'the 1.10 patch on the 1.00 install, end to end: stub, then the original BNUpdate from the archive', runs: [{ kind: 'patch', archive: '110' }] },
  { name: 'apply-110-bnupdate', why: 'the same patch through the side\'s BNUpdate alone, started as the stub starts it', runs: [{ kind: 'bnupdate', archive: '110' }] },
  { name: 'apply-114d', why: 'the 1.14d patch on the 1.00 install, end to end (catch-all from 1.00; deletes the loose DLLs, SetUninstall in the install directory)', runs: [{ kind: 'patch', archive: '114d' }] },
  { name: 'apply-114d-bnupdate', why: 'the 1.14d patch through the side\'s BNUpdate alone', runs: [{ kind: 'bnupdate', archive: '114d' }] },
  { name: 'twice-110', why: 'wrong version: the 1.10 patch, then the 1.10 patch again on the patched tree (Game.exe is 1.10 now)', runs: [{ kind: 'patch', archive: '110' }, { kind: 'patch', archive: '110' }] },
  { name: 'twice-110-bnupdate', why: 'wrong version through the side\'s BNUpdate: the first run end to end with the original, the second the side\'s BNUpdate alone', runs: [{ kind: 'patch', archive: '110' }, { kind: 'bnupdate', archive: '110' }] },
  { name: 'game107-110', why: 'wrong version: Game.exe replaced by a 1.07 one (file version 1.0.7.x, which patch.cmd excludes)', prep: 'game107', runs: [{ kind: 'patch', archive: '110' }] },
  { name: 'game107-110-bnupdate', why: 'the same through the side\'s BNUpdate alone', prep: 'game107', runs: [{ kind: 'bnupdate', archive: '110' }] },
  { name: 'corrupt-flip', why: 'one byte of patch.cmd\'s stored data flipped: the weak signature no longer matches, the stub refuses the archive', runs: [{ kind: 'patch', archive: '110-flip' }] },
  { name: 'corrupt-flip-bnupdate', why: 'the same archive given to the side\'s BNUpdate alone', runs: [{ kind: 'bnupdate', archive: '110-flip' }] },
  { name: 'corrupt-nosig', why: 'the (signature) entry deleted from the hash table: an unsigned archive, refused too', runs: [{ kind: 'patch', archive: '110-nosig' }] },
  { name: 'corrupt-nosig-bnupdate', why: 'the unsigned archive given to the side\'s BNUpdate alone', runs: [{ kind: 'bnupdate', archive: '110-nosig' }] },
  { name: 'prepatch-unpack', why: 'the stub alone: what it extracts and writes, and exactly how it starts BNUpdate; BNUpdate is terminated the moment it is noted', runs: [{ kind: 'patch', archive: '110', rules: 'kill BNUpdate.exe' }] },
  { name: 'stub-pad200', why: 'the archive 512 bytes further on (zeros between stub and archive): still found and still authenticated, so a stub of another size works once padded to 512', runs: [{ kind: 'patch', archive: '110-pad200' }] },
  { name: 'lod-mustexist-110', why: 'the Lord of Destruction 1.10 patch on the classic install: its prepatch.lst starts with "mustexist d2exp.mpq", which the classic install does not have', runs: [{ kind: 'patch', archive: 'lod110' }] },
  { name: 'lod-unpack-110', why: 'the LoD stub alone, with a d2exp.mpq placeholder in the install so that mustexist passes: its product name in the log and its SrcData (d2exp.mpq;d2char.mpq) in the Patch key; BNUpdate is terminated the moment it is noted', prep: 'lodexp', runs: [{ kind: 'patch', archive: 'lod110', rules: 'kill BNUpdate.exe' }] },
  { name: 'lod-apply-110', base: 'lod107', why: 'the LoD 1.10 patch on the LoD 1.07 install, end to end: the LoD stub, then the original BNUpdate from the archive', runs: [{ kind: 'patch', archive: 'lod110' }] },
  { name: 'lod-apply-110-bnupdate', base: 'lod107', why: 'the same through the side\'s BNUpdate alone, started as the LoD stub starts it', runs: [{ kind: 'bnupdate', archive: 'lod110' }] },
  { name: 'lod-twice-110', base: 'lod107', why: 'wrong version: the LoD 1.10 patch, then again on the patched tree (Game.exe is 1.10 now)', runs: [{ kind: 'patch', archive: 'lod110' }, { kind: 'patch', archive: 'lod110' }] },
  { name: 'lod-twice-110-bnupdate', base: 'lod107', why: 'the second run through the side\'s BNUpdate alone', runs: [{ kind: 'patch', archive: 'lod110' }, { kind: 'bnupdate', archive: 'lod110' }] },
  { name: 'lod-apply-114d', base: 'lod107', why: 'the LoD 1.14d patch on the LoD 1.07 install, end to end (its prepatch.lst also deletes the loose DLLs)', runs: [{ kind: 'patch', archive: 'lod114d' }] },
  { name: 'lod-apply-114d-bnupdate', base: 'lod107', why: 'the same through the side\'s BNUpdate alone (the stub\'s deletes do not run)', runs: [{ kind: 'bnupdate', archive: 'lod114d' }] },
  { name: 'lod-twice-114d', base: 'lod107', why: 'wrong version: the LoD 1.14d patch, then again (Game.exe is 1.14d now)', runs: [{ kind: 'patch', archive: 'lod114d' }, { kind: 'patch', archive: 'lod114d' }] },
  { name: 'lod-twice-114d-bnupdate', base: 'lod107', why: 'the second run through the side\'s BNUpdate alone', runs: [{ kind: 'patch', archive: 'lod114d' }, { kind: 'bnupdate', archive: 'lod114d' }] },
  { name: 'lod-110-114d', base: 'lod107', why: 'LoD 1.10, then LoD 1.14d on top: the 1.14d patch from a patched 1.10 tree and an existing Patch_D2.mpq', runs: [{ kind: 'patch', archive: 'lod110' }, { kind: 'patch', archive: 'lod114d' }] },
  { name: 'lod-classic110', base: 'lod107', why: 'wrong version: the classic 1.10 patch on the LoD 1.07 install (patch.cmd: FileVersionNotEqualTo 1.0.7.0)', runs: [{ kind: 'patch', archive: '110' }] },
  { name: 'lod-classic110-bnupdate', base: 'lod107', why: 'the same through the side\'s BNUpdate alone', runs: [{ kind: 'bnupdate', archive: '110' }] },
  { name: 'stub-unaligned', why: 'the archive 0x100 bytes after a 512-byte boundary: the stub does not find it (STORM_ERROR_NOT_ARCHIVE)', runs: [{ kind: 'patch', archive: '110-unaligned' }] },
];
