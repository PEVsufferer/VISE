# HUD notices

[Back to the UI docs index](README.md)

## HUD implementation

Under the scripts' UI command lock:

1. `message_manager()`; no manager means no post.
2. Allocate the type's record size from the title's allocator (0/1/3/4/6/7/8/11/12 =
   0xD8/0x70/0x80/0x68/0x70/0xF8/0x88/0x68/0xC8).
3. Run the type's code constructor (`(record)` only).
4. Fill the shared header: category (`+0x34`), type (`+0x48`), seconds (`+0x4C`); sound and buttons 0.
5. Fill literal strings with the title's string setter:
   - banner: title at `+0xD0`, picture key in both picture slots (`+0x60`, `+0x98`);
   - big: headline at `+0x60`, body at `+0x58`;
   - tip/toast/green bar/pink line (4/11/3/6): one line at `+0x60`;
   - three lines (8): first at `+0x58`, second at `+0x60` (third field empty);
   - choice band (7): title at `+0x60`, line at `+0x70`; its four input rows stay empty;
   - card: title at `+0x98`, line at `+0xA8`, picture key at `+0x58`.
6. `post(manager, type, record)`; the queue runs the type filter and its prepare step, assigns the id,
   and frees a refused record.
7. Unlock. A fault in any step disables notices until restart.

Category values are the title's own where read: banner `0xB603BEDA`, tip `0xEDE11BCF`, card
`0x33104E7C`, choice `0xF77A5ECE`; the others keep 0.

Type 3's numbers, type 6's leading number and type 8's amount/style fields are left at the
constructor's defaults (0). The handbook's run drew type 3 without its words; the field is still
filled so a live run can confirm.
