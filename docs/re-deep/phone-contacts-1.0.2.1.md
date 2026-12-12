# Phone Contacts and call flow in Xbox Series 1.0.2.1

The Contacts app builds its visible rows from a separate set of script-side contact IDs.
The screen bindings identify the row layout and the Call action. The controller consumes
selection by index, so a row appended only to the display list cannot safely be treated
as a callable contact.

## Sources and offset conventions

| Input | SHA-256 |
| --- | --- |
| `game_scarlett_master.exe` | `e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993` |
| `script.rpf` | `c4d7e75f867c8527eee75135cd400e22f7c770c159c6bc2c3f80ec0f6e6a8dbb` |
| `pack/story000/story000_script.rpf` | `fb30232fd94ccfdb2b85bb8deae860b7c449348f2b4a8c38d9395de1ad00b8fb` |
| Extracted `gamemodes.#script` | `ece274f74d3cdec22d66b61661f7b91d41b5149b18b7354c52a9b04b04557f58` |

The Scarlett archives store compiled scripts as `.#script` resources. OpenRAGE 0.8.0
`ls`, `info` and `extract` identified these sources:

- `script.rpf/entries/000000_1226fe4ecee1c07e.rpf` contains one compiled resource,
  `entries/000000_ed6778b1ca538829.#script`, with header name hash `0xB407AF85`.
- `pack/story000/story000_script.rpf/entries/000001_6f50e302767e8a04.rpf` contains
  745 compiled resources. `gamemodes.#script` has header name hash `0x17CA1D94`.
  Its imports are `shared` `0x08D17348`, `Native` `0x48391B87`,
  `headerdata` `0xB6CB0CEB` and `scriptbase` `0xE435BF6C`.
- The scanned resource headers in those two script archives have no standalone
  resource with name hash `0xC44A10D7`. The Contacts controller and its UI
  models are present in `gamemodes.#script`.
- OpenRAGE `xml` decoded the Contacts and Calls screens and row templates from
  `data.rpf/data/ui/ui_content.rpf/entries`. Their slot names are listed below.

Script offsets below are bytecode addresses in `gamemodes.#script`. Resource offsets
refer to the extracted resource. Executable addresses are RVAs relative to image base
`0x140000000`. VM object field offsets exclude the 8-byte class pointer. Add `0x8` to
convert those offsets to offsets from the native object pointer.

## Contacts bindings

`UiContactsApp` registers under case-sensitive JOAAT `0xC863AC9E` at bytecode
`0x09549B`. Method 10 of type `5151` returns the name at `0x094A57`. The class
descriptor at resource `0x339EA8` has class hash `0x3EE8D224` at `+0x18`.
The method table at resource `0x417C68` links method 15 to the field registration
function at `0x094A70`. Names below match the case-sensitive hashes in that function.

| Binding | Field hash | VM offset | Registration evidence |
| --- | --- | --- | --- |
| `_contactsTabList` | `0x7E8E5556` | `+0x28` | `0x094A76`, `0x094A9A` |
| `_contactsDataList` | `0x08E2EDBA` | `+0x30` | `0x094AD4`, `0x094AFC` |
| Second row list | `0x66968A70` | `+0x38` | `0x094B3C`, `0x094B64` |
| `_itemSourceAllContactsList` | `0x044CBDE5` | `+0x70` | `0x095398`, `0x0953B6`, imported registration at `0x0953B9` |
| `_contactDetailNameLabel` | `0xAB09520B` | `+0x48` | `0x094C80`, `0x094CA8` |
| `_contactDetailIconTiledTextureId` | `0x5D2A9079` | `+0x50` | `0x094CE8`, `0x094D10` |
| `_contactDetailAddressLabel` | `0x5B736B50` | `+0x58` | `0x094D56`, `0x094D7E` |
| `_contactDialNumber` | `0x4BC11587` | `+0x68` | `0x094E26`, `0x094E4E` |
| `_mainActionSheetVisible` | `0xC3248D46` | `+0x78` | `0x094F6A`, `0x094F92` |
| `_showCallMainAction` | `0xC56BC23D` | `+0x7A` | `0x095046`, `0x09506E` |
| `_actionSheetVisible` | `0x331A6B23` | `+0x7E` | `0x094E8E`, `0x094EB6` |
| `_showCallContactsAction` | `0x752299FF` | `+0x80` | `0x0951FE`, `0x095226` |

Screen `000684_dea641e1e70a0aae.#mt` binds the main list's children to
`UiContactsApp._contactsDataList`. Screen `000034_ac97addb607f6f8b.#mt` binds the
All Contacts screen to `UiContactsApp._itemSourceAllContactsList`. The latter has
its own exported item source and registration helper. Its array internals still need
verification. `0x0954AD..0x0954F8` creates VM lists of type `51314` at `+0x30`,
`+0x38` and `+0x28`. The row builder `0x081D27` wraps each row using VM type
`52652` and appends to `+0x30` or `+0x38` at `0x081E05` or `0x081E53`.
The append notifications at `0x081E11` and `0x081E5F` take the address of the
corresponding list field.

The standard row prefab `001161_320cbeda111b8be7.#mt` maps `_contactNameLabel` to
text, `_contactIconTiledTextureId` to its portrait, `_objectId` to the selection
event's hash parameter and `_newContactVisible` to the notification badge. The
builder allocates type `2499` at `0x081D88`. The descriptor at resource
`0x340F48` has local type index `0x09C3` at `+0x1C` and class hash
`0xAD18E33A` at `+0x18`.

