# Career car lot logo and rotation

Source is the retail capture `reports/parity/car-fx/speed2-mem-mainmenu.local.bin`,
with `FRONTEND/FrontB.lzc` and GLOBALB from the same installation. The installed
`speed2.exe` has protected on-disk instructions at these addresses. The capture
starts with two little-endian words, section VA `0x401000` and size `0x382000`,
followed by the decrypted section at file offset 8. For the code addresses
below, use `objdump -D -b binary -m i386 -M intel --adjust-vma=0x400ff8`.
Map strings and registration data through their own section headers
(`.rdata` at file offset `0x382010`, VA `0x783000`, and `.data` at file
offset `0x3e7018`, VA `0x7e8000`).

- Registration at `0x7f80f4` pairs `UI_CareerCarLot.fng` with factory
  `0x4fc0b0`. The constructor at `0x4f9930` calls `0x4ee1a0`, which
  resolves the `ManufacturerLogo` and `CarBadge` images and stores them
  separately. FNG nodes 60 and 59 are GUIDs `0xdcac4` and `0xdcac7`.
  Both use `White_16x16_box.tga` as authored placeholder art. Node 60 is
  an image (128 × 64), with opaque white tint.
- The manufacturer request at `0x4afe16` and model request at `0x4afe6c`
  both call `0x511e60`. The requests look up the resulting texture keys at
  `0x4afe22` and `0x4afe78` and apply them at `0x4afe36` and `0x4afe8c`.
  Each failed lookup instead applies `GENERICPLACEHOLDER` (string `0x790324`,
  fallback calls at `0x4afe52` and `0x4afea8`).
- At `0x511e73` the car index selects a `0x890`-byte record.
  `0x610170` returns the make string at record offset `0xc0`.
  `0x511e8e` builds the default `CARSELECT_MANUFACTURER_%s` key, while
  `0x511f40` builds the default `SECONDARY_LOGO_%s` model key.
  The formatter at `0x50b990` hashes the formatted string via `0x43db50`.
  GLOBALB chunk `0x34600` holds the same records after eight padding bytes.
  MIATA and RX7 share MAZDA (`0xc332ae6d`). COROLLA uses TOYOTA (`0x3ad994a0`).
- `0x570a30` reads the build region at `0x864f24`. The country lookup
  at `0x571380` maps region 0 to US and 3 to JP. `0x570a40` recognizes
  the European group (1 and 5–9), whose country lookup at `0x5713bf`
  uses the selected European language. The language table at `0x7f7020` uses
  index 0 for English. The language switch stores the index at `0x512408`.
- Make selection returns the record's default for region 0 (branch
  `0x511ea1`). The European group selects VAUXHALL for CORSA (index 7)
  with English (`0x511eb9–0x511ecc`) and OPEL with another language
  (`0x511f22–0x511f2c`). Japan selects NISSAN for G35 (index 23,
  `0x511edf–0x511eee`) and TOYOTA for IS300 (index 14,
  `0x511efc–0x511f0b`). The remaining non-US regions also select OPEL
  for CORSA (`0x511f19–0x511f2c`). Other make keys use the car record.
  The separate model-badge branch starts at `0x511f3a` and ends at
  `0x512042`.
- Lot left/right messages at `0x4ede11` and `0x4edff4` reach
  `0x4affa0` and step the car list. The lot preview is submitted to the
  shared GarageMain path at `0x4ee058`. GarageMain samples horizontal
  pointer motion at `0x4a5e16` while the second mouse button is held
  (button state at `0x5bf911`), multiplies it by 0.5 (`0x784260`),
  then integrates orbit yaw at `0x4d8a60` using frame seconds and a
  multiplier of 60 (`0x787590`). `0x4d8b2a` wraps at 360 degrees.
- Host adaptation uses A/D for signed unit input and applies the inverse orbit
  angle to the model. The arrow input continues to browse the list.
- OpenUG2 infers the manufacturer region from data files. Dutch or Danish
  selects Europe, Japanese without those files selects Japan, and Korean,
  Chinese or Thai data selects the remaining non-US branch. Roots without
  these markers default to the US branch. The local European root includes
  Dutch, Danish and Japanese. The career region selector chooses an unlock
  column by car availability. Mixed or stripped roots can differ from their
  original executable's region.
