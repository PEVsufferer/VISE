# GTA VI Xbox Series `1.0.2.1` - Mission Stage Tables (Stage Hash to Stage Number)

Every mission script holds a static dictionary of **stage hash to stage number**. With one stage hash added to a mission's launch data, the mission runner warps the player to that stage and starts there (how: [script-engine-and-mission-starts](script-engine-and-mission-starts-1.0.2.1.md) section 4; how the table is read: [reverse-engineering-methods](reverse-engineering-methods-1.0.2.1.md) section 5). This page lists the 105 mission scripts we read and the stage 1 hash of the 99 that have one (`-` marks the six with one stage or none).

Build `1.0.2.1` (Xbox Series package), offline single player. Tables were read offline from the scripts; the start results are from runs in game on 2026-12-09 and 2026-12-11.

- **Stage 1** is the first stage after the opening stage 0. A start from code with the generic launch record plus a stage entry holding the stage 1 hash begins at stage 1; the generic record with no stage entry begins at stage 0. Stage 0 of a mission with an open-world intro waits for an intro scene that only a launcher provides, so start at stage 1.
- **Tested** lists only runs that were done (29 scripts, 25 of them started at stage 1): `stage 0` means a start with no stage entry, `started` means a mission thread was running after the start (objectives were not checked for every row), `waits at stage 0` means the thread ran but stayed at stage 0 with no objectives, `no thread` means the start was answered with no thread, `crashed` means the game died. A start at stage 2 also worked for Slam Dunk.
- **Not tested** rows are the stage hash as read from the script, with a rule that stage 1 is the first objective. It was not started in game. The medium and low confidence rows are marked: their table or mission pairing is weaker.
- Scripts are named by their bare script name; a script's hash is the `joaat` of that name. Hashes are written as read from the script.

