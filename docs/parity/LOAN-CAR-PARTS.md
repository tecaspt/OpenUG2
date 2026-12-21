# Career loan car parts

The opening loan car is `350Z / DDAY_PLAYER_CAR` in GLOBALB chunk `0x30220`. The reference image is local owner material and is not included here.

## Retail loading and database

At `0x4df1fd` the front end selects the preset and calls `0x637270`. At `0x6372e0` the loader reads `[preset + 0x4c + 4*slot]` for slot 0 through 169 (`0x637365–0x63736c`); `0x6372ed–0x6372f9` passes the car type, slot and hash to `0x61b980`, then `0x63730d` installs the resulting part pointer at `[config + 0x590 + 4*slot]`. Zero clears the part and one is a sentinel; slots 25 and 97–104 are special-cased at `0x6372fe–0x63732d`. Slot 8 is refreshed at `0x637341–0x637360`. The 170-entry slot-to-database-type table at `0x802960` is used by `0x61b996`. Consequently **every preset part offset** in `0x4c..0x2f0` maps to slot `(offset - 0x4c)/4`; this is the retail slot number, not necessarily its database type. `0x48` is performance level, and the bytes at `0x2f4..0x337` are performance flags, not part slots.

In the examined GLOBALB, `0x34604` part records start at file offset `0x70c54c` and are 14 bytes. The key is at +0, database type at +4, level and variant at +5, display name index at +8, attributes at +10 and model descriptor index at +12. Names use the `0x34606` pool at `0x6e0ae8`. Model descriptors are in `0x3460a`; `0x634994–0x634a43` constructs model keys. These offsets are for the examined asset file; chunk IDs are the portable identifiers.

| Offset | Slot | Hash | Database record and interpretation |
|---|---:|---|---|
| 0x04c | 0 | 621919cb | `0x712cfc`, type 0, BASE KIT00 |
| 0x070 | 9 | 117e4a59 | `0x7132e4`, type 9, TWISTER, carbon attribute, model `350Z_STYLE07_HOOD` |
| 0x08c | 16 | 5306e1a1 | `0x731360`, type 16, ACE, model `EXHAUST_STYLE08_LEVEL1` |
| 0x0c0 / 0x0c4 | 29 / 30 | 025f1121 | `0x72d968`, type 28, CP-FTUNE R; group RACINGHART, model `RACINGHART_STYLE07_20_26` |
| 0x0cc | 32 | aa4042e6 | `0x7139c8`, type 30, STOCK mirrors, KIT00 |
| 0x1c0..0x1cc | 93..96 | c8d313ac | `0x734f7a`, type 51, CARBON FIBRE NONE |
| 0x270 | 137 | 8f8eed79 | `0x71943c`, type 52, HKS USA decal |
| 0x290 | 145 | 62f852bb | `0x71982c`, type 52, SPARCO decal |
| 0x2d0 | 161 | 6411a0f4 | `0x723f30`, type 58, NO HYDRAULICS |

Other named slots and their values are listed in [PRESET-CARS.md](PRESET-CARS.md); the arithmetic above supplies their exact retail slot numbers. Database display names are not necessarily the strings whose hashes are stored in the preset.

## Assembly and remaining gaps

`pc_load` retains the raw nonzero words and decodes the appearance. `ch_loan_look` applies kit and library encodings. The career car switch copies the resulting car configuration and wheel selection; `n2_load_car` filters 350Z meshes and `n2_mod_assemble` attaches the spoiler and exhaust library meshes at the car sockets. The selected body is KITW02, lights are STYLE02/STYLE04, spoiler is STYLE02, hood is STYLE07 and exhaust is STYLE08; both exhaust sockets receive the shared tip. Rims select RACINGHART STYLE07, with their authored material because the rim paint slots are unset. Body paint and the ART_F_6 vinyl use the existing career paint and vinyl paths. The selected front/rear bumper and skirt follow KIT00. A STYLE01 plate mesh is attached.

The raw preset preserves all part hashes, but not every retail part has a rendered equivalent. Medium window tint, hood and sponsor decals, and the owner's `UNDRGND2` plate lettering are not fully represented by this path. Interior and audio selections are not all visible or implemented. The raw-word regression check verifies preservation, not complete rendering of those parts. CPU assembly proves mesh selection and attachment, not visual parity in a game frame.
