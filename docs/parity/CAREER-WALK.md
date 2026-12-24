# The career from start to end

`make career-walk` plays the career on the installed data, without rendering: car purchase, garage, stages 1 to 5
with every event, sponsor, outrun, unique part, shoot, shop and message, a save and reload in each stage, and the
ending. It does this three times: everything, the shortest way, and hidden races only when nothing else is left (with
a lost first try at every second race). Each offered event is compared with the conditions below. `WALK_ARGS="-s DIR"`
also writes the data homes `DIR/stage1` to `DIR/stage5`, saved just before the last race of a stage, to look at the
transitions in the game. Start the game with `XDG_DATA_HOME` set to one of them and `--career-dev 1 --career-dev-tour`: the automation then also shows the race movies, signs the
first sponsor and enters hidden races.

## Conditions [executable]

| What | Rule | Where |
| --- | --- | --- |
| Win counters of a stage | world events without the SUV ones; URL; sponsor | `0x5004D0`, `0x500520`, `0x5005A0`, filled at `0x513390` |
| Event list | nothing in stage 0 before the car purchase | `0x527D30` |
| Hidden events (`+0x7F`) | in the list, not on the map: the player finds them | `0x52804B`, `0x532C25` |
| SUV events (`+0x0D`) | only while driving an SUV | `0x527CAB`, `0x532C42` |
| URL event, mode 3 | world wins >= argument >> 16 | `0x513510` |
| URL event, mode 4 | required covers, and world, sponsor and URL wins >= argument bytes 1, 2 and 3 | `0x513510`, `0x513490` |
| Last race of the career | after the race it names; it is then the only event | `0x527C92`, `0x527DCE` |
| Stage end | last race (`+0x28`) and required covers; without a last race all events of the stage | `0x532C60`, `0x5130A0` |
| Shop | stage >= `+0x9D`, and by `+0x9C`: always, race `+0x74` won, or that many URL, world or sponsor wins | `0x513110`, `0x512870` |
| Part level | types 2, 3 and 4: world, URL and sponsor wins (count, stage << 16) | `0x5153A2`, table `0x515450` |
| Contracts | world wins >= stage `+0x1C`; average reputation per win of the stage before | `0x500670`, `0x5005E0`, `0x4A4610` |
| Messages 12, 10, 9 | world, URL and sponsor wins (count, stage << 16) | `0x501370` |
| Messages 5, 6 | first outrun won, first outrun lost | `0x529BD0` |
| Movie before a race | race `+2`; `Scene20` is followed by the drift lesson | `0x499B7E`, `0x53D6A1` |
| Movie after a race | race `+4` when won; else `Scene07` and `UpperClass` on stage 1 -> 2; else `Scene15` or `Scene16` after the last race | `0x513A50`, `0x53D82E` |

The visible world events of stage 5 are one fewer than its last URL event asks for, so at least one hidden race has to
be found to finish the career. Without hidden races the career cannot end under these conditions.

## Older saves

A save written under the earlier rules stays playable. A stage that is complete under the present rules ends when the
career is continued. If the last race of the career was already won, the other events stay available until its conditions
are met. A shop or part whose condition belongs to a finished stage counts as open. A career whose unique wheel is in
none of the wheel archives could not be continued; it now loads with the factory wheel.

## Differences that remain

- Retail offers a limited number of world events of each kind at a time and picks them at random (`0x527AA0`,
  `0x527BB0`, stage `+0x30` to `+0x37`). The port offers all of them. The order in which a player can win is freer; the
  conditions above are the same.
- Retail keeps shops off the map, and closed, until the player has discovered them (`+0x51`, `0x51313A`). The port opens
  them with the stage.
- `THE_UNIQUES_SHOP` belongs to stage 10 and never opens.
- Body kits, wheels and hoods of the port's own body shop have no price or level condition yet.
- The unique wheel LIVIA is not offered, because the wheel loader cannot address it (see CAREER-SHOPS.md).
