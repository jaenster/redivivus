# TelnetD

The game server's telnet console: a DLL that listens on a TCP port, logs a user on against the
server machine's Windows accounts, and passes each command line to its host. The host prints
its replies with `TelnetSendString`, and every open connection receives them. Reconstructed by
hand from the LoD 1.07 beta `TelnetD.dll` (2001-04-14, MSVC6 debug build, image base
`6feb0000`). The only copy is that beta's debug DLL set, and nothing in the 1.14d tree calls it.

Opt-in: `-DREDIVIVUS_TELNETD=ON` builds `TelnetD.dll` with the original's exports and ordinals
(`TelnetD.def`). The folder is filtered out of the game sources, and the VC8 oracle lists it in
`NOT_GAME`. It links the tree's Storm, not the debug `Stormd.dll` the original imports.

## Exports and protocol

|Ordinal|Export|Convention|
|-|-|-|
|1|`TelnetSendString(char * psz)`|`__fastcall`|
|2|`TelnetStart(uint16_t port, void * ctx, TelnetCommandProc proc)`, TRUE when the thread started|`__fastcall`, third argument on the stack|
|3|`TelnetStop()`|`__cdecl`|

`TelnetCommandProc` is `void __fastcall (void * ctx, char * line)`.

The DLL has no telnet option negotiation, no prompt and no command table:

- The first line is taken as the user name and the second as the password, and neither is
  echoed. The DLL then calls `LogonUserA(user, NULL, password, LOGON32_LOGON_INTERACTIVE)`.
  A failed logon logs `Logon failed (%d).` and closes the connection; a successful one says
  nothing.
- Once a user is logged on, typed characters are echoed. Each line gets a CR LF back and is
  then passed to the host's procedure.
- `TelnetSendString` appends the text and CR LF to a 1 KB buffer. A broadcast thread sends it
  to every connection, including the terminating NUL. That includes connections that have not
  logged on.
- The log goes to `%TEMP%\telnetd.log` (falling back to `%TMP%`, then `c:\temp`). It gets one
  line per event, with both ends of the connection.

## Files

`telnetd.cpp` and `TND_IO.CPP` are attested as `__FILE__` strings
(`d:\d2\source\telnetd\telnetd.cpp`, `D:\D2\source\TelnetD\TND_IO.CPP`). The units after them
have no `__FILE__`, so they are split by the dynamic initialiser that starts the log code
(`6feb4cb0`).

|File|1.07 beta range|Name|
|-|-|-|
|`telnetd.cpp`|6feb1240-6feb20bb, Storm template COMDATs 6feb2100-6feb29fc|**attested** `__FILE__`|
|`TND_IO.cpp`|6feb2a30-6feb46d8, templates 6feb4730-6feb4c95|**attested** `__FILE__` (`TND_IO.CPP`)|
|`Log.cpp`|6feb4cb0-6feb50d5|inferred|
|`Session.cpp`|6feb50f0-6feb5881|inferred; whether it is a unit separate from `Log.cpp` is not attested|
|`stpl_CONNREC.cpp`|the `TSList<CONNREC>` members and the reader/writer lock helpers|ours, following the tree's `stpl_<T>.cpp` convention|
|`TND_IO.h`, `TelnetD.h`|declarations|ours|

Each function carries its address in a `// 1.07 beta TelnetD:` comment. Within each file the
functions are in address order.

`__LINE__` values: in the debug build each function computes `__LINE__` from a per-function
base. The literal lines passed to `SMemAlloc`, `SMemFree` and the log calls are the values the
binary computes. The functions are not placed on those lines in the file. TND_IO's bases put
`TND_OnWriteComplete` (194) before `TND_DestroyConnection` (220) in the source, which differs
from the address order.

## Names