| Standard row member | VM offset | Type and evidence |
| --- | --- | --- |
| Selection/object ID | `+0x00` | u32, stored at `0x081D98` |
| Row discriminator | `+0x04` | u32, `Standard` `0x8C36CF96` at `0x081D9D`, stored at `0x081DB3` |
| Display-name label | `+0x08` | u32, copied from the stock contact label record at `0x081DBA..0x081DBD` |
| Portrait key | `+0x10` | u64 on the standard row from `0x081DC2..0x081DC4`, stock fallback `0x54632661C87478B8` at `0x081D6D` |

The prefab keys `_objectId`, `_contactNameLabel`, `_contactIconTiledTextureId`
and `_newContactVisible` hash to `0x3F7648D4`, `0x5067F600`, `0x4EE4707D`
and `0x7AABEA23` respectively using the same case-sensitive JOAAT function.
The row's badge offset remains unverified. The flag write at `0x081B92` belongs
to a distinct object obtained through type `2652`. The prefab contains one
display-name element. The Details address field belongs to `UiContactsApp`.
The exact conversion for a mod picture key and the lifetime of custom text in
the label resolver remain unverified.

## Selection and call

The standard row's accept behavior sends a script event on `CELLPHONE`, with
`_objectId` bound as the hash parameter. Both Contacts screens also define a separate
Call action on the same channel with `HashParameter=CALL`. The CALL hash is
`0x6273D2ED` and the executable also references the folded cellphone script hash
`0xC44A10D7` at RVAs `0x023BF952` and `0x023BF973`.

- Controller function `0x0820B2` compares the event record's u32 hash at `+0x08`
  against `CALL` at `0x082148..0x082156`. A Call action needs the controller's
  selected-contact flag at VM `+0xA8`. Selecting a row is a separate branch.
- The row selection path at `0x0825C7` reads the record's u32 index at `+0x04`.
  Mode 2 subtracts 2 and reads the controller list at `+0x78` at
  `0x0825F6..0x082628`. Mode 3 reads a u32 from the controller list at `+0x80`
  at `0x082635..0x082644`. These are controller fields, distinct from the fields
  with the same offsets on `UiContactsApp`.
- `0x082652..0x08265D` sets the selection flag and stores the resolved contact
  ID at controller `+0xAC`. `0x082680` looks up the stock record through import
  1, function `0x661008`. Later `0x082876` and `0x0828FC` notify adjacent
  action fields after the corresponding lookups. These notifications do not carry
  the selected ID as an argument.
- The action path clears the selected flag and both display lists at
  `0x082229..0x08227C`, then dispatches with a switch at `0x082286`. Several
  branches retrieve the selected ID at controller `+0xAC` and look up the stock
  contact record, for example `0x0822ED..0x082300` and
  `0x082458..0x08246B`.
- The main list fill iterates the controller's list at `+0x78` and passes each
  resolved ID to the display row builder at `0x082D7B..0x082D89`. This gives
  independent evidence of the correspondence between the two lists.

## Call screen

Screen `000175_7ba9590e4eceb520.#mt` binds `UiCallScreen`. Its registration
name is `0xDD4396C6`, returned at `0x05A1DA` and registered at `0x05A229`.
The class descriptor at resource `0x31DD38` has class hash `0x15D17818` and
method type `2712`.

| Binding | Field hash | VM offset | Evidence |
| --- | --- | --- | --- |
| `_callerNameLabel` | `0xB2A51B8C` | `+0x30` | `0x05A3A5`, `0x05A3CD` |
| `_callStatusLabel` | `0x0D958DF4` | `+0x38` | `0x05A40D`, `0x05A435` |
| `_callIconTiledTextureId` | `0x0874F7D3` | `+0x40` | `0x05A4E3`, `0x05A50B` |
| `_backgroundTiledTextureId` | `0x6BDC8A65` | `+0x48` | `0x05A475`, `0x05A49D` |
| `_isOnCall` | `0x9225F6BC` | `+0x50` | `0x05A551`, `0x05A579` |

The screen uses `_isOnCall` to switch between the phone and hang-up icons. The
constructor sets the byte at `0x05A2DB`. The render binding does not establish
the underlying call-state transitions, the call-screen object's lifetime, or a
safe programmatic hang-up. Call status, caller-name control and hang-up are
therefore unavailable through VISE.

## Executable corroboration and runtime limits

| Handler RVA | Native hash | Verified operation |
| --- | --- | --- |
| `0x044CCEE0` | `0xA6F162820AC173A1` | Registers an object from the name and object pointer in the VM cell. |
| `0x044CE460` | `0x74EC2C525D399F5C` | Unregisters a VM object. |
| `0x044CD080` | `0x471E04DBEAF88D46` | Registers an object field. |
| `0x044CC7C0` | `0xBDA2D65CB47B15BE` | Takes the field address and calls `0x044D1310` under the UI lock. |
| `0x044CC860` | `0xE8F92156D811AA3F` | Array-cleared notification. |
| `0x044CC9A0` | `0x635B9DBEC306DF1D` | Field notification. |
| `0x044CCBA0` | `0x0D8086C86FDC8EFC` | Generic event peek, delegates to `0x044D1130`. |
| `0x044CCC00` | `0x0B7137C67175DC96` | Generic event pop, delegates to `0x044D1100`. |
| `0x044CD200` | `0x5CD6498ACC3ED36E` | Registers event handlers by type through `0x044D0F10`. |

The generic peek and pop entry points have no demonstrated handoff to the
Contacts controller. A scoped call intercept still needs to identify the
phone's event recipient and prove where a custom selection can be consumed
without disturbing a stock call or leaving the controller in the action sheet.
The lifetime and removal rules for a custom controller record also remain
unverified. The runtime installs no Contacts-specific hooks and reports
`phone_contacts=not_supported`. The append-only API returns a refusal and
creates no game entry. The offline Luau fixture covers adapter callbacks and
cleanup using a test provider.
