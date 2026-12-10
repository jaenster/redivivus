# DiabInst script languages

`INSTALL.EXE` is driven by two script languages, both stored in the disc's `setup.mpq` under `SetupDat\`:

- **`.vis` visual scripts** describe the setup screens: their images, the clickable items, and the events those items run. The installer starts with `SetupDat\setup.vis` and the screen `main`.
- **`.ins` install scripts** describe what an install does: files to copy, archives to fill, registry keys, shortcuts, prompts. A `.vis` event runs them.

Both languages share one reader, `CScript` (`Source/Script.cpp`), which does the tokenizing, `$(...)` and `${...}` expansion, `@` includes, and `if` blocks. Each language adds its own statements: `IScript` (`Source/IScript.cpp`) for `.ins`, `VScript` (`Source/VScript.cpp`) for `.vis`. Symbols (`Source/STable.cpp`, `Source/SymTab.cpp`) are one global table shared by every script.

This reference is taken from the reconstructed source. Bugs marked *kept* are Blizzard's and behave as described.

## The reader

### Input

- **Opening a file.** A script name is loaded from disk or from the setup archive. If that fails, the name is lowercased and looked up as a symbol, and the symbol's value is tried as the path. If that fails too, the error dialog shows string 409.
- **Characters.** `\r` is dropped everywhere. `\n` counts lines, from 1. A NUL ends the current file.
- **Includes.** At most 16 files are open at once, the main file included. The end of an included file resumes the file that included it.

### Tokens

White space is skipped before each token.

|Input|Token|
|-|-|
|end of the main file|end of file|
|`(` `)` `,` `;` `=` `{` `}`|that punctuation|
|`//`|a comment to the end of the line; skipped|
|`/` followed by anything else|"unrecognized token." (fatal)|
|`$`|an expansion; the inserted text is read next|
|`@`|an include; the included file is read next. If it does not open, a special "no include" token is returned|
|a letter, a digit, or one of `" \ . : _ - $`|a word|
|anything else|"unrecognized token."|

### Words

- A word runs over letters, digits and `" \ . : _ - $`. There are no escapes: `C:\x` needs no quoting.
- `"` toggles quoting and is not copied. Quoted and unquoted parts join: `a"b c"d` is the word `ab cd`, and `""` is an empty word.
- Inside quotes every character is taken: spaces, punctuation, `//`, `$`, and line breaks. *Kept bug:* the quoted word was meant to stop at a line end, but the end set starts with its NUL, so it does not. An unclosed quote runs on until "token too long."
- A word is at most 259 characters ("token too long.").
- Bytes of 0x80 and above are sign-extended before the character class test.

### Numbers

A number is a word. It is read as hexadecimal (`%lx`) when it is longer than two characters and its second character is `x` or `X` (`0x1F`; `1x5` takes this path too), and as decimal (`%ld`) otherwise. A leading `-` works. *Kept bug:* the range check compares against 0xffffffff, so "integer too large." never fires.

### Expansion

A `$` outside quotes, and outside a skipped block, must be followed by `(` or `{`; white space may come between. Anything else is "unexpected token.". The inserted text goes in front of the unread input and is read again, so expansions nest and join the surrounding word: `$(InstallPath)\d2sfx.mpq` is one word.

|Form|Inserts|
|-|-|
|`$(name)` with a string symbol|`"value"`, quoted so its spaces stay in one word|
|`$(name)` with an integer symbol|the value in decimal|
|`$(name)` with a screen or other object symbol|"cannot reference the specified type."|
|`$(name)` undefined|"undefined symbol (name)."|
|`${root subkey value}`, a `REG_SZ` value|`"value"`|
|`${root subkey value}`, a `REG_DWORD` value|the value in decimal|
|`${root subkey value}`, a `REG_BINARY` value|"cannot reference the specified type."|
|`${root subkey value}`, any other type|"unrecognized registry type."|
|`${root subkey value}` that cannot be read|the unquoted word `Invalid`|