|Source|Names|
|-|-|
|attested|the three exports; `RealEventProc` (its own log string); `CONNREC` (RTTI `.?AUCONNREC@@`)|
|hand-made Ghidra names, kept|`TelnetWorkerThread`, `TelnetWndProc`, `TelnetLogInit`, `CreateDirectoryTree`, `TelnetBroadcastThread`, `TND_DrainPendingAccepts`, `TND_AcceptConnection`, `TND_CreateConnection`, `TND_IoShutdown`, `TND_IoInit`, `TND_IoWorkerThread`, `TND_Listen`, `TND_HandleSocketMessage`, `TND_LogOpen`, `TND_LogPrintf`, `TelnetState_ReadUsername`, `TelnetReadLine`, `TelnetState_ReadPassword`, `TelnetState_ReadCommand`|
|inferred here|`TND_PostConnection`, `TND_ReleaseConnection`, `TND_DestroyConnection`, `TND_PostRead`, `TND_OnReadComplete`, `TND_OnWriteComplete`, `TND_PostWrite`, `TND_Send`, `TND_SetEventProc`, `TND_SendFile`, `TND_LogStripNewlines`, `TND_LogClose`, `TND_RWLOCK` and its four functions, `SESSIONREC`, `SENDREC`, `LISTENREC`, the globals|

The `TND_` prefix of the TND_IO functions is taken from the file name, not attested per
function. The per-function notes (address, size, file, line evidence, name source, status) are
kept outside the repo, in `d2-surveys/telnetd/notes.tsv`.

## Library and compiler code, not reconstructed

- `$E` dynamic initialisers and terminators. In telnetd.cpp these are 6feb1240, 1280, 12c0
  and 1310; in TND_IO they are 2a30 to 2c10 (eight); in the log unit 4cb0, 4cf0, 4d30 and
  4d80. Each set is written as one static object.
- The Storm `operator new`/`operator delete` (6feb13b0, 6feb1350), and the placement
  new/delete at 6feb3240 and 6feb3270.
- `CCritSect` inline members (6feb2710 to 6feb2830).
- `TSLink`/`TSList` template members that the tree's `stpl.h` provides: 2180, 2270, 22e0,
  2330, 23c0, 2420, 2530, 2580, 25d0, 2610, 26a0, 3110, 4730, 4810, 4a50, 4aa0 and 4b50.
- The `CONNREC` constructor and destructor (30c0, 4780).
- Import stubs (Storm ordinals 401, 403, 501, 506, 561, 564 and 578; MSWSOCK `TransmitFile`;
  WS2_32 by ordinal; MSVCRTD).
- The MSVC6 CRT from 6feb5a40 on: `__onexit`, `_atexit`, `type_info`, the SEH helper,
  `_DllMainCRTStartup` and the default `DllMain`. The unwind funclets at 6feb6f30-6feb6fb1
  are compiler output too.

## Storm

The tree's Storm is 1.14d. The original imports the 1.07 `Stormd.dll` by ordinal.

|1.07 ordinal|Function|Tree counterpart|
|-|-|-|
|401|`SMemAlloc`|`Storm::Source::SMem::SMemAlloc`, same signature|
|403|`SMemFree`|`Storm::Source::SMem::SMemFree`, same signature|
|501|`SStrCopy`|`Storm::Source::SSTR::SStrCopy`|
|506|`SStrLen`|`Storm::Source::SSTR::SStrLen`|
|578|`SStrPrintf`|`Storm::Source::SSTR::SStrPrintf`|
|564|`SErrPrepareAppFatal(file, line)`|**none in the tree**|
|561|`SErrDisplayAppFatal(fmt, ...)`|**none in the tree**|

The 564/561 pair is called only on `TSList::LinkNode`'s invalid-link-type path, at stpl.h line
1036. That path is not reconstructed (a comment marks it in `stpl_CONNREC.cpp`). It cannot be
reached from this DLL, which passes only types 1 and 2.

The tree's `SMemAlloc`/`SMemFree` are the release heap, without the debug Storm's guard bytes
and leak report. The original's overrun and leak are reported by `Stormd` (see the bugs below).
The rebuilt DLL has the same overrun and leak, but nothing reports them.

## Blizzard's bugs, kept

- **`TND_OnReadComplete`** writes the terminator at `aBuffer[total]`. When a read fills the
  buffer, that is one byte past the end of `CONNREC`. Under Stormd, the `SMemFree` of the
  connection then fails with "This memory block has been corrupted by an out-of-bounds memory
  write", `TND_IO.CPP` line 248. That was reproduced by sending 0x5B4 bytes without a line end.