| Script | Mission | Stage 1 | Status |
| :--- | :--- | :--- | :--- |
| `moneyescort` | Adventures in Babysitting | `0x8ce5e98f` | not tested |
| `airportheistbondbus` | Amateur Hour | `0x13ad9691` | not tested |
| `safehousetaxiflashback` | Another Life | `0xda8f5f53` | not tested |
| `motelmanagercops` | Behind on Payments | `0x113004f1` | not tested |
| `coastguardstealhelis` | Bird in the Hand | `0x5fbe3853` | not tested |
| `bodybuilderworkout` | Blood Sweat and Gear | `0xa4dec62c` | not tested |
| `cubanintro` | Boobie Time | `0x0f640e77` | not tested |
| `motelmontage` | Breakfast Run | `0xfc3b297f` | not tested |
| `clubtowerblock` | Bricked Up | `0xa65b8a61` | not tested |
| `introbankaccount` | Buck Me | `0xc931f0b2` | tested: stage 1 started |
| `safehouseflatpackfurniture` | Building a Life | `0x5fb89049` | not tested |
| `robbergetawaydriverprep` | Car Service | `0xbc91d1cb` | tested: stage 1 no thread |
| `airportheistbondbeach` | Cash Injections | `0x583ca151` | not tested |
| `billionairered` | Caught Slipping | `0x5b0d6be0` | not tested |
| `billionairemotel` | Checking Out | `0x6b65eb07` | not tested |
| `moneykidnap` | Child's Play | `0x345b1ee5` | not tested (medium confidence) |
| `pilotrecoverstash` | Clean Up After Donnie/Donnie's Drop | `-` | tested: stage 0 no thread |
| `introplaneshepherd` | Clear Skies | `0x3422abae` | tested: stage 1 crashed |
| `airportheistdrone` | Close Surveillance | `0x8557b271` | not tested |
| `hangoutpartnerfreeroamintro` | Coffee Break | `0x6b65eb07` | not tested |
| `introprison` | Coming Home | `0x33824f3b` | tested: stage 1 crashed |
| `mny_car_live` | Company Cars | `0x288da332` | tested: stage 0 started (its intro scene made from code) |
| `bankheistprepacquireexplosives` | Company Property | `0x16b33aa7` | not tested |
| `clubvideo` | Cooties | `0x00b2df18` | not tested |
| `credit_check` | Credit Check | `0x527eb29c` | tested: stage 0 waits at stage 0, stage 1 started |
| `robberboatchase` | Crosstown Traffic | `0x244d0579` | not tested |
| `billionairefun` | Day Release | `0x87596796` | tested: stage 1 started |
| `clubdeal` | Dealer's Choice | `0x34a583c8` | not tested |
| `showroomtrailercardeliver` | Delivery Day | `0x69f864b4` | not tested |
| `airportheistdatahack` | Delivery Method | `0xd20f0f33` | not tested |
| `airportheistgangintegration` | Dirty Work | `0x8763e801` | not tested |
| `billionairewheelchairescape` | Discharge Time | `0x03f19065` | tested: stage 1 started |
| `coastguardsnifferdog` | Doggie Bag | `0x1d38b98f` | not tested |
| `keysbosscleanup` | Don Gone | `0x002bbf65` | tested: stage 1 started |
| `keysbossplanedinnerdate` | Down to Earth | `0x64780a5c` | tested: stage 1 no thread |
| `antiquechase` | Dubious Provenance | `0x5b8515cf` | not tested |
| `antiquegive` | Dubious Provenance | `-` | not tested |
| `antiqueintro` | Dubious Provenance | `0x78a17f6a` | not tested |
| `antiquerecover` | Dubious Provenance | `-` | not tested |
| `antiquesearch` | Dubious Provenance | `0xb17a0668` | not tested |
| `safehousemovefurniture` | Feng Shui | `0x385d19d0` | tested: stage 1 started |
| `robbergetawaydriver` | First Impressions | `0x33824f3b` | not tested |
| `clubgetevidence` | Fresh Evidence | `0x469ae579` | not tested |
| `airportheistcateringtruck` | Fully Catered | `0xa077df16` | not tested |
| `gunshoptutorial` | Gear Up | `0x7232f359` | tested: stage 0 no thread, stage 1 no thread, stage 2 no thread |
| `moteldrivetotown` | Girls' Trip | `0xa531e517` | tested: stage 1 no thread |
| `gone_fishing` | Gone Fishing | `0x33824f3b` | tested: stage 0 started (it warps the player itself) |
| `clublaunchparty` | Headliners | `0x2b3a99c3` | not tested |
| `airportheisttailbodybuilders` | Heavy Lifting | `0x33824f3b` | not tested |
| `dealermissingperson` | Here, Kitty Kitty | `0xc66eea94` | not tested |
| `keysbossradarstation` | Hey Arnold! | `0x5032f67c` | tested: stage 1 started |
| `bankheistpreppickupbombs` | Hidden Charges | `0x78a539e2` | not tested |
| `billionairehouseattack` | Home Sweet Home | `0xa5ee01d0` | tested: stage 1 started |
| `billionairevisitlawyer` | Honest Abe | `0x3359d291` | not tested |
| `treasurehuntercharter` | Island Dreams | `0x8b218caa` | not tested |
| `keysmodshoptutorial` | Just a Scratch | `0xd16aeb92` | tested: stage 1 no thread |
| `motelshoppinglist` | Just Moved In | `0x27eb33d7` | tested: stage 1 crashed |
| `keysbossshoprent` | Lab Fees | `0xee1c0c23` | tested: stage 1 started |
| `dirtdiggerdatatheft` | Lawyer Up | `0x33824f3b` | tested: stage 0 waits at stage 0 |
| `airportheisttrainingmontage` | Making Gainz | `0x6db6bc29` | not tested |
| `luciasmomhouseflip` | Mami Knows Best | `0xbfa9d4df` | not tested |
| `robbergetvehicle` | Meet the Heders | `0x25fa704f` | not tested |
| `mechanicintro` | Moses | `0xe0d1fff4` | not tested |
| `moneyhotelmeet` | Ocean Beach | `0x8763e801` | not tested |
| `coastguardcargoship` | Operation Savage Glory | `0x33824f3b` | not tested |
| `motelspeaktomanager` | Overnight Charges | `0x0409ed64` | not tested |
| `moneypartyhard` | Party Hard | `0x21b69146` | not tested |
| `clubheli` | Photo/Shoot | `0x13afe7e4` | not tested |
| `keysbossneighborrent` | Pipework | `0x3b643c5e` | tested: stage 1 crashed |
| `motelcheck` | Play Nurse | `0x5d40b28d` | not tested |
| `airportheistarmouredtruck` | Power Play | `0x7e1f8673` | not tested |
| `introcredits` | Prologue | `-` | not tested |
| `introprologue` | Prologue | `0x2ed3a984` | tested: stage 1 started |
| `billionaireprecinctassault` | Protective Custody | `0x15ecd7ea` | not tested |
| `hangoutpartnerkeyscookout` | Recalibration | `0x24bf52ea` | tested: stage 1 started |
| `clubstealcar` | Ride or Die | `0x24bf52ea` | not tested |
| `bankheistprepstealsafe` | Safe Word | `0xceef416b` | not tested |
| `bankheistpreprescuesafecracker` | Security Expert | `0xbfa9d4df` | not tested |
| `bankheistsetup` | Sinfrontera National Bank | `0xb88073d9` | not tested |
| `slam_dunk` | Slam Dunk | `0xdf503d08` | tested: stage 0 waits at stage 0, stage 1 started, stage 2 started |
| `luciasmomm7` | South Leonida Real Estate | `0xa80d4197` | not tested |
| `dealersyntheticscook` | Spin on This | `0xed466d90` | not tested |
| `billionaireconfront` | Starting From Zero | `0x33824f3b` | not tested |
| `robberdeathambush` | Sunset | `0xa9f4410a` | not tested |
| `introairboat` | Swamped | `0x26095281` | tested: stage 1 started |
| `syntheticslab` | Take Out Kitty Litter | `-` | not tested (low confidence) |
| `billionairemeetboss` | Taking Liberties | `0xbe41b95a` | not tested |
| `airportheistrecruit` | Team Building | `0xe3346c3e` | not tested |
| `bankheistfinale` | The Cartel Heist | `0x5257e213` | not tested |
| `billionairefinale` | The End of the Road | `0xa024dd3f` | not tested |
| `billionairepenthouse` | The End of the Road | `0x3422abae` | not tested |
| `finalecontinue` | The End of the Road | `-` | not tested |
| `bankheistprepcartelkidnap` | The Missing Link | `0xce3e4642` | not tested |
| `motelmudclub` | Thrillbillies | `0x19bc017f` | not tested |
| `airportheistscope` | Too Much Baggage | `0x7a3eb6bc` | not tested |
| `clubscuffle` | Top Billing | `0xb0b4e3aa` | not tested |
| `billionairepickup` | Tourist Trap | `0xeeb48d42` | tested: stage 1 started |
| `dirtracerconvoyrobbery` | Twist Wrist, Smash, Grab | `0x0d78edd4` | not tested |
| `dealerintro` | Tyrone | `0xfa84c3fc` | not tested |
| `keysbosscarcollateral` | Unwanted Attention | `0x7fefabb6` | tested: stage 1 started |
| `billionairepregnant` | VC Baby | `0x4b450f1e` | not tested |
| `airportheistfinale` | VCIA Takedown | `0x5f65cb86` | not tested |
| `clubpromoter` | Watch It | `0x02689bc4` | not tested |
| `clubmeet` | Welcome to Vice City | `0xf5c6c29f` | not tested |
| `motelwakeup` | What's in the Bag? | `0x7ea21af5` | tested: stage 1 no thread |

## Not confirmed

- Whether stage 1 is the right first objective for each mission. Only Slam Dunk and Credit Check had their objectives recorded and seen on screen at stage 1.
- Mission to script pairings marked medium or low confidence may be wrong.
- Missions with a launcher (for example Lawyer Up): started with no stage entry, the mission waits at stage 0 until its launcher runs. A start of Lawyer Up with a stage entry was not tried.
- The stage hashes after stage 1: not listed here; they come from the same table.