- The name in `$(name)` is lowercased.
- `root` is `HKEY_CLASSES_ROOT`, `HKEY_CURRENT_CONFIG`, `HKEY_CURRENT_USER`, `HKEY_LOCAL_MACHINE` or `HKEY_USERS`, written exactly so. An unknown root, a key that does not open or a value that does not read all insert `Invalid`, which the scripts test for:

  ```
  if (Equal "Invalid" ${$(KeyMachine) $(KeyDiabloII) program}) {
  ```

- *Kept bugs:* a string symbol over 257 characters, or a registry string over 259, overruns the 260-byte token buffer.

### Includes

`@` followed directly by a file name reads that file in place: `@SetupDat\InstFirst.ins`. There is no `include` keyword. The name may itself be an expansion: `@$(Files)`. If the file does not open, a top-level script stops (FALSE), and so does a `FileBlock` that contains it.

### Statements, `if` and blocks

The reader passes each top-level token to the language's statement parser until the end of the file. A statement that returns FALSE stops the script, and the script's result is FALSE.

`if` (any case) is handled by the reader in both languages:

```
if ( [not]... test args ) { statements }
```

- There is no `else`. Blocks nest.
- When the condition is false, the block is skipped by counting `{` and `}`. While skipping, `$` and `@` are not acted on, quotes and comments are still read, a stray `/` is still fatal, and the end of the file inside the block is "unexpected token.".

### `if` conditions

The test word is lowercased; its arguments are not. Each `not` inverts the result.