- **`TelnetStop`** calls `PostQuitMessage` on the caller's thread, not on the console thread.
  The console thread's message loop therefore never ends, and it is killed by
  `TerminateThread` after 500 ms. `TND_IoShutdown`, the `SHUTDOWN` log line and
  `TND_LogClose` never run. Under Stormd, the worker-thread array (line 425) is reported as
  leaked at exit.
- **`TelnetState_ReadCommand`** appends CR LF to its 256-byte line after the handler has seen
  the line. A 255-character line writes two bytes past the buffer. In the original frame they
  land in an unused slot, and the reconstruction keeps that slot (`frame.nUnused`).
- **`TelnetReadLine`** loops while `i <= cb`, so it can read the terminator byte after the data.
- **`TelnetBroadcastThread`** breaks out of its loop with the buffer's critical section still
  held.
- **`TND_Listen`** links the listen record before `bind`, so a socket that fails to bind or
  listen stays in the list.
- **`TND_IoInit`** leaks what it has made when it fails part way.
- **`TND_CreateConnection`** destroys a socket that the completion port refuses. This sends a
  DISCONNECT event that no CONNECT preceded.
- **`TND_IoWorkerThread`** spins when a completion has no key and shutdown is not set.
- **`TND_HandleSocketMessage`** compares the whole `lParam` with `FD_ACCEPT`, so an accept that
  carries an error code is dropped.
- **`Log.cpp`** constructs a critical section that `TND_LogPrintf` never takes.
- Broadcasts reach connections that never logged on.

## Verified by running

The rebuilt DLL and the original were each loaded by the same host under wine. The host is
kept outside the repo, with the original next to its `Stormd.dll` and wine's builtin
`msvcrtd`. The host calls the three exports, and a TCP client drives a session.

The following were byte-identical between the two:
- what the client received;
- the command lines the host received;
- `telnetd.log` (apart from `ctime`'s day padding, which comes from the CRT).

The cases covered:
- logon, echo, broadcasts to a bystander that never logged on;
- user name and password in one packet, two lines in one packet, a lone LF, backspaces past
  the start, a 300-character line;
- a buffer-filling packet;
- the `CreateWindow` failure log.

The DLL's ordinals 1 to 3 resolve to the same exports in both.

Not verified by running:
- the failed-logon path, because wine's `LogonUserA` always succeeds;
- `TND_Send`, `TND_SendFile`, `TND_SetEventProc` and `TND_PostConnection`, which nothing in the
  DLL calls;
- `TND_IoShutdown` and `TND_LogClose`, which `TelnetStop` never reaches;
- the remaining failure logs.

## Open questions

`telnetd.cpp`
- Who loads TelnetD.dll, and with which port? No shipped binary does. None of the Windows
  builds, betas, D2Server builds or Mac PowerPC and Intel builds searched contains its export
  names, its window class or its log strings, apart from TelnetD.dll itself. No counterpart of
  its code was found either, so no name here comes from a pairing. The host's command set is not
  in this DLL.

`TND_IO.cpp`
- The struct and global names are ours. The TelnetD Ghidra program types the 0x20C session
  record as `CONNREC`, but RTTI puts that name on the 0x62C connection record. Several
  globals at 6fec9bb0-6fec9be0 are also mislabelled there: the shutdown flag is 9bc8, the
  worker-thread array 9bcc, the count 9be0, the port 9bdc, the listen list 9bc4 and the window
  9bb0. Both are Ghidra fixes still to make. Nothing was written to the database.
- The functions are in address order. Their order in the source differs, as the `__LINE__`
  bases show, and is not recovered beyond that.
- The reader/writer lock helpers are COMDATs at 6feb2890/2970 (inside telnetd.cpp's range)
  and 6feb4ba0/4c40. That puts them in a header, but which header is not attested.

`Log.cpp`, `Session.cpp`
- The unit names are not attested, and whether these are one unit or two is not either.
- `SESSIONREC` and its state numbers are named by us.
