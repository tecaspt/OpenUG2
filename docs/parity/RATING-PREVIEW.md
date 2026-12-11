# Performance shop rating preview

## Decrypted capture

Source is `reports/parity/car-fx/speed2-mem-mainmenu.local.bin` in the
development workspace. The capture contains little-endian address/size pairs
followed by region bytes. The code region starts at `0x401000` and the data
region containing the bar vtable starts at `0x783000`.

- `0x54ff90` refreshes the package-screen bars using acceleration
  `0x5b53a0`, top speed `0x5b6a20` and handling `0x5b5490`.
  It normally evaluates both physics records at `0x8389e0` and
  `0x8392d0`. The branch on the focused entry's byte at `+0x22`
  evaluates the same record for both values.
- The package screen initializes three bars with vtable `0x79ae30`
  at `0x559cf8`. Slot `+0x18` points to draw `0x527170`.
  Binding at `0x547a00` uses the ordinary rating objects and additionally
  resolves `accel_preview`, `top_speed_preview` and `handling_preview`.
- The solid segment ends at the lower rating. The delta covers the absolute
  difference, using `ToGreater` (`0x79b8ac`) for an increase and
  `ToLesser` (`0x79b8b8`) for a decrease. Equal values hide the delta.
  The bar initializer subtracts two 46-unit margins from the backing width.
  Preview draw subtracts another 8, starts the fill 8 units farther right
  and moves the handle with the outer edge.
- FrontB's `UI_ChoosePerformancePackage.fng` contains the three named bars
  under group GUID `0xe1240` and supplies both delta scripts on each
  preview node. The category and individual-parts packages lack this
  three-bar panel.

## OpenUG2 mapping

The career host rates the installed components and a temporary component mask
for each open package using `crat_rating_parts`. The mask projection shares
the purchase path's exclusion and install order. Browsing leaves the save
untouched. Locked and already-installed packages, Choose Individual Parts and
unavailable predictions show the installed rating alone when available.
The package page consumes the snapshot while browsing and after a purchase.
