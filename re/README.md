# game.exe and gamemd.exe reverse-engineering notes

Everything here is for one build of each executable, both x86 with image base 0x400000:

| exe | game | SHA-256 |
| --- | --- | --- |
| `game.exe` | Red Alert 2 | `73288c03b58d370be268ca6d156b4e33bfdb2066dc980359467d8852ff3b00df` |
| `gamemd.exe` | Yuri's Revenge | `3e81a61775d2745d1dabe397325ef663cd994ffc194da4e998e3bf5d2d308600` |

Every address is invalid for any other build. Check the hash before trusting a row.

## Files

- `symbols.csv` lists every known function, global, table, notable instruction, patch site and struct field offset that the add-ons use, for both executables. It is the source of truth; a disassembler project is rebuilt from it, never the other way round.
- `ghidra_sync.py` copies the CSV into a Ghidra project holding both executables and copies names you made in Ghidra back into the CSV.

YRpp (`../../YRpp`) names thousands more gamemd.exe addresses. A row here uses the YRpp name where one exists. Copy a YRpp address into the CSV only once the add-ons use it or its behaviour has been read.

## symbols.csv columns

| column | meaning |
|---|---|
| name | unique name, used for disassembler labels. Field rows are named `Class.Member`. |
| kind | `func`, `global`, `table` (a vtable or data table), `code` (an instruction inside a function), `patch` (a site an add-on rewrites) or `field` (a struct member offset) |
| game | virtual address in game.exe, or the field offset in the RA2 layout. Blank when unknown or absent in RA2. |
| gamemd | virtual address in gamemd.exe, or the field offset in the YR layout. Blank when unknown or absent in YR. |
| signature | calling convention and arguments for functions; the type for globals and fields |
| status | `seen` (address and rough role known), `understood` (behaviour read in the code), or `patched` for patch rows |
| used_by | add-on source files that use the address |
| note | facts read from the code; anything inferred says so |

Values are lowercase hex without leading zeros. One row holds the same thing in both builds, so the RA2 address of a YR function is on the same line.

## Rules

- Add or update a row in the same change that uses or explains an address.
- Notes say "unverified" for anything not read in the code or measured in game.
- When an address is found in one build, look for the match in the other and fill both columns if it is found.

## Ghidra sync

Run it with the PyGhidra venv in isolated mode:

```
C:\Users\somtam\.claude\tools\pyghidra-venv\Scripts\python.exe -I re\ghidra_sync.py apply|export|check
```

- `apply` checks both exe hashes, then for each exe names every function and label in its column, types globals whose signature is a plain number, and writes each row's status, signature, note and users as a comment. Field rows are skipped. It imports and analyses an exe on first run.
- `export` reads every user-defined function and label name from both programs. It renames matching CSV rows. A name already in the CSV that is found in the other exe fills that exe's blank column, which is how a pair is recorded. Any other name is appended as `seen` with the note "added from Ghidra". Fill in its signature and note by hand.
- `check` needs no Ghidra. It confirms names are unique, kinds, statuses and hex values are valid, every `used_by` source file exists, and every address literal in the add-on code (comments excluded) has a row.

A session runs `apply`, then work in Ghidra, then `export`, then edit the CSV notes, then `check`.

The project lives at `C:\Users\somtam\CLAUDE~1\tools\ghidra-projects\ra2`. The 8.3 name is required because Ghidra rejects any path part that starts with a dot, such as `.claude`. Close Ghidra before a run, since an open project is locked. Set `RA2_GHIDRA_PROJECT`, `RA2_GAME_DIR` or `CLAUDE_TOOLS` to use other locations.
