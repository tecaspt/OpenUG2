# Career shops: upstream and this port

Compared with upstream `development` at `05eb4ccc` (its provenance rows SHOP-01
to SHOP-12). Upstream's shops are the work of the OpenUG2 project; what came from
there is named below and in the files concerned.

| Feature | Upstream | Here | Kept |
| --- | --- | --- | --- |
| Body part price and gate | Every part at its group's level 1 price and gate | Free and open before; now each part's own level from the parts table | Idea from upstream, with the real level, name and order of each part |
| Lock icon | Over a locked choice, and over a category with nothing open to buy | Only on paint, vinyl and reward screens before | From upstream; categories follow the count at `0x539d00` |
| Quit Game | Asks "Quit to Main Menu?" and opens the main menu (its choice) | Asks "Are you sure you want to quit?" and closes the game, as `0x558b70` does in the front end | Ours; the buttons now read Quit Game and Cancel (`0x558bc0`) |
| Mouse on the button bar | Back, Continue and Quit Game take a click and light up under the pointer | The same three take a click on every front-end screen | Ours |
| Part cameras | All 42 rows, copied into a header | The same rows, read from the user's executable at run time | Ours; the first mapping of the rows came from upstream |
| Camera field reading | Fitted to a console frame | Traced: `0x4a5510`, `0x4c1d40`, `0x4c1fa0` | Ours |
| Room placement | Turntable moved down the room for each shop, fitted | Room at the origin, turntables turning about it (`0x4a73c1`, `0x4d82d0`) | Ours |
| Floor mirror | Room mirrored in the floor plane, on at reflection level 1 | Room and car mirrored, retail blend, on at level 2 | Ours |
| Window tint | Colour from the material record, darkness chosen | The whole material record is used for the glass (`0x61f700`) | Ours |
| Trunk audio, neon, doors, hydraulics, purge | Shown by its own effects, angles and timing chosen | Layouts and components, traced neon, door and purge data, spinners, split hoods, gauges | Ours |
| Paint and vinyls | Swatches, one vinyl | All paint targets, four vinyl layers, decals | Ours |
| Performance | Package price is the sum of its parts | The same sum less the retail 10% package discount | Ours |
| Body kit presets | One entry fits bumpers and skirts together | Not in the career shop: retail has no such entry (`0x545b50`) | Ours |
| Shop gates | Entering one shop finds every shop of its type up to the stage | A shop counts as found from the stage that opens it | Neither is retail; see below |
| Button to enter | Within 14 m and below 3 km/h | The shop's own trigger zone | Ours |

## Open

- Level 1 to 3 gates of type 1 name one shop that the player must have found.
  Neither version records the visit.