|Test|Arguments|True when|
|-|-|-|
|`defined`|name|a symbol of exactly that name exists. The name is not lowercased while declared names are, so a mixed-case name never matches|
|`equal`|a b|the two words are equal, case-sensitive|
|`equali`|a b|the two words are equal, ignoring case|
|`equalvals`|n m|the two numbers are equal|
|`exists`|`file` path|the file opens on disk. A path that starts with `\` is on the install disc; the word `Invalid` is never found|
|`exists`|`afile` path|the file is in the setup archive|
|`exists`|`dir` path|the directory exists|
|`dxmin`|n|the installed DirectX version is at least n|
|`dxmax`|n|the installed DirectX version is at most n|
|`true`|-|always|
|`false`|-|never|
|`filediff`|kind path kind path|both files exist and are byte-identical (kind is `file` or `afile`)|
|`filever`|path version|the file's version, formatted `a.b.c.d`, equals the string|
|`prompt`|-|not supported: always "unexpected token."|

Any other test, or another kind after `exists`, is "unexpected token.".

### Symbols

|Type|Value|Declared by|
|-|-|-|
|string|text|`String` in `.ins`; `Prompt`; the predefined symbols|
|integer|a 32-bit number|`DWord` in `.ins`|
|button, text, item, screen|`.vis` objects|`screen` and the `default` block in `.vis`|

- Names are lowercased when they are declared, set, assigned, incremented or expanded. The lookup itself is case-sensitive.
- Declaring an existing symbol again with the same type replaces its value; with a different type it is "Redeclaration of symbol %s using differing type.".
- The `.vis` `assign` and `inc` actions only change symbols that already exist; an undefined name is "undefined symbol (name).". `inc` works only on integers.

### Errors

Every reader error is fatal. The message is "Error in script file %s, line %d: %s", or "Error in script file (location unknown): %s". The texts:

- "unexpected token."
- "token too long."
- "unrecognized token." (also used for an unknown registry root in a `RegBlock` and in `.vis` registry conditions)
- "integer too large."
- "undefined symbol (%s)."
- "cannot reference the specified type."
- "unrecognized symbol type."
- "unrecognized registry type."
- "unable to open file (%s)."

## The `.ins` install script

### How a script runs

The commands do not change the system as they are read. Each one turns the change it will make into an undo record and queues it. Only the `.vis` action `install` then runs `Install`, which:

1. fails with message 806, and undoes everything, when the script set no `UninstallFile`;
2. shows the progress dialog, which applies every record in order on a worker thread (copies, archive adds, directories, shortcuts, registry);
3. writes the undo file that the uninstaller reads.

If the copy fails or is cancelled, what was applied is undone. A script run by the `iscript` action or condition queues records that are never applied.

The commands marked *immediate* below act at once and queue nothing.

The command word and the modifiers are lowercased before they are compared, so `FileBlock`, `fileblock` and `FILEBLOCK` are the same. Registry root names are not lowercased.

### Commands

|Command|Form|Kind|
|-|-|-|
|`String`|`String name = value;`|declaration|
|`DWord`|`DWord name = number;`|declaration|
|`FileBlock`|`FileBlock src = dest [modifiers] { files }`|queued|
|`Link`|`Link path = target [args...];`|queued|
|`MoveFile`|`MoveFile from to;`|queued|
|`DeleteFile`|`DeleteFile path;`|queued|
|`ControlFlag`|`ControlFlag nop\|canceloff\|critical\|noncritical;`|queued|
|`RegBlock`|`RegBlock ROOT key [modifiers] { values }`|queued|
|`Prompt`|`Prompt kind ...;`|immediate|
|`UninstallFile`|`UninstallFile path;`|immediate|
|`Install`|`Install DirectX;`|immediate|
|`Exec`|`Exec dir program [args];`|immediate|
|`RegSet`|`RegSet ROOT key name value;`|immediate, not undone|
|`Browse`|`Browse document;`|immediate|
|`Fail`|`Fail [message [caption]];`|immediate|

Any other word is "unexpected token.".

### String and DWord

`String name = value;` defines a string symbol from one word. `DWord name = number;` defines an integer symbol. Expansion applies to the value:

```
String CDkeyMPQ			= "d2sfx.mpq";
String DiabloIIMenu		= $(ProgMenu)\$(DiabloII);
```

### FileBlock

```
FileBlock src = dest [blockmods] { name | (name filemods) ... }
```

Each file is `src\name`, copied to `dest\name`. With `creatempq`, `dest` is an MPQ archive and each file becomes member `name` of it.

```
FileBlock $(Build) = $(InstallPath)\$(CDkeyMPQ) creatempq archived {
	(data\global\sfx\cursor\wavindx.wav    EncryptKey  $(DiabloIICDKey))
	(data\global\sfx\cursor\curindx.wav    EncryptKey  $(DiabloIICDName))
}
```

|Modifier|Flag|Block|File|Meaning|
|-|-|-|-|-|
|`persistent`|0x1|yes|yes|not written to the undo file, so never uninstalled|
|`archived`|0x2|yes|yes|the source is a file in the setup archive|
|`created`|0x4|yes|yes|recorded for the uninstaller only; nothing is copied|
|`link`|0x8|yes|yes|accepted and passed on|
|`creatempq`|0x10|yes|-|`dest` is an archive; its files get flag 0x20 (into the archive)|
|`encryptkey <string>`|0x40|-|yes|the member's data is the string itself, encrypted with the fixed password|
|`encryptfile <password>`|0x80|-|yes|the file's data is encrypted with the password|
|`system`|0x100|yes|yes|a system file that may be in use; replaced at the next restart if needed, and kept on uninstall|
|`killonreboot`|0x400|yes|yes|deleted at the next restart|
|`mpqraw`|0x800|yes|yes|added to the archive uncompressed and unencrypted (flags 0x1 instead of 0x30201)|
|`volume <disk>`|0x4000|-|yes|the disc the file is on, as `<name>_<number>`, e.g. `Install_260`. The name picks the disc to ask for (it contains `Install`, `Play` or `Cinematics`); the number is read but not used|

- Each file gets the block's flags, with `creatempq` turned into 0x20 and masked by 0x7fef, plus its own modifiers. Of `encryptkey`, `encryptfile` and `volume`, the last one written supplies the argument.
- Queued: the destination's directories (parents first; under the Windows directory an existing directory stops the walk), the archive itself for `creatempq`, then one record per file.
- An `@include` inside the block that does not open stops the script.
- *Kept bug:* the block's own flags keep `creatempq`; only its files' copy is cleared.

### Link

```
Link $(DiabloIIMenu)\$(DiabloII)	= $(InstallPath)\$(DiabloIIExe);
```

`Link path = target [args...];` queues a shortcut at `path` (and its parent directories). Every token up to `;` is an argument, joined with spaces. Applying it writes a `.lnk`, a `.pif` for a batch file on Windows 9x, or an Internet shortcut for an `http://` target. *Kept bugs:* the argument buffer is unbounded, and a `Link` without its `;` loops at the end of the file.

