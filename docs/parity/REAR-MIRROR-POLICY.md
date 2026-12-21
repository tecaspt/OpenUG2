# Rear-view mirror visibility

Retail's HUD flag builder checks the rear-view option byte at `0x83aa18`
at `0x60047c–0x600485`, then requires the player byte at `+0x249` to be
zero at `0x600487–0x60048f`. It reads the player's camera option at
`0x600491–0x600497` and sets HUD flag `0x1000` at `0x6004a7` only for
options 0 or 1 (`0x60049e–0x6004a5`). These are bumper and hood; close,
far and drift are 2, 3 and 4. The meaning of the player byte is not yet
identified, so it is not mapped to a host field. Existing host restrictions
for overlays, presentations and detached views still apply.
