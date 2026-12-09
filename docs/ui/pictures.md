# Pictures and the asset override

[Back to the UI docs index](README.md)

## Pictures

`picture_load(path, name?)` decodes a PNG/JPEG/BMP/GIF inside the scripts folder, inserts a texture
dictionary into the title's TxdStore and returns a 64-bit key that `notice_show`/`hud_show` accept as
`picture_key`. `picture_release(key)` removes only an entry the bridge inserted.

**Implemented and byte-checked** (still not seen in a game run):

- **Decode:** WIC (`GUID_WICPixelFormat32bppRGBA`) to a tight `width*4` RGBA buffer. PNG, JPEG, BMP
  and GIF (first frame) are accepted; 1 byte..8 MiB, 1..2048 pixels a side, no transparency
  premultiplication. Rows are top-down; format `0x1c` is `DXGI_FORMAT_R8G8B8A8_UNORM`, so the first
  pixel byte is red, then green, blue, alpha.
- **Texture creation:** the title's own path, as the 1x1 defaults (`0x141E70010`) and the 128x1
  gradient caller use it. Descriptor (`0x14501F4A0` layout, filled directly): `u16 width`, `u16 height`,
  `u16 mips=1`, `u8 1`, `u8 format=0x1c`, `u8 0xff`, `u8 0`, `u8 1`. Source descriptor: `{+0 pixels,
  +8 bytes, +0x10/+0x18/+0x20 zero}` (0x28 bytes). Call `0x14034BEB0(key=0, &desc, 0, 2, &source, 8,
  0, &zero30, 0, null)`, which also runs `0x14193DE10` (`tex_create_d3d_resource`) and the tiler
  `0x1416F7100`; it returns the texture object (or null).
- **Dictionary:** allocate 0x40 with `0x144F97130`, `0x141D5A370(dict)` (vtable `0x146623780`, holder
  `+0x18 = 1`), add the texture with `0x145C061F0(dict, joaat(name), texture)`.
- **Register:** key = low 64-bit half of MurmurHash3 x64-128 (seed 0, lowercased; the known title keys
  such as `loading_screen_01` = `0x4139DEC467B6636B` match this half, not the sum). The TxdStore object
  is `0x14AB42E88`, checked for vtable `0x1461CF7C0` before use; its key table is `0x14AB42F08` with
  buckets/count `0x14AB42F18`/`0x14AB42F20`. A key already present (`0x141D5A310`) is rejected before
  creation. `0x141D5A3E0(&store, &slot, key, dict)` adds the slot; `0x3fffff` means refused.
- **Card/banner drawing:** a bridge key is written into the card's own store pair (`+0x58` key 0,
  `+0x60` = dictionary key, `+0x68` = `joaat(name)`), so the card's prepare uses the store lookup and
  no asset override. Title asset keys still go in `+0x58` unchanged.
- **Release:** only when `0x14503F4F0(store, slot) == 1` and the texture's holder word (`+0x46`) is 1.
  Drop the dictionary holder (`lock dec +0x18`, vtable slot 0 at zero), then
  `0x1425EFAF0(&store, slot)`. If either count is still higher the call answers `UNAVAILABLE`; retry
  after a frame or two.
- **Ownership/cache:** at most 16 pictures, cached by canonical path and key. A second load of the same
  path returns the same key without creating again; the same file under a different name, or a key
  already in the TxdStore, is refused. Only entries the bridge inserted can be released.
- **Threading:** the call runs on the game script thread under the scripts' UI lock, under the fault
  guard. The handbook inserted on the title's UI thread and notes the key table is lockless; this is a
  remaining risk for a live run.

Banner (`type 0`) picture slots keep the title asset-key path only: their dictionary/name field layout
is different from the card's and was not verified. An asset-table key collision is not separately
probed (the asset lookup reads a loader-rewritten `gs:` value); the TxdStore key check covers the
dictionary space.

### Asset override and picture gate

A loaded picture's key is also answerable as an **asset id**, which is what phone icons, wallpapers
and radio tiles use.

- Hook `0x144037A10` (entry `41 56 56 57 53 48 83 EC 58 48 89 CF 4C 89 C1`, patch 16). For a key in
  our picture table (or an alias added by `picture_bind`) it calls the store lookup
  `0x141A2FED0(renderer=[context+0x18], use=1, pictureKey, joaat(name), &place)` and wraps the result
  with `0x144036F20(renderer, texture, 0, [data+0x10], 0x3fffff, pictureKey, &place)`. Every other key
  goes to the title.
- Picture gate: the call-site group is checked byte for byte before the hooks go in:
  `0x13B88D7 e8 44 01 00 00`, `0x22CAD03 e8 18 DD 0E FF`, `0x15BE764 e8 F7 01 00 00`,
  `0x173CB25 e8 F6 BE C7 FF`, `0x13B89C7 e8 04 10 5B 00`. The first two and the type 12 slot site all
  call the ready test `0x1413B8A20`; the natural-size site calls `0x1415BE960`. We hook those two
  callees: ready returns 4 ("loaded") for our keys, size writes our width/height. The other two sites
  are checked but not changed.
- Four override symbols (store lookup, wrap, ready test, natural size) are byte-checked 4/4; all five
  gate sites must match or the override is not installed. A fault disables the override until restart.
- `picture_bind(assetKey, pictureKey)` answers an existing title asset id with one of our loaded
  pictures (for a stock phone icon or radio tile); the alias goes away with the picture.
- Status: byte-checked and run in game. A 128×128 tile (radio and phone icon) answers correctly.
  **Pictures larger than 512 px in either dimension are skipped** (stock asset kept): the full-size
  phone wallpapers crash the title's image path (`larp-image+0x6ff06a`) when wrapped. The check is
  size-based, so a wallpaper loaded under any name cannot reach the crashing path. Card pictures use
  the `_txd`/`_txn` pair instead and do not need this override.

Known keys for the 2x2 test picture (`scripts/examples/game_ui_quadrants.png`, red/green top,
blue/white bottom) are reported by the example; the test host checks four known title keys against the
MM3 implementation.