### MoveFile and DeleteFile

`MoveFile from to;` (no `=`) queues a move, and the target's parent directories. `DeleteFile path;` is a move to nowhere: applying it deletes the file, and it is not written to the undo file.

### ControlFlag

`ControlFlag word;` queues a control record. Applied in order with the others, it changes how the rest of the copy behaves:

|Word|Code|Effect when applied|
|-|-|-|
|`nop`|0|nothing|
|`canceloff`|1|disables the progress dialog's Cancel button|
|`critical`|2|an error shows its dialog and aborts the install (the default)|
|`noncritical`|3|an error is only logged; the install goes on and the log is shown at the end|

### RegBlock

```
RegBlock ROOT key [persistent|created|killsub] { (String|DWord|Binary|MultiString) name = value; ... }
```

```
RegBlock HKEY_LOCAL_MACHINE $(KeyDiabloII) created killsub { }
```

- `ROOT` is one of the five `HKEY_` names, written exactly. Another root is "unrecognized token.".
- **Modifiers:**

  |Modifier|Flag|Meaning|
  |-|-|-|
  |`persistent`|0x1|the key is kept on uninstall|
  |`created`|0x2|the key is recorded whether or not it exists, and applying does not create it|
  |`killsub`|0x4|uninstall deletes the whole tree, not only an empty key|

- **Values:**

  |Kind|Registry type|Value|
  |-|-|-|
  |`String`|`REG_SZ`|one word|
  |`DWord`|`REG_DWORD`|a number|
  |`Binary`|`REG_BINARY`|hex digits; bad hex is "unexpected token."|
  |`MultiString`|`REG_MULTI_SZ`|every token up to `;`|

  Any other value kind is "unrecognized token.".
- Queued: without `created`, only the keys that are missing (parents first), with `killsub` on the leaf only; then one record per value. Uninstall deletes the values; it does not restore old data.

### Prompt

