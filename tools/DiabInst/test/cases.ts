// The cases: each one is a driver step file (see drive.c) plus the disc it runs from and whether the
// uninstall cross-check follows. `test` = the test disc (SETUP.MPQ with the CD-key prompt replaced by
// fixed fake values, see README.md); `retail` = the discs exactly as shipped.
export type Case = { name: string; disc: 'retail' | 'test'; uninstall: boolean; steps: string; why: string };

// main screen -> "Install Diablo II" -> the size screen -> one size -> the licence
const start = (size: 's' | 'm' | 'u') => `
main "Diablo II Setup" 60000
sleep 1500
key i
sleep 1000
key ${size}
dialog "License Agreement" 30000
press 1
gone 10000
`;

// the directory dialog, the desktop question, the copy (with disc changes answered by the driver),
// the video test (a separate program, D2VidTst.exe: cancelled), the readme question (always No:
// Yes would start a browser), back on the main screen, Exit
const install = (desktop: 'yes' | 'no') => `
dialog "choose install directory" 30000
text 2000 C:\\D2Install
press 1
gone 10000
dialog "Desktop Shortcut?" 120000
press ${desktop === 'yes' ? 6 : 7}
gone 10000
dialog "Video Test" 900000
press 2
gone 30000
dialog "View ReadMe?" 60000
press 7
gone 10000
idle 60000
sleep 1500
key x
end 60000
`;

export const CASES: Case[] = [
  {
    name: 'cdkey-dialog',
    disc: 'retail',
    uninstall: false,
    why: 'the shipped CD-key dialog with fake input: empty name, a short key, a 16-character fake key; each rejection dialog is recorded, then Cancel, back, Exit',
    steps: start('s') + `
dialog "CD-key" 30000
press 1
dialog "Invalid Name" 10000
press 1
gone 10000
dialog "CD-key" 10000
text 2010 TESTNAME
text 2006 AAAA
press 1
dialog "Invalid CD-Key" 10000
press 1
gone 10000
dialog "CD-key" 10000
text 2006 AAAA
text 2007 AAAA
text 2009 AAAA
text 2012 AAAA
press 1
dialog "Invalid CD-Key" 10000
press 1
gone 10000
dialog "CD-key" 10000
press 2
gone 10000
idle 30000
sleep 1500
dump
key f
sleep 1500
key x
end 60000
`,
  },
  { name: 'single-nodesk', disc: 'test', uninstall: true, why: 'Single Player install, no desktop shortcut, then uninstall', steps: start('s') + install('no') },
  { name: 'single-desk', disc: 'test', uninstall: true, why: 'Single Player install with the desktop shortcut, then uninstall', steps: start('s') + install('yes') },
  { name: 'multi', disc: 'test', uninstall: true, why: 'Multiplayer install (d2char.mpq from the Play disc: two disc changes)', steps: start('m') + install('no') },
  { name: 'full', disc: 'test', uninstall: true, why: 'Full install (d2char.mpq from Play, d2video.mpq from Cinematics)', steps: start('u') + install('yes') },
];
