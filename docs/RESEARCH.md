# Research notes (community sources, checked 2026-12-24)

| Topic | What was found | Used for |
|---|---|---|
| DT10.cpk layout | Community editors (ejogc327 PES2017Editor/PES2018Editor, lagun-2 Team Editor Manager) work on decompressed DT10.cpk `.bin` tables (Player, Team, PlayerAssignment, Competition, Tactics...). PlayerAppearance.bin is in DT36.cpk. Several tools mention "unzlib" for `.bin` files. | Scanner, `.bin` detection, zlib step |
| EDIT00000000 | Encrypted; decrypt with pesXdecrypter; the community says to decrypt first and never edit the encrypted copy. | Detect and refuse direct edits |
| New player IDs | Created players must use ID >= 1048576 (0x100000) to work in game. Teams added to Team.bin can break EDIT creation unless the EDIT file is updated too. | Team Builder warning |
| CPK container | CRIWARE CPK: "CPK " header + @UTF table, "TOC " table with FileName/FileSize/ExtractSize/FileOffset; CRILAYLA compression for some entries; tables big endian. Sources disagree on some packet header endianness and on FileOffset base. | cri_utf / cpk reader; FileOffset heuristic documented |
| DpFileList.bin | Defines the load order of CPK files in `download/`. SmokePatch: do not hand-edit; it reserves 16 empty high-priority slots for user add-ons. Reddit r/WEPES: faces/kits go in `download/` as CPKs and must be registered with DpFileList Generator. | ADD NEW uses free slots; DpFileList automation is still TODO |
| Safety | Community warnings: back up before editing, test patches on a copy of the game, patches conflict with each other. | Backup/restore design |

Not verified: exact record layouts of Player.bin / Team.bin, CRILAYLA decoding, and whether a CPK written by this project is accepted by the game. These need a real game copy.