|Form|Does|
|-|-|
|`Prompt Directory var minkb;`|the install directory dialog, starting at `$(var)` (or `C:\Program Files\Diablo II`). `minkb` is the least free space asked of a drive. The choice is asked again while it is under the Windows directory, under an older Diablo install, or not empty (each can be overridden), or not writable (cannot). Sets `var`. Cancel stops the script|
|`Prompt CDKey namevar keyvar [productvar valuevar];`|the CD-key dialog, which accepts only a valid key (see [README.md](README.md#the-cd-key)). Sets `namevar` to the name and `keyvar` to the 16 characters as typed; with the optional pair, the decoded product code and value as decimal strings. Cancel stops the script|
|`Prompt DirectX var;`|asks whether to install DirectX; `var` becomes `yes` or `no`|
|`Prompt Ok\|OkCancel\|YesNo\|YesNoCancel\|RetryCancel\|AbortRetryIgnore text caption [var];`|a message box. With `var`, `var` gets `ok`, `cancel`, `abort`, `retry`, `ignore`, `yes`, `no` or `unknown` and the script goes on. Without it, Yes, OK, Retry and Ignore go on; No, Cancel and Abort stop the script|

```
Prompt CDKey DiabloIICDName DiabloIICDKey;
Prompt Directory InstallPath $(DiskNeed);
Prompt YesNo $(Prompt_DX7Msg) $(Prompt_DX7Title) UserChoice;
```

### Immediate commands

|Command|Does|
|-|-|
|`UninstallFile path;`|sets the undo file `Install` will write. If the file cannot be created: message 805, and the script stops|
|`Install DirectX;`|checks DirectX and runs its setup when needed. Always goes on|
|`Exec dir program [args];`|runs `program` in `dir` and waits until it is ready for input; the setup screens then ignore the mouse and keys until it ends. A failed start stops the script|
|`RegSet ROOT key name value;`|writes a `REG_SZ` at once. Only `HKEY_CURRENT_USER` and `HKEY_LOCAL_MACHINE` are honoured; other roots are skipped silently. Not undone|
|`Browse document;`|opens a URL or document; on failure, message 906 naming it. Always goes on|
|`Fail [message [caption]];`|shows a message box when a message is given (default caption: string 804, "Installation failed."), then stops the script. *Kept bug:* the message is used as a printf format|

## The `.vis` visual script

### Top-level statements

|Statement|Does|
|-|-|
|`screen name { ... }`|builds a screen and declares it as symbol `name` (lowercased)|
|`default { button {..} text {..} item {..} }`|replaces the default button, text or item; every later block starts from a copy of these|
|`event = action ...;`|runs the action at once. Its result is the statement's, so a failed action stops the script|
|`fonts { big = file; med = file; small = file; }`|loads the fonts and frees the previous ones. A file missing from the archive is an error|
|`preload file;`|opens `file` as a visual script and closes it again without running it|
|`if (...) { ... }`|the reader's `if`, as above|

Any other word is "unexpected token.". Keywords are lowercased before they are compared.

```
event = IScript SetupDat\Strings.ins;  // Load string table.
Preload "SetupDat\inst.ins";
```

### screen

`screen name { ... }` takes:

- `title = text;` the window title while the screen is shown;
- `background = file;` the background image;
- `item { ... }`, any number of times.

### item

`item { ... }` starts as a copy of the default item and takes:

|Field|Value|
|-|-|
|`touchSound = file;`|played when the pointer enters the item; `nosound` clears it|
|`pressSound = file;`|played when the item is pressed; `nosound` clears it|
|`touchEvent = action;`|added to the touch list|
|`pressEvent = action;`|added to the press list|
|`condition = cond;`|added to the conditions; the item is enabled only when all of them hold|
|`hotkey = key, key, ...;`|the keys that press the item|
|`button { ... }`|an image button|
|`text { ... }`|a text|

Event lists run in order and stop at the first action that returns FALSE.

Hotkeys: a single character is lowercased; the names `esc`, `backspace`, `space` and `enter` are also accepted, written in lower case. Any other name is "unexpected token.". *Kept bug:* nothing bounds the 4096-byte key buffer.

```
item {
	text {
		font = Big;
		text = $(Inst_Install_Full);
		location = $(LeftMargin), 280;
	}
	hotkey = u;
	condition = Not IScript SetupDat\Installed.ins;
	pressEvent = Assign Files SetupDat\do_files_full.ins;
	pressEvent = back;
}
```

### button

`button { ... }` starts as a copy of the default button.

|Field|Value|
|-|-|
|`normal = file;`|the image at rest (required)|
|`touched = file;`|the image under the pointer (required)|
|`pressed = file;`|the image while pressed (required)|
|`location = x, y;`|the position|

The three images must have the same size.

### text

`text { ... }` starts as a copy of the default text. Without a default it is font `med`, aligned left, colours `button`, `selected` and `alt`.

|Field|Value|
|-|-|
|`text = "...";`|the text. `<` switches to the touched colour and `>` back|
|`font = big\|med\|small;`|the font|
|`align = left\|center\|right;`|x is the left edge, the centre or the right edge|
|`location = x, y;`|the position|
|`normal = colour;`|the colour at rest|
|`touched = colour;`|the colour under the pointer|
|`pressed = colour;`|the colour while pressed|

The colours are `normal`, `button`, `selected`, `grayed`, `game` and `alt` (colour sets 2 to 7).

### Actions

Used by `event =`, `touchEvent =` and `pressEvent =`. The action word is lowercased.

|Action|Argument|Does|
|-|-|-|
|`nop`|-|nothing|
|`screen`|name|pushes the screen, loads it and draws it|
|`back`|-|pops the screen|
|`quit`|-|stops the sound and closes setup|
|`unfinished`|-|shows "This feature is not yet implemented."|
|`license`|file|the license dialog; declining returns FALSE|
|`askreg`|path|asks whether to register; when accepted, opens `path`. Failing to open it shows message 906 and returns FALSE|
|`requirecd`|-|FALSE unless the setup archive is on a CD|
|`doreadme`|file|the readme dialog|
|`iscript`|file|runs the install script and returns its result. Nothing it queues is applied|
|`vscript`|file|runs another visual script|
|`install`|file|runs the install script, then `Install` (the copy), then rebuilds the screen|
|`assign`|`name value`|sets an existing symbol. An integer symbol parses the value as decimal|
|`inc`|`name`|adds one to an existing integer symbol|
|`exec`|`dir program [args]`|starts the program and goes on|
|`execwait`|`dir program [args]`|starts the program and waits until it is ready for input; the setup screens then ignore the mouse and keys until it ends|
|`execmodal`|`dir program [args]`|starts the program and waits until it ends|
|`browse`|path|opens a URL or document; on failure message 906 and FALSE|
|`directx`|-|runs the DirectX setup when it is needed and the user accepts|
|`playsound`|`file [nointerrupt]`|plays the sound. With `nointerrupt`, the sound cannot be cut off. *Kept bug:* any other option word is accepted and ignored|
|`playflic`|files|stops the sound and plays the `.smk` movies|
|`playbink`|files|stops the sound and plays the Bink movies|

- `assign`, `inc`, the three `exec` actions and the two movie actions read every token up to `;` as a list. The `exec` actions use the first three entries.
- An unknown action is an error.

```
pressEvent = execwait $(WinDir) $(DiabloIIUninExe) $(Unin_DiabloII_Data);
event = playsound SetupDat\Audio\StartSetup.wav nointerrupt;
```

### Conditions

```
condition = [not ...] cond;
```

The words are lowercased. Each `not` inverts the result, with the exception noted below. `iscript`, file and registry conditions are evaluated each time the screen is built.

|Condition|True when|
|-|-|
|`exists file path`|the file opens on disk (a leading `\` means the install disc)|
|`exists dir path`|the directory exists|
|`exists afile path`|the file is in the setup archive|
|`exists regkey ROOT subkey`|the key exists|
|`exists regvalue ROOT subkey value`|the value exists|
|`exists binkperf`, `exists directdraw`|accepted by the parser, but evaluating them is fatal: "Unrecognized condition specifier." (*kept bug*)|
|`equal regvalue ROOT subkey value string "s"`|the value is a `REG_SZ` equal to `s`|
|`equal regvalue ROOT subkey value dword n`|the value is a `REG_DWORD` equal to `n`|
|`equal regvalue ROOT subkey value binary hex`|the value is a `REG_BINARY` equal to the bytes|
|`iscript file`|the install script returns TRUE|
|`true`, `false`|that constant|
|`equalstr a b`|`a` and `b` are the same text, or `a` names a string symbol whose value is `b`. Decided when the script is read|
|`equalval n m`|the two numbers are equal. Decided when the script is read|

`ROOT` is one of the five `HKEY_` names, written exactly; another is "unrecognized token.".

*Kept bug:* `not` has no effect on `true`, `false`, `equalstr` and `equalval`, because the last two are turned into `true` or `false` when they are read. `condition = not equalstr $(InstallType) Norm;` is the same as without the `not`.

### Predefined symbols

All are string symbols, set before `setup.vis` runs.

|Symbol|Value|
|-|-|
|`progmenu`|the user's Programs folder (`Shell Folders`, "Programs")|
|`programfiles`|`ProgramFilesPath` under `HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion`, expanded; if missing, `\Program Files` on the Windows drive, else on the first drive from C: to Y: that has one|
|`windir`|the Windows directory, without a trailing `\`|
|`sysdir`|the system directory|
|`keyuninstall`|`SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall`|
|`appdir`|the folder setup runs from|
|`desktop`|the Desktop folder; errors are not reported|
|`usersave`|the Personal folder; errors are not reported|
|`winver`|`Win32s`, `Win95`, `Win98`, `WinNT3`, `WinNT4`, `WinNT5`, `WinNT` or `Unknown`|
|`dxver`|on Windows 9x, from `HKLM\SOFTWARE\Microsoft\DirectX` "Version" `4.v.a.b`: `DX6` when v is 6, `DX7` when 7, `DX8+` above, else `DX3`|
|`allowdx`|`true` on Windows 95/98 unless DirectX 6 build 3.518 or later, or DirectX 7 or later, is present; otherwise `false`|

`_default_button`, `_default_text` and `_default_item` hold the default blocks.

## Keyword index

### `.ins` (IScript.cpp)

|Group|Words|
|-|-|
|commands|`fileblock` `link` `movefile` `deletefile` `controlflag` `regblock` `string` `dword` `prompt` `uninstallfile` `install` `exec` `fail` `regset` `browse`|
|file and block modifiers|`persistent` `archived` `created` `link` `creatempq` `encryptkey` `encryptfile` `system` `killonreboot` `mpqraw` `volume`|
|registry|`persistent` `created` `killsub`; values `string` `dword` `binary` `multistring`|
|control flags|`nop` `canceloff` `critical` `noncritical`|
|prompt kinds|`directory` `cdkey` `directx` `ok` `okcancel` `yesno` `yesnocancel` `retrycancel` `abortretryignore`|
|`install` argument|`directx`|
|values set by prompts|`yes` `no` `ok` `cancel` `abort` `retry` `ignore` `unknown`|

### Reader (Script.cpp)

|Group|Words|
|-|-|
|statement|`if`|
|conditions|`not` `defined` `equal` `equali` `equalvals` `exists` `dxmin` `dxmax` `true` `false` `filediff` `filever` `prompt`|
|`exists` kinds|`file` `afile` `dir`|
|registry roots|`HKEY_CLASSES_ROOT` `HKEY_CURRENT_CONFIG` `HKEY_CURRENT_USER` `HKEY_LOCAL_MACHINE` `HKEY_USERS`|

### `.vis` (VScript.cpp)

|Group|Words|
|-|-|
|top level|`screen` `default` `event` `fonts` `preload`|
|screen|`title` `background` `item`|
|item|`touchsound` `presssound` `touchevent` `pressevent` `hotkey` `condition` `button` `text` `nosound`|
|conditions|`not` `exists` `equal` `file` `dir` `afile` `regkey` `regvalue` `iscript` `true` `false` `equalstr` `equalval` `binkperf` `directdraw`; value kinds `string` `dword` `binary`|
|hotkey names|`esc` `backspace` `space` `enter`|
|button and text|`normal` `touched` `pressed` `location` `text` `font` `align`; `left` `right` `center`; `big` `med` `small`|
|colours|`normal` `button` `selected` `grayed` `game` `alt`|
|actions|`nop` `screen` `back` `unfinished` `license` `askreg` `quit` `iscript` `vscript` `install` `exec` `execwait` `execmodal` `browse` `directx` `playsound` `playflic` `requirecd` `assign` `doreadme` `inc` `playbink`; option `nointerrupt`|
