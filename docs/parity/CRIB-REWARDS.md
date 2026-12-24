# Crib reward viewers

Retail executable addresses use VA = file offset + 0x400000.

- The submenu builder at `0x4afc1b` calls `0x510d50(2)` for DVD availability. The DVD entry's vtable at `0x790e30` points to `0x4afb20`, which calls `0x53ddf0`. That function sets the mode at `0x838578` to 2 and opens `UI_MagazineSelect.fng` through the string at `0x799f94` (`0x53de10`–`0x53de24`).
- The builder at `0x4afc76` calls `0x5009e0` for sponsor availability. That function counts eight nonzero records at offsets `0x73c0` through `0x7adc`, stride `0x104` (`0x5009e0`–`0x500a3e`). The sponsor entry's vtable at `0x790e38` points to `0x4afb40`, which opens `UI_RewardsSponsor.fng` using the string at `0x790d2c` (`0x4afb4a`–`0x4afb56`).
- The sponsor screen populates its logo and name at `0x495d49`–`0x495de7`, signing amount at `0x495e63`–`0x495e76`, URL purse at `0x495e7b`–`0x495e9e`, race purse at `0x495ea3`–`0x495eb6`, and sponsor information at `0x495ebb`–`0x495ee2`.

- The selector gets the selected award's `+0x28` key, appends `_TITLE` and `_BODY`, and binds those strings at `0x54b1c1`–`0x54b1f6` for both modes. It changes its header according to mode at `0x54b178`–`0x54b1bc`. The port now uses the magazine award keys as well as the DVD keys.

The host stores newly captured magazine and DVD images per profile and shows
them in the reader. Older awards without an image retain their existing fallback.

The crib opens `UI_CribRewardOptionsMain.fng` at `0x495c9e`. Its builder
`0x4afbc0`–`0x4afcd1` always inserts magazine, DVD and signed sponsor entries,
in that order, with label keys `c7993f9a`, `7647b08c`, and `e0004602`.
It sets each entry's byte `+0x22` when its count is zero. For covers,
`0x510d50`–`0x510de6` counts award records of types 1/3 (magazine) or 2/4
(DVD) whose matching progress record has byte `+6` equal to 1. The submenu
passes 1 and 2 respectively. Thus unearned categories remain present but are
disabled. Their exact retail presentation remains partly unverified.

The current port maps earned magazine and DVD masks and nonzero signed sponsor
records to those category counts. Existing cover and sponsor models supply the
viewer lists. See `CAREER-COVERS.md` for award progress and `SPONSORS.md` for
sponsor records. Exact retail cover composition remains unverified.

The shared input handler checks the focused entry's `+0x22` byte at
`0x543da3`–`0x543ddb` and does not dispatch acceptance when it is set.
The presentation routine branches on that byte at `0x51df00`–`0x51df31`
and calls `0x51cf70` for two objects; the lock icon's tracks are traced below.
The sponsor list builder at `0x4afd18`–`0x4afdd4` walks records in order,
stride `0x104`, through the current stage and inserts nonzero records. The
port now holds up to eight known stage sponsors instead of truncating at five;
it stops at the current stage inclusive and resolves each saved key against the
current sponsor catalogue.

The disabled presentation selects animations by name on two objects at
`0x51df00`–`0x51df31`; `0x51cf70` finds and starts the named animation rather
than directly setting opacity. This does not establish a particular alpha. The selector refreshes
the selected award's text at `0x54b150`–`0x54b201` and opens the viewer at
`0x54b259`–`0x54b28a`; these paths do not establish the saved photo format.

The sponsor viewer passes the current-stage global `0x862838` to `0x500a40`
at `0x495e7b`–`0x495e9e`, independently of the selected sponsor. The helper
returns the first matching stage/type-2 race purse, or zero (`0x500a40`–
`0x500a99`). The displayed URL purse therefore stays fixed when changing sponsors.

Reward entries initialize byte `+0x20` to zero at `0x51f697`, while the
builder sets the separate availability byte `+0x22` at `0x4afc04`, `0x4afc5f`
and `0x4afcbd`. Navigation checks `+0x20`, not `+0x22`, in both movement
paths (`0x51fa23`–`0x51fa28`, `0x51fa6e`–`0x51fa73`, `0x51faf8`–`0x51fafd`,
`0x51fb32`–`0x51fb37`); the shared input handler calls them at `0x543f0c`–
`0x543f17` and `0x543f5e`–`0x543f71`. Locked categories can therefore receive
focus but cannot be accepted. The port now preserves this distinction.

The disabled branch starts `SHOW` on its first object and `HIDE` on its
second (`0x51df0e`–`0x51df29`; strings at `0x78f614` and `0x79053c`).
Those names alone do not establish the animation tracks or their appearance.
The shared handler checks the first boundary before moving left
(`0x543efc`–`0x543f17`), while right calls the movement helper even at the
last boundary (`0x543f52`–`0x543f71`). The helpers select clamping or
wrapping according to list byte `+0x2c` (`0x527730`–`0x527764`):
`0x51f9f0` clamps and `0x51fac0` wraps. The viewer constructors are traced below.

The package is `FRONTEND/FrontB.lzc` chunk `0x4ade00`: 49 nodes,
including the authored Reward Options header and carousel template [data].
The category gate counts all eight sponsor slots, even beyond the current
stage; the viewer separately restricts its list to the current stage. The
port opens the viewer when the gate permits it even if its reconstructed
catalog cannot resolve a saved sponsor. In that case the viewer is empty;
retail's presentation of an empty or unrecognized record is UNVERIFIED.
Saved-photo composition remains UNVERIFIED.

For an empty reconstructed sponsor viewer, the host hides the record-dependent
fields and authored sample text rather than displaying stale placeholders. This
is a host fallback, not a claim about retail's empty-list presentation. The
current career save retains sponsor keys.

For a viewer with no resolved sponsor pointers, `0x4afd44–0x4afdb5`
inserts no entries and still calls list vtable slot `+0x20` with zero at
`0x4afddc–0x4afde4`. The list constructor installs vtable `0x79c0f4`,
whose slot `+0x20` is `0x538a30`. Its empty circular list makes the computed
first-entry pointer equal the list object itself (`0x538a35–0x538a49`), and
the routine subsequently reads entry offsets from that pointer and passes it
to slot `+0x14` (`0x538a65–0x538a74`, `0x538aef–0x538b04`). That slot is
`0x52f680`, which can read the presumed entry's `+0x10` object and its
`+0x10` field (`0x52f700–0x52f727`). The actual list's `+0x10` was resolved
from the package in its constructor (`0x5438f7`). For the constructor call
at `0x552330`, list `+0x20` instead contains pointer `0x79c974`, and list
`+0x30` starts at zero (`0x543880`, `0x5438af`). When those values are still
intact, `0x52f700–0x52f717` takes its early return before dereferencing the
presumed entry object. With zero entries, the following `0x538080` call
hides three scrollbar objects (`0x538109–0x538127`). This does not determine
the remaining screen fields or cover other package and state histories. The
list constructor initializes the selected pointer to zero (`0x54388d`), and
the early return does not replace it. The sponsor screen's vtable slot `+0x10`
is `0x495d30`, which calls the null-aware base update and then dereferences
the selected pointer at screen `+0x58` without a null check
(`0x495d3b–0x495d43`). Thus invoking that update with an unchanged empty
list would fault; this does not establish whether another event selects an
entry before the update in every retail flow. The host's empty-view fallback
remains deliberate. In the inspected `UI_RewardsSponsor.fng`, the event
handler's `0x0013c37b` script posts `0x35f8620b` at time 180 [data]; the
shared handler dispatches that message to screen vtable slot `+0x10`
(`0x543e6c–0x543e7b`). This identifies one route to the update when that
script runs; it does not establish that the list is still empty at that time.
During package loading, `0x5558ed–0x555904` applies visitor `0x79aaec` through
`0x504880`; that visitor's `+4` slot is `0x517ee0`, which selects the `INIT`
script hash `0x001744b3` and starts it at time zero. In the inspected sponsor
handler, `INIT` has zero duration and no events, while the separate `CALL`
script has the delayed event above [data]. Thus this particular loader pass
does not itself establish that `CALL` runs. Other package-stack operations or
messages may start it.
The queued package replacement created by `0x51ab20` sets operation bits
1 and 2. Its consumer `0x5559c0` removes the old package through `0x5362e0`
and loads the replacement through `0x555860` (`0x555a4b–0x555b85`); the
other operation-bit branches do not run for that value. This route therefore
reaches the `INIT` visitor above without directly selecting `CALL`. The
literal `CALL` string has several other users, including explicit script
starts in other screen handlers, so this does not exclude an indirect or
later start for the sponsor package.
The attachment routine also applies visitors `0x79ab84` and `0x79ab8c`
after registering the package (`0x54e541–0x54e571`). Their `+4` slots
are `0x566240` and `0x51c860`, respectively. The former handles nodes of
type 7 and can broadcast `0xc3960eb9`; the latter hides nodes whose flags
include `0x40` and adjusts their flags (`0x566240–0x5662b4`,
`0x51c860–0x51c88e`). Neither visitor directly selects the `CALL` script.
The type-7 visitor can also call `0x566020`. If `0x8650a8` is nonzero,
that routine immediately broadcasts `0xc3960eb9`; otherwise it allocates
a `0x138`-byte object and passes the visitor's formatted string to
`0x54bf70` (`0x566020–0x5660d1`). The latter copies that string into
the new object's `+0x35`, initializes fields and calls `0x531df0`
(`0x54bf70–0x54c02c`). A later routine, `0x5660f0`, can release the
object and broadcast `0xc3960eb9` (`0x566197–0x566229`). These shown
instructions do not directly select `CALL`; nested calls, message handling
and the timing of the later routine still need tracing.
The frontend update `0x5663b0` calls `0x5662c0` only when `0x8384c4`
is nonzero; that function calls `0x5660f0` at `0x56636d`. On this route
the possible cleanup broadcast precedes the update's `0xc98356ba` and
conditional `0x9803f6e2` broadcasts (`0x5663ba–0x5663f4`). The cleanup
itself also requires nonzero `0x8383ac` and `0x8383a4` and a successful
completion condition (`0x5660f0–0x566175`), so the call does not imply a
broadcast on every update.
Another cleanup at `0x511bc0` checks that the object exists and its `+0x34`
byte is zero, then clears both `0x8383ac` and `0x8383a4` while releasing
it (`0x511bc0–0x511c37`). A linear scan finds these clears and the
`0x566020`/`0x5660f0` writes above as the explicit literal-address stores
to those two globals. Adjusted-address and indirect stores remain possible.
The handler at `0x55afe0` recognizes `0xc3960eb9` and can call that other
cleanup when the selected string at its computed address is nonempty
(`0x55afe3–0x55b042`). This is one possible effect of the broadcast, not
evidence that the sponsor screen itself uses that handler.
The shared Select handler reads byte `+0x22` of screen `+0x58` before its
empty-list check (`0x543d98–0x543dbd`), so Select with that pointer still
zero would also fault. By contrast, its directional branches first check
the circular list sentinel (`0x54402c–0x54404d`, `0x54406a` onward).
This narrows the behavior of an unchanged empty list without proving which
events can be delivered before the screen is closed or rebuilt.
The list vtable's `+4` update, `0x538940`, returns immediately when the
next pointer is the sentinel, before inspecting the selected pointer
(`0x538944–0x538957`). Its separate `+0x10` indexed selector `0x52f7c0`
also gets that sentinel from `0x43be60` for an empty list; with the same
constructor-initialized bytes `+0x20` and `+0x30`, it returns before writing
the selection (`0x52f840–0x52f868`). After building the list, the remaining
visible constructor instructions through `0x4df918` do not directly write
screen `+0x58` or call `0x4afd00` again. Calls into other subsystems and
later events can still change state, so this does not establish a fault in
every execution.

There is a separate pointer-input path through that list's vtable `+0x18`.
The shared handler dispatches message `0x9803f6e2` to `0x538b80` without
the directional branches' sentinel check (`0x543fe4–0x543ff3`). That slot
updates its scrollbar state through `0x538130`; for a resulting step of
−10, −1, 1 or 10 it calls `0x51f9f0` or `0x51fac0` according to list
byte `+0x2c` (`0x538b80–0x538bd5`). Both use list `+0xc` as the current
entry and, if it is still zero, follow a link through that null pointer
before reaching the selection callback (`0x51f9fc–0x51fa18`,
`0x51fa47–0x51fa60`, `0x51facc–0x51faea`, `0x51fb08–0x51fb24`). The
zero-entry path hides the scrollbar objects, but the hit-test route
`0x52d100 -> 0x52d020 -> 0x51d9f0` tests geometry without directly checking
the hidden flag set by `0x50ca00`. Whether that message and a qualifying
scroll step can occur with the actual package and input state remains open;
this is a conditional null-dereference path, not a runtime observation.

The three objects hidden on the empty-list branch are specifically the
scrollbar thumb and its two arrow objects: their pointers occupy scrollbar
`+0x44`, `+0x48` and `+0x4c` (`0x538109–0x53811f`). The input routine
first tests the thumb, then the track at `+0x40` (`0x538148–0x5381d1`).
When not dragging and the repeat interval has elapsed, it tests the two
hidden arrow objects and writes step −1 or +1 on a hit
(`0x538206–0x53822e`, `0x52e470–0x52e4b4`). Each hit test additionally
requires the selected pointer-button state to be nonzero before checking
geometry (`0x52d100–0x52d157`). A track hit can set a page step of ±10
according to the pointer position relative to the thumb (`0x52e670–0x52e762`).
These are further prerequisites for the conditional path; package geometry,
event delivery and the state histories still need to be established.
The frontend update at `0x5663da–0x5663f4` broadcasts `0x9803f6e2` through
`0x55dc50` when `0x5bf940` reports input activity. The latter returns true
when either of the two button bytes selected by the hit test is nonzero
(`0x5bf940–0x5bf9a7`), among other conditions. The broadcaster collects up to
32 registered entries with nonzero `+0x18`, then dispatches to those that
also have nonzero `+0x14` (`0x55dc50–0x55dcd5`). This links a qualifying
button state to a broadcast, but does not establish that the sponsor screen
is registered and receives it at the relevant time.
Broadcast delivery passes through `0x55b5c0` before the screen's virtual
message handler. For `0x9803f6e2`, `0x54e5b0` consumes the message when
screen `+0xc` is nonzero; otherwise the later check returns without calling
the handler when the package at screen `+0x18` has a zero dword at `+0x1c`
(`0x55b5ee–0x55b5fc`, `0x54e5e6–0x54e690`,
`0x55b737–0x55b751`, `0x55bc63–0x55bc75`). The base constructor clears
screen `+0xc` and copies its factory argument's package pointer into screen
`+0x18` (`0x551e04–0x551e1f`, `0x50b7e9–0x50b821`). Later modal and
package state changes can alter these conditions. In particular, when global
byte `0x838521` is nonzero, `0x55b5c0` first looks up the screen's package
by name and clears its `+0x1c..+0x28` dwords if found
(`0x55b5c0–0x55b5eb`). This can suppress the pointer message on that route;
the lookup result and the global byte's state are additional prerequisites.
A literal-address scan of the decoded executable finds one explicit set of
that byte, in the `0x4fbee42a` branch at `0x4f2aa4–0x4f2ac1`, and three
explicit clears: `0x4b93b8` when `0x5f00f0` returns zero, and
`0x55b6b3`/`0x55bb9e` in the `0x2c0e485a`/`0xf764cbe7` message paths
(`0x4b93a0–0x4b93b8`, `0x55b66b–0x55b6b3`,
`0x55b95d–0x55b963`, `0x55bb99–0x55bb9e`). Indirect or adjusted-address
stores and the timing of those paths remain separate questions.
The `0xf764cbe7` clear also looks up `UI_PC_Help_Bar.fng` (the string at `0x790000`);
if found, it sets all four of that package's `+0x1c..+0x28` dwords to
`0xff` (`0x55bb99–0x55bbc3`). One sender is conditional on both receiver
bytes `+0x51` and `+0x124`: it clears the former and sends the message to
the name at `0x8384e0` (`0x4e6b4d–0x4e6b7c`). The send helper looks up
the named node and invokes its handler only when both node `+0x18` and
`+0x14` are nonzero (`0x55dda0–0x55ddcd`). These conditions identify a
possible reset route, but do not establish that it runs during the sponsor
viewer or that the looked-up package is the sponsor package.
The sender's constructor clears both bytes (`0x4e65f6–0x4e663c`); its
`0x4fbee42a` message branch sets both to one (`0x4e689c–0x4e68ae`).
Thus receiving that message can prepare the later conditional reset send,
subject to intervening writes and message delivery. A separate path sets
`+0x51` alone at `0x4e695a`, so that byte alone does not establish that
the reset will be sent.
On the replacement route, `0x51ab20` saves the outgoing package's `+0x1c`
in the queued operation and clears the outgoing package's four dwords at
`+0x1c..+0x28`. The queue consumer passes that saved value to `0x555860`,
which assigns it to the replacement package's same four dwords
(`0x51ab53–0x51ab67`, `0x51abc1–0x51abca`,
`0x555b6c–0x555b85`, `0x555925–0x555937`). Thus the sponsor package's
initial mask on that route comes from its predecessor, rather than a fixed
constant. Other queued operations can subsequently transfer mask bits between
packages (`0x555c19–0x555c4d`, `0x555c9d–0x555cc7`); the mask at a
particular pointer event still depends on those operations and their timing.
A scan of the existing linear disassembly for explicit memory destinations
at displacement `+0x1c`, using all base registers and common integer store
and read-modify-write mnemonics, yielded 3,132 candidates including stack
stores. Receiver provenance for those candidates has not been exhaustively
traced; implicit stores, overlapping wider writes and adjusted bases are not
covered by that count.
The shared Select path can temporarily clear the outgoing package's `+0x1c`
and `+0x24` through `0x52fbf0`, leaving `+0x20` unchanged and setting screen
byte `+0x14c` (`0x543e17–0x543e35`, `0x52fbf0–0x52fc28`). On message
`0xe1fde1d1`, the shared handler first calls `0x52fba0`, which, when that
byte is set, restores package `+0x1c` and `+0x28` from `+0x20`; only then
does it dispatch the stored message to the selected entry
(`0x5440bf–0x54411d`, `0x52fba0–0x52fbda`). If the sponsor entry is
selected and its stored message is Select, its handler requests the package
replacement (`0x4afb40–0x4afb56`). Therefore this route can carry the
restored value into the replacement, assuming the package and selection have
not changed in between; the temporary clear alone does not establish a zero
mask in the sponsor viewer.
Two explicit send sites for `0x4fbee42a` have additional prerequisites.
The handler at `0x4f2840` sends it to the name at receiver `+4` only for
message `0x0c407210` with a nonnull argument whose `+0x10` is
`0xda473d2f`, and only when global `0x835fbc` is nonzero
(`0x4f2875–0x4f28ba`, `0x4f29bc–0x4f29f0`). A separate handler receiving
`0x4fbee42a` sets receiver bytes `+0x100` and `+0x10c`; on a later
`0xc98356ba` message it clears `+0x100` and sends `0x4fbee42a` to the
`UI_OLEAMessenger.fng` (the name at `0x7902a0`) if `+0x10c` is still nonzero
(`0x4e7108–0x4e715f`, `0x4e71a4–0x4e71b0`,
`0x4e7316–0x4e735a`). These are conditional routes; their actual delivery
history must still be established for the sponsor flow.
That latter handler permits both messages through its `+0x10d` gate even
when global `0x838521` is nonzero and sets that gate
(`0x4e6c61–0x4e6ca1`). This does not bypass the separate package-node
delivery checks or prove that either message reaches the handler.
The nonzero test at `0x4f29db` reads the second dword of the block at
`0x835fb8`. Six visible block copies each write `0x9f` dwords there
(`0x4a0fd9–0x4a0fde`, `0x4a104b–0x4a1050`,
`0x4bd79e–0x4bd7a8`, `0x4e7300–0x4e730d`,
`0x4e76b2–0x4e76bc`, `0x4e7c30–0x4e7c38`). Five obtain their
source from `0x49e870`; the `0x4a104b` copy obtains it from `0x4a0f40`.
Their source values, other possible writers and execution order remain to be
traced before the test's value can be inferred for a particular flow.
The second source dword from `0x49e870` starts at zero with the rest of
the `0x9f`-dword local block. For a nonzero input, the routine compares a
copied input-derived string against the `+0xc` strings of up to five nodes
obtained by index from the list at `0x86a834`. On the first equal string it
sets that dword to one; otherwise it remains zero (`0x49e881–0x49e890`,
`0x49e9ad–0x49e9eb`, `0x49ea0c–0x49ea1a`, `0x5847f0–0x584817`).
`0x4a0f40` itself calls `0x49e870` and copies its result unchanged
(`0x4a0f4c–0x4a0f77`), so the same observation applies to its copy.
The compared string comes from `0x73ead0` via `0x43dbd0`
(`0x49e896–0x49e8a6`). The list's contents and possible other writes to
the destination still need tracing before predicting a particular reset.
The list can change after initialization: `0x58d150` searches its `+0x10`
chain by node `+8` and `+0xc`, and unlinks the matching node when
`0x58a660` returns a positive value (`0x58d197–0x58d1ff`). One call
passes the singleton returned by `0x58f6d0` at `0x58fbd7–0x58fbde`;
this establishes a removal path, not the list contents at reset time.
The singleton starts with an empty circular `+0x10` list on its first
initialization (`0x58f6d0–0x58f732`). On a later insertion path,
`0x590220` requires two nonempty strings, rejects an existing node with
matching parsed ID and name, and, under its local branch conditions,
allocates a `0x28`-byte node and links it at the list tail
(`0x590241–0x5902ba`, `0x590397–0x590428`). If scheduling the list
worker fails on the first insertion, it unlinks and frees that node
(`0x590421–0x59046e`). The direct call found in the linear scan comes
from callback `0x590c80`, on a parsed flag `0x20000` branch
(`0x590d3d–0x590d9f`). `0x590ff0` registers that callback with its
receiver as context; `0x591030` passes the singleton to `0x590ff0`
after two successful checks (`0x590ff0–0x591020`,
`0x591030–0x591063`). Registration claims a free entry among 32 slots,
storing type 1, callback and context (`0x744410–0x744460`). Dispatcher
`0x743d90` calls matching slots when the event's `+4` type is in 0..5,
passing the event and saved context (`0x743d90–0x743dcc`). The callback's
type-1 dispatch has a concrete producer: the `0x2b6d7367` branch builds
an event whose `+0x10` points at the incoming parsed payload and calls the
dispatcher (`0x745dfb–0x745e61`). The callback reads payload keys `N`,
`F` and `T` (strings at `0x7a15f8`, `0x7a0bb8` and `0x7a1784`);
the `0x20000` bit in parsed `F` selects the insertion call, passing the
parsed `N` and `T` values (`0x590cef–0x590d9f`). The payload contents and delivery timing remain
necessary to determine whether the matching node is present at reset.
The dispatch is inside `0x745540`, called by the update at `0x586779`
when its owner `+0x44` is nonzero (`0x586760–0x586779`). The update is
called directly at `0x4f45f7` and `0x60af36` in the linear scan. Before
the first call, the screen handler requires message `0xc98356ba` and
obtains its owner from `0x58a0e0` (`0x4f45e7–0x4f45f7`). The second
also obtains that owner and is on the branch where `0x7fbe08` is nonzero
(`0x60af01–0x60af36`). Before
dispatching, `0x745540` obtains the message type and payload from
`0x754b10` (`0x7456e8–0x745710`); the latter returns a payload pointer
at buffer `+0xc` and reconstructs the type from the first four header
bytes (`0x754b5b–0x754b95`, `0x754bb8–0x754bc2`). When a complete buffer
is unavailable, it calls `0x754490`. That routine reads a 12-byte header,
accepts a declared length from `0xc` through `0x8000`, allocates the
corresponding buffer, and reads the remaining bytes before the message is
made available (`0x7547a8–0x7548a8`, `0x7548c9–0x75494b`). These
observations establish the framing and update path, but do not determine
the received payload or its timing relative to reset.
`0x58a0e0` returns the singleton at `0x86a388`, constructing it through
`0x586680` on first use (`0x58a0e0–0x58a132`). The constructor clears
its `+0x44` pointer, while `0x586a80` clears that pointer after releasing
its associated state (`0x5866b1–0x5866b6`, `0x586b06–0x586b3d`).
The initializer `0x588d40` leaves an existing pointer intact; otherwise,
after successfully allocating auxiliary state, it assigns the return of
`0x744ff0` to `+0x44` and performs cleanup if that return is zero
(`0x588d4f–0x588d70`, `0x588f39–0x588f59`). Its direct call found in
the linear scan is the `0x591030` setup path already described above,
which calls it on this singleton (`0x591030–0x591037`). Thus successful
setup provides the pointer needed by the update; later cleanup and the
message delivery history still affect whether insertion occurs.
The only direct call to `0x591030` found in the linear scan is at
`0x4cffb8`, in a state-transition routine. That routine reaches its
jump table only if global byte `0x8500cc` is not 1, global state
`0x8500d0` is at least 2, receiver `+8` is nonzero, its requested state
is in 3..17, and the current state is below both the request and 17
(`0x4cff01–0x4cff8c`). The third table entry at `0x4d032c` points to
`0x4cffb8`, so that destination requires current state 4. Its sole direct
caller found in the linear scan invokes the transition when receiver
`+0xd` is nonzero, receiver `+4` is zero, and the current state is
below the requested state (`0x4e37f3–0x4e3816`). That caller is reached
from the `0xc98356ba` message branch only when receiver `+0xe` is zero
(`0x4efe40–0x4efe7d`). Indirect callers and the state history remain
separate considerations.
On the successful branch after setup and the subsequent `0x588630` call,
the transition passes 5 to `0x5031b0` on object `0x850080`
(`0x4cffb8–0x4d000e`). That helper saves the old `+0x50` dword to
`+0x54`, writes the supplied state to `+0x50`, and clears `+0x4c`
(`0x5031b0–0x5031c1`). Thus this route advances `0x8500d0` from 4 to 5
only after both calls succeed.
The same message handler calls `0x4cfe10` on messages `0x73c044ec`
and `0x6e57aa10` (`0x4efe5b–0x4efe60`, `0x4efe86–0x4efec3`).
That helper clears receiver `+4` and `+0xe`, then sets `+0xd` to 1
(`0x4cfe10–0x4cfe17`, `0x4cfe7b`). Those writes prepare the receiver
flags tested by the later `0xc98356ba` path, subject to intervening
updates and delivery of that later message.
Another removal path, `0x4a1800`, walks the `+0x10` list backwards when
its second argument is zero. It compares each node's `+0xc` string with
`0x836014` and passes matching nodes' string and `+8` value to `0x58d150`
with final argument 1 (`0x4a1841–0x4a1898`). A separate path at
`0x4e48b2–0x4e48e9` walks the same list backwards and passes every node
to that helper with final argument 1. Whether either path removes a node
still depends on the helper's checks and result.
The setup at `0x590c4c–0x590c61` installs callback `0x58fb70` and a
pointer returned by `0x582b60` in the singleton's `+0x18` and `+0x1c`;
this ties the previously identified callback removal to that setup path,
without establishing when it runs relative to a reset.
The broadcaster walks the package nodes rooted at `0x8637b0`. On the
attachment path, `0x54e4a0` looks up the node by package name and calls
`0x51b9d0`; that helper writes the package pointer to node `+0x18` and
stores the result of factory `0x50b790` at node `+0x14`
(`0x54e516–0x54e53c`, `0x51b9d0–0x51ba37`). The factory table entry
at `0x7f8014` names `UI_RewardsSponsor.fng` and selects `0x4ed840`, which
allocates the screen and calls its constructor `0x4df6f0`
(`0x50b790–0x50b830`, `0x4ed840–0x4ed87a`). Thus a successful attachment
and factory allocation give that node both pointers required by the
broadcaster. Detachment clears them (`0x51ba60–0x51baa9`), so this does
not establish their state when a particular input event is delivered.
Those selected bytes are press edges, rather than held-button flags: the
frame path calls `0x5bf860` on the input object at `0x8763d0`; after a
successful device-state read, it takes each button's high bit and stores
`current && !previous` at object `+0x22` and `+0x25`, updating previous
states at `+0x21` and `+0x24` (`0x5d2c88–0x5d2c97`,
`0x5bf8c6–0x5bf911`). This identifies their producer on that frame path;
it does not rule out other writes or establish the order of every frame event.

Each viewer entry holds a pointer to a 16-byte sponsor catalogue record, not a
private copy of the financial fields: `0x4afd44` loads the first sponsor
pointer at stage `+0xe8` and `0x4afd9e` attaches it to the entry. The save
writer hashes each nonnull catalogue name at `0x501040`–`0x501074`, while
the reader resolves each saved hash back to a catalogue pointer at
`0x51449e`–`0x5144b9` through `0x512990`. The viewer reads its signing and
race amounts directly from that resolved record at `0x495e63` and `0x495ea3`.
The host likewise retains the key and reads those amounts from `CdSponsor`;
this establishes their source for recognised records, not empty-list behavior.

In the zero-entry constructor path, `0x4afddc` calls list vtable slot `+0x20`
(`0x538a30`) with index zero. The list's next pointer initially points back to
its own sentinel (`0x54385b`–`0x54386e`); its slot `+0x14` resolves to
`0x52f680` through vtable `0x79c0f4`. The sentinel's byte `+0x20` is nonzero
for the `option_` pointer passed by `0x552330`, while list byte `+0x30` is zero,
so the selection routine returns without setting a selection (`0x52f700`–
`0x52f718`). The screen's update slot in vtable `0x7975ac` is `0x495d30`,
which dereferences screen `+0x58` at `0x495d40`–`0x495d43`. Whether the
engine calls that slot after an empty construction, and the resulting
presentation, still need tracing. The shared handler dispatches message
`0x35f8620b` to that update slot without a selected-entry check
(`0x543e6c`–`0x543e7b`); the package event handler's authored `CALL` script
posts that message at 180 ms [data]. This identifies a potential null
dereference when that script is delivered, not a verified runtime outcome.

For cover image requests, `0x523c70` searches the award table for the
selected setup key at award `+0x28` and passes its zero-based index to
`0x510af0`. That helper derives an eight-character name from the current
profile name, padding to seven positions with underscores and placing the
index in the eighth as `0`–`9` or `A` onward (`0x510af0`–`0x510b6b`).
At `0x565bb2`–`0x565c16`, the viewer prepares a 320×432 image resource,
passes that derived name and a buffer through `0x4a95b0`, and opens the
memory-card flow with flags `0xcc1`. Another image path supplies the same
derived name with flags `0xcb1` (`0x4b59f1`–`0x4b5a5d`). This identifies
the resource naming and handoff, not the saved pixel encoding or a complete
portable image reader.

The memory-card dispatch distinguishes the two operations: flag mode `0xb0`
calls `0x4d9c60`, and mode `0xc0` calls `0x4a9750`
(`0x4f359e`–`0x4f365f`, tables `0x4f3690` and `0x4f36b8`). Both build a
memory-card name from the profile name and `0x523cb0`'s decoding of the
eighth character. `0x510b80` then counts magazine or DVD awards through that
ordinal and formats the corresponding category number. The `0xb0` path
passes the image buffer and size to the write operation at `0x4d9cec`–
`0x4d9cf6`; the `0xc0` path starts the corresponding read at `0x4a97b6`–
`0x4a97c3`. The derived eight-character intermediate is therefore not, by
itself, proof of the final operating-system filename or container layout.

The viewer constructor sets its image-resource flag to 1 (`0x553c28`), for
which `0x5ba030` returns `0x100000` bytes. The allocation path reserves that
amount and sets up a 512×512, 32-bit texture (`0x5ce524`–`0x5ce5de`,
`0x48b298`–`0x48b29d`); the device format is `0x15` (`0x5ce5cb`). The
capture routine creates a 512×512 surface with the same format, copies the
rendered image into it, and copies the resulting texture byte count to the
buffer at object `+8` (`0x5c3120`–`0x5c329b`). The source rectangle uses
the screen centre and half of the 320×432 capture dimensions scaled from a
640×480 reference, with offsets −10/+3 horizontally and −4/−6 vertically
(`0x5c3152`–`0x5c31e1`). At 640×480 this is `(150,20)–(483,450)`.
The host crops its top-down RGB readback after drawing the award layers;
tiny surfaces are clamped to their actual bounds.
`tools/fe_cover_capture_test.c` covers geometry and copied pixel positions.
The device surface-copy call at `0x5c31b9`–`0x5c31e9` passes a null
destination rectangle and filter value zero when copying to the 512×512 surface.
The host scales the crop to 512×512 with point sampling and stores it in a
per-profile RGB file. Retail sampling and full cover composition remain
unverified; the host file is not the retail memory-card container.
It captures after three drawable magazine-reward frames or five showcase
frames; an early close waits for the
capture, with a frame-count fallback if drawing stops.
Retail starts the counter at 1 on message `0x11223344` (`0x55b2a1–0x55b2af`).
On each `0xc98356ba` update, it leaves the counter unchanged while
`GenericDialog_SMALL.fng` is open; otherwise it increments values 1 and 2,
and attempts capture when the value is greater than 2 and no capture is
already active (`0x55b3d2–0x55b4ea`). A failed allocation leaves the counter
armed for a later update. The host counts drawable frames and uses its own
close fallback, so interruptions do not have identical timing.
The separate showcase picture path uses the same capture request but a
different counter: message `0x11223344` sets screen `+0x9c` to 1, and its
`0xc98356ba` update attempts capture only after that counter exceeds 4 and
the small dialog is closed (`0x4cee11–0x4cee18`, `0x4cf0c7–0x4cf12e`).
It supplies 320×432 through `0x510ad0/0x510ae0`, creates the image through
`0x5ce510`, and on completion passes it to memory-card mode `0xcb1`
(`0x4b59d3–0x4b5a5d`). This is five eligible updates, compared with three
for the magazine reward screen. The host now uses these separate counts.

For the viewer request, `0x4a30c3` selects success message `0x42317a19`
when the memory-card result is `0x461a18ee`; otherwise it selects
`0x2b46fe08`. The success handler calls `0x488b10`, which copies the saved
buffer into the texture (`0x565b86`–`0x565ba3`, `0x488b10`–`0x488b3c`).
On the subsequent update it binds that texture to `MagImage`
(`0x565cc1`–`0x565d02`); the package identifies `MagImage` as the central
image, hash `0xd1cc9c37` [data]. The other result releases the resource and
returns to the selector (`0x565c23`–`0x565c59`).

The award setup comes from chunk `0x30230`, whose payload pointer is installed
at `0x5108a0`–`0x5108b4`. `0x523d17`–`0x523d45` finds the selected setup
and chooses its art keys through `0x5105c0`; the latter makes random choices
when a field has multiple alternatives. The `UI_MagazineReward.fng` handler
binds its selected masthead, model and extra art to `MagazineMast`,
`MagazineChick` and `MagazineExtra` when their resources are ready
(`0x55b3dd`–`0x55b495`). It then requests capture after its counter passes
two (`0x55b498`–`0x55b4f9`). These bindings narrow the missing composition
path; they do not prove the host's current cover artwork matches the saved
retail image.

In the inspected `MAGAZINES_FRONTEND.BIN`, chunk `0x30230` contains 16
setup records at payload `+0x110c`, stride `0x68`. The lookup `0x510790`
matches their first word against the award setup key; `0x523d2f` falls back
to the first record when no key matches. The record's six counts at `+8` through `+0x1c` select from arrays at `+0x20`,
`+0x2c`, `+0x34`, `+0x48`, `+0x54`, and `+0x60`, respectively
(`0x5105c0`–`0x510679`). For the first four, a random call occurs only
when the count exceeds one; the last two call it for any nonzero count.
The fifth and sixth choices feed further setup lookups at `0x523d5c` and
`0x523e32`–`0x523e36`. Of the 30 award
setup keys in the inspected GLOBALB, 16 match this particular setup table.
That is an observation about these files, not a rule for every installation.
The three art nodes in `UI_MagazineReward.fng` are 512×512 images centred at
`(84,35)` on the 640×480 authored canvas [data]. The random selector uses
the shared state at `0x7ea624` (`0x43c1c0`); initialization derives that state
from an external clock in the ordinary path (`0x57ecd8`–`0x57ed04`). The
three layer keys and their chosen variants therefore cannot be inferred from
the award identity alone.
The host viewer reconstructs missing magazine and DVD captures from the same
four selected artwork keys, compositing over black only when every nonzero
selected key has decodable pixels.
It seeds its local selector with the award title key for a stable fallback;
this is a host choice, not the clock-seeded shared retail state. The original
car photograph and RNG history are unavailable. At 640×480, the capture rectangle starts at (150,20); all four 512×512
art nodes start at (148,19), so the host samples them from (2,1) into a
333×430 fallback. Textures are mapped to the authored 512×512 node before
sampling, so a lower-resolution streaming texture covers the same rectangle.
Layer order, text
and effects from the two remaining setup lookups are not established
(`0x523d5c–0x523ecb`, `0x55b3dd–0x55b495`), so the generated image is an
approximation. The selector caption and body use the award key's `_TITLE` and
`_BODY` language entries; headlines visible in artwork are part of textures,
and no general dynamic cover text mapping has been established.
When no image can be displayed, the host's DVD text panel uses the same
localized award `_TITLE` and `_BODY` entries as the selector rather than
deriving a star rating from the award index. This panel is a host fallback;
the failed retail read returns to the selector.

The sponsor reward screen forwards input to its detail list at
`0x495c5f–0x495c66`. The list clamps the first visible row to
`0..max(0, count - visible)` (`0x544880–0x5448a6`) and projects from that
offset (`0x539822–0x53986b`). Loading a different detail resets the offset
(`0x544844–0x544863`). The host implements this viewport for the nine
detail rows. It retains line feeds inside inline tokens when counting and
projecting entries (`0x520101–0x520138`, `0x539822–0x53986b`); inline
token widths use resolved texture dimensions (`0x52013c–0x520167`),
including the direct `ICON_SPACER` lookup (`0x50bb89–0x50bba7`). The
reward screen constructs the fixed-size vertical `SideScroll` at
`0x4df74a–0x4df760`; its parts are named by `0x542b26–0x542c0c`.
The host positions the handle immediately along the backing using the
viewport offset (`0x52e320–0x52e45c`) and hides the handle and arrows
when the list fits (`0x538109–0x538124`). Pointer dragging and arrow
repeat remain outside the host implementation.

The clock helper `0x43bdf0` reads the performance counter and shifts its
64-bit value by the count at `0x8284e4` before returning its low 32 bits. Startup
`0x43bd90–0x43bde2` derives that count from the counter frequency, doubling
`(1000/frequency)*2^31` until it reaches 60000. The host now applies that
frequency-dependent shift when seeding, but does not model the prior shared
random history, so matching a particular retail variant is not established.
The random word is also passed by address from `0x61bc2b` to the
pointer-taking selector `0x43c140`, which updates the supplied word at
`0x43c168`. The frame path at `0x58175f–0x58179f` can replace it from the
input log when playback is active. The direct shared-state selectors
`0x43c1c0` and `0x43c1f0` have 102 and 33 literal call sites respectively
in the inspected disassembly. These uses explain why a seed alone cannot
reconstruct the state at an award; indirect calls and other aliases are not
counted.

The setup key is the selected award record's title key at `+0x28`; both the
viewer selection and the award transition copy it to `0x837fd8`
(`0x53de79`–`0x53de93`, `0x54193b`–`0x541949`). All 124 nonzero keys in the first four arrays of
the inspected setup records occur in the two magazine streaming packs. This
is specific to the inspected files.
The host now reads this setup table, follows its fallback-to-first-record and
six selection counts, and binds the selected masthead, model and extra textures
from the streaming packs to the award package's three named nodes. Its local
random state starts from the performance counter; it does not share the retail
game's prior random history, so a particular variant may differ. Missing
textures hide their nodes. For non-showcase awards the host selects the art
before capture and draws the image from `UI_MagazineBack.fng` before the
3D scene, retaining that same selection for the reward screen. If the
pre-capture backdrop cannot be prepared, the reward screen keeps its prior
fallback of drawing the backdrop over the photo.
The host hides the back package's prompt while the reward package is on top.
In the inspected package that group contains a select-button token and an
authored Cancel label, with group centre `(193,191)`; its Init and SHOW tracks
set alpha 255, while HIDE sets alpha zero and moves it down to `(193,371)`.
The exact retail prompt visibility, composition timing and scaling remain
unverified. A bytewise executable scan finds neither the group's name hash
`0x323194fd` nor its GUID `0x000e0899` as a literal. This does not exclude
generic traversal, computed lookups or package-driven changes.

The PC frame path calls `0x5cbf40` with argument 1 at `0x5d2b16–0x5d2b18`
before the 3D-view calls at `0x5d2b30–0x5d2b47`, and calls it with argument
zero afterward at `0x5d2b5f–0x5d2b60`. The argument-1 path reaches
`0x537930`, which, when frontend gate `0x7f91c4` is nonzero, calls `0x537540`
to draw `UI_MagazineBack.fng` (`0x5cc0b9–0x5cc0c5`,
`0x537930–0x537943`, `0x537540–0x53756e`). That gate's initial image word is
1; a bytewise scan finds only its three literal read operands, not an
additional file-backed pointer. Computed or runtime aliases remain possible.
This establishes ordering when
the gate and package are active; it does not by itself establish the 3D
views' clears or all object visibility. The host's scene scaling and
postprocessing can still change the captured composition.
The back package is added with flags zero by `0x565a4c–0x565a70`. The
normal package loader `0x555d00` calls `0x555860`, which inserts the loaded
package into the renderer list at `+0xe4` via `0x518280`
(`0x555e18–0x555e5a`, `0x555942–0x555959`). The later frontend pass
`0x536520` sorts and traverses that list, processing each package's root
objects (`0x5365c0–0x5365df`, `0x5366ee–0x536773`). Its package callback
receives a true second argument and matches `UI_MAGAZINEBACK.FNG`, clearing
the frontend's draw-enable byte at `0x51c704–0x51c71e`. The sorted-object
callback checks that byte before issuing draws (`0x50c2c0–0x50c2db`,
`0x51c670–0x51c688`). The special back pass supplies zero instead and only
queues non-group root objects (`0x51ca7a–0x51cac6`); in the inspected
package this includes the backdrop image but excludes the group containing
the Cancel prompt. Other visibility conditions and package lifetime still
apply.
The back pass records the default target object `0x86e768` at `0x5cbfc1`.
View initialization assigns that same target to view 1 at
`0x5c2fc3–0x5c2fd5`, and the main-view loop binds the view's target and depth
surfaces at `0x5cb18c–0x5cb1b5`. Other view targets are cleared through
`0x5ba3c0` (`0x5cab44–0x5cab47`, `0x5cad12–0x5cad15`,
`0x5cae52–0x5cae59`). The main-view loop does not call that helper directly;
its nested draw paths still need inspection before assuming the back pixels
survive or that every rendered car overlays them.
The award handler requests capture by setting byte `+0x28` through
`0x488b50` (`0x55b4b1–0x55b4f1`). After the back pass, view work and later
frontend pass, the frame checks that byte and calls `0x5c3120` before the
present call (`0x5d2b93–0x5d2bc6`). This ties the crop to the composited
frame, although it does not resolve every intermediate draw or clear.
The inspected disassembly has three direct calls to `0x5ba3c0`, the three
offscreen-view calls just listed, and a bytewise scan finds no literal
function pointer to it. This narrows the possible clear paths but does not
exclude other helpers, indirect entry points or runtime-constructed pointers.
The frame's direct device clear at `0x5d2c26–0x5d2c39` occurs after the
capture and present calls. The other clear helper sites at
`0x5bb956`, `0x5bba6e` and `0x5bbbdd` first bind surfaces from newly created
texture objects (`0x5bb901–0x5bb955` and corresponding paths), rather than
directly identifying the main-view target. This does not rule out a target
clear through a nested or dynamically dispatched path.
The frame skips the main-view work when `0x864f4c` is nonzero
(`0x5d2b4d–0x5d2b55`), or while `0x8383ac` is nonzero
(`0x5d2b20–0x5d2b27`, `0x4fe4a0`). The former begins in zero-filled data;
its seven literal stores set it to 1, including `0x5bf1e9` on a window
message path. The latter is set during the operation started by `0x566020`
and cleared by its update (`0x566042`, `0x5661a3`). These observations do
not determine either value for every award frame or exclude indirect stores.

For a magazine write, `0x523f08`–`0x523f2c` passes the capture buffer and
the 1 MiB size returned by `0x5ba030` to `0x4a95b0`. `0x4d9c60` builds
an eight-byte descriptor containing `0x10d` and that size. The PC writer
emits a 28-byte header, the descriptor, and the supplied image buffer in
that order (`0x6fd126`–`0x6fd1c4`). The capture routine copies the locked
surface into the buffer (`0x5c3240`–`0x5c329b`). This identifies the retail
payload; the host stores its own RGB representation and reloads that image.

The setup key is the selected award record's title key at `+0x28`; both the
viewer selection and the award transition copy it to `0x837fd8`
(`0x53de79`–`0x53de93`, `0x54193b`–`0x541949`). All 124 nonzero keys in the first four arrays of
the inspected setup records occur in the two magazine streaming packs. This
is specific to the inspected files.
The host now reads this setup table, follows its fallback-to-first-record and
six selection counts, and binds the selected masthead, model and extra textures
from the streaming packs to the award package's three named nodes. Its local
random state starts from the performance counter; it does not share the retail
game's prior random history, so a particular variant may differ. Missing
textures hide their nodes. The selected backdrop is bound to
`UI_MagazineBack.fng`; capture timing and the original random history remain
unverified as described above.

For a magazine write, `0x523f08`–`0x523f2c` passes the capture buffer and
the 1 MiB size returned by `0x5ba030` to `0x4a95b0`. `0x4d9c60` builds
an eight-byte descriptor containing `0x10d` and that size. The PC writer
emits a 28-byte header, the descriptor, and the supplied image buffer in
that order (`0x6fd126`–`0x6fd1c4`). The capture routine copies the locked
surface into the buffer (`0x5c3240`–`0x5c329b`). This identifies the retail
payload; the host stores its own RGB representation and reloads that image.

The sponsor viewer constructor at `0x4df71e` uses `0x552330`, which constructs
the list at screen `+0x4c` using `0x543a90`. That passes zero to `0x543840`,
which stores it at list `+0x2c` (`0x543aC0`–`0x543ad0`, `0x543876`–
`0x5438a3`). Both movement dispatchers consequently select the clamping helper
`0x51f9f0` (`0x527730`–`0x527764`). The host sponsor rewards viewer now clamps
at either end. The magazine and DVD selector constructor `0x557f20` also calls
`0x552330` at `0x557f42`, and its list builder `0x523f60` inserts earned
awards. Its selector now clamps too; `tools/fe_sponsor_test.c` exercises both
viewers' boundaries and moving back across a visible-window edge without
requiring retail assets. The reward submenu uses
the same constructor at `0x4df59d`; the host carousel already clamps.

The list constructor resolves `LOCK_MASTER` and `BUTTON_MASTER` at
`0x5438fd`–`0x54398a`; the update at `0x5389be`–`0x5389cb` passes those
objects to `0x51df00`. In this package, `LOCK_MASTER` is the lock icon
`0xa2f11b13`. Its authored zero-duration `SHOW` color has alpha 255 and
`HIDE` has alpha 0. The host starts the corresponding authored script for
the focused category. The three constructors store their availability result
at entry `+0x22` (`0x4afc04`, `0x4afc5f`, `0x4afcbd`); `0x51df00` tests
that byte for the lock script. The entry constructor initializes the separate
byte `+0x20` to zero (`0x51f697`). During the generic carousel fade,
`0x51fd60` uses alpha 150 only when `+0x20` is nonzero and the list's
`+0x30` is zero; otherwise it uses the authored entry alpha. The ordinary
reward construction and insertion shown above do not copy `+0x22` to
`+0x20`. The host leaves locked tiles opaque at rest, subject to authored
color; this trace does not rule out changes through other aliases or scripts.
`tools/fe_sponsor_test.c` covers both lock states.

The first four chosen keys are passed in order to `0x523bc0` at
`0x523ecb`–`0x523edf`. That routine stores them at `0x863790`–`0x86379c`
and requests each nonzero resource (`0x523bf2`–`0x523c62`). The last three
are the masthead, model and extra-art bindings above, respectively; the first
is bound to `MagazineBack` at `0x54b0ef`–`0x54b125` in
`UI_MagazineBack.fng`: its constructor installs vtable `0x79cb64`, whose
slot at `0x79cb6c` points to that handler. The reward constructor opens this
package at `0x565a4c–0x565a70`, before requesting the chosen art at
`0x565a75–0x565a7e`. Its sole image node is `0xb65d77fc`, positioned at
`(84,35)` with 512×512 extent in the inspected package. For example, the
selected background `0x171d5db1` has both transparent and opaque pixels;
it cannot be replaced by an opaque full-screen fill. This gives the
array-to-node mapping without relying on visual identification of texture keys.

The PC storage root is initialized separately: `0x4a9c40` requests the local
application-data folder with the create flag, appends the executable's
`NFS Underground 2` directory name, creates the directory, and passes it to
`0x6fc01e` (`0x4a9c40`–`0x4a9caf`). The latter stores its full path at
manager `+0x174` (`0x6fccfe`–`0x6fcd10`). The write state formats a directory
as `<root>/<name>` and its file as `<root>/<name>/<name>`
(`0x6fd0a8`–`0x6fd0f5`); `<name>` is the memory-card name supplied to the
write operation, not the intermediate eight-character identifier alone.
This identifies the PC path structure, not the complete file format.
For a valid award ordinal, `0x510b80` formats the per-kind count as
`Magazine %d` or `DVD %d` (formats at `0x79acb4` and `0x79acc0`). The image
write path prefixes the current profile name and a space at
`0x4d9c79`–`0x4d9ca5`; the resulting memory-card name is the repeated
`<name>` in that path. The count follows award-table order within each kind.

In the inspected reward-options package, the second object requested by the
list constructor is `BUTTON_MASTER` (hash `0xc9a7fda6`), but no node has that
name [data]. `0x51cf70` returns immediately for a null object, so the disabled
branch's `HIDE` call on that object has no effect in this package. This narrows
the disabled-state animation; other paths can still affect tile appearance.

A full-linear-disassembly scan of explicit byte destinations at offset
`+0x20` finds 199 candidates, including stack stores and unrelated object
types. One non-stack candidate, `0x4af34a`, does write 1 to an entry created
by `0x51f670`: `0x4af110` constructs it and stores its pointer at screen
`+0x150` (`0x4af14e–0x4af1ec`). Its enclosing handler is slot `+8` of
vtable `0x79752c`, installed by the Career options screen constructor
`0x4ed710` (`0x4ed746–0x4ed768`; see `FE-ICONS.md`). This establishes a
real writer for the shared entry type on that screen, but not a route to the
reward entries. The scan omits adjusted-base, wider and implicit stores and
does not rule out aliasing or other ways to change the reward byte.

Another `+0x20` candidate, `0x4aec2e`, is a zeroing initializer with two
direct calls at `0x6fcda8` and `0x6fdaac`. The first passes the PC storage
manager's embedded object at `+0xc0` (`0x6fcd9c–0x6fcda8`), rather than
an entry from the reward list. This rules out that call as a direct reward
entry update but does not classify the remaining scan candidates.

The `0x4ab9db` candidate belongs to `0x4ab780`, which writes byte
`+0x20` through its first argument. Its direct call at `0x4c8654` passes an
embedded object at caller `edi +0x20` (`0x4c862a`, `0x4c864f–0x4c8654`);
the call at `0x4da7a7` passes a member selected from the caller's linked
list rooted at `+0x20` (`0x4da710–0x4da741`, `0x4da79c–0x4da7a7`).
These callers do not directly pass the reward carousel entries. The
indirect and alias cases remain unproven.
For availability offset `+0x22`, constructor `0x46a080` clears the
byte at `0x46a12d`, and slot `+0x24` of its table `0x78a760` clears it
at `0x481f37` after calling `0x46a460`. A separate traversal at
`0x469de0` selects a linked-list member by its `+0x24`, checks its
`+0x134`, `+0x135` and virtual slot `+0x18`, then sets `+0x22` at
`0x469e43`. The concrete constructor/table route is a different object
layout from the reward entries; the traversal's runtime member and
other aliases are not established by that fact alone.
The `0x5bf8ea` availability-offset candidate is in `0x5bf860`; its sole
direct call found in the linear scan supplies fixed receiver `0x8763d0`
(`0x5d2c88–0x5d2c97`). That path writes a static object's byte;
indirect calls and aliases are not excluded.
Each non-stack address in the earlier explicit `+0x22` byte-store scan
now has a path observation in this document. Several observations remain
conditional on runtime pointers or indirect calls, and the scan does not
cover adjusted bases, wider stores, string operations or undecoded code;
it is not proof that all availability writes have been found.
The other nine matches in that inventory use `esp +0x22` destinations:
`0x42921f`, `0x429235`, `0x5b985e`, `0x5bf311`, `0x63777e`,
`0x742af3`, `0x74f686`, `0x753dba` and `0x753fac`. They are stack
writes on their decoded paths, rather than receiver-relative stores.
The `0x723314` byte store uses `0x8b466c + 0x90 * index` as its base
(`0x7232ec–0x723314`). One setup path obtains the backing pointer from
`0x724792` and stores it at `0x8b466c` (`0x72452f–0x72454f`); it
also uses the same `0x90` stride when traversing the buffer. This
identifies an indexed buffer route, while its runtime index, backing
allocation and other aliases still need consideration.
`0x72992b` uses the same buffer and stride: it computes
`esi = [0x8b466c] + 0x90 * index` at `0x72977d–0x72978f` and retains
that base through the byte store. The index comes from a preceding helper,
so this likewise identifies the buffer route without proving every
runtime bound or alias.
The indexed store `0x5d2f3b` belongs to `0x5d2ee0` and uses its first
argument as an additional offset. Its direct caller `0x5d9340` passes a
receiver beginning at owner `+0x8c` and advances it by `0x38` per loop
(`0x5d9372–0x5d93e7`, `0x5d93f4–0x5d9402`). The direct call at
`0x5de17c` supplies offsets 0 or 1 (`0x5de142–0x5de188`). Thus on this
route the byte writes are owner `+0xae + 0x38*i + axis`, not owner
`+0x22`; owner provenance and other callers remain separate questions.
The other indexed candidate `0x5d9312` is in `0x5d91e0`: for each of
two subrecords at owner `+0x10`, stride `0xc0`, it obtains the base
through the subrecord's first pointer and takes the additional offset
from subrecord `+4` (`0x5d91e7–0x5d91ed`, `0x5d9242–0x5d9250`,
`0x5d9312–0x5d9328`). Its sole direct call in the linear scan iterates
owners at stride `0x190` (`0x5e8f98–0x5e8faf`). The pointed-to buffers
and offsets are runtime values, so this is not yet a complete alias bound.
That caller first constructs those records in a temporary allocation sized
at `0x190` times the accumulated count (`0x5e894b–0x5e8955`,
`0x5e89f1–0x5e8a29`). Its only direct call to initializer `0x5d4a20`
passes each record a source at selected owner `+0x8c + 0x38*i`
(`0x5e8a3d–0x5e8abe`). The initializer saves that source at record `+0`,
sets the pointers at `+0x10` and `+0xd0` to the record itself, and sets
their corresponding indices at `+0x14` and `+0xd4` to 0 and 1
(`0x5d4a20–0x5d4a58`, `0x5d4a86–0x5d4a9c`). If those fields retain
their initialized values until the update, `0x5d9312` writes source
`+0x22` and `+0x23`, respectively, rather than a byte in the temporary
record. Intervening writes and the selected owners' provenance still
need consideration before treating this as a complete alias bound.
The only direct call to `0x5e8780` found in the linear scan supplies
receiver `0x88a320` (`0x5ea0c8–0x5ea0cf`); the owner pointers traversed
by this construction therefore start at `0x88a334` on that route
(`0x5e8a20–0x5e8a43`). A nonnull owner must have bit 6 set and bit 9
clear in its `+0x70` flags before its signed `+0x34` count controls the
record loop (`0x5e8a4f–0x5e8a6f`). Indirect calls and subsequent pointer
updates remain separate cases.

The nearby constructors at `0x4e0d57–0x4e0d87` and
`0x52eca4–0x52ece1` initialize freshly allocated objects with table
`0x79afdc`; the latter sets byte `+0x20` from an argument after clearing
it. These are additional explicit-store candidates, but they operate on
new allocations on the shown paths, not on existing reward entries. Their
other callers and any subsequent transfers still need separate analysis.

A parallel scan for explicit byte stores at `+0x22` found 95 candidates,
including the three reward-builder writes. For example, `0x520ff0`
allocates a new `0x54`-byte object, calls `0x520f90`, then clears its
`+0x22` before inserting it (`0x520ff0–0x521025`); `0x53a9e5–0x53aa65`
initializes a distinct object with table `0x79b604` and sets its `+0x22`
from `0x539d00`. These observations do not classify all 95 candidates or
exclude adjusted-base and indirect writes to reward entries.

The `0x4e9802` candidate writes byte `+0x20` through the address
`[0x8363dc] +4` (`0x4e97eb–0x4e9802`). That global is assigned a new
`0x3c`-byte object constructed by `0x4f3ea0` (`0x4f41a7–0x4f41d2`),
whose constructor initializes its own byte `+0x24`
(`0x4f3ed5`). Both direct calls to the similar writer `0x4a3da0` also
pass `[0x8363dc] +4` (`0x4ea6ee–0x4ea6f7`,
`0x4f4468–0x4f4471`). With the constructed global still intact these
writes target that object's byte, not a reward entry; other aliases are
outside this observation.

Within the `0x51d000–0x51ffff` portion of the explicit byte-store scan,
`0x51f697` is the only destination at displacement `+0x20`; it is the
constructor's zero initialization. This narrows the generic carousel code
in that linear range, but does not prove that adjusted bases, wider stores,
other instructions or calls outside that range cannot update an entry.

At `0x4f8129`, the destination belongs to an object whose constructor
`0x4f80e0` initializes self-linked first words (`0x4f8104–0x4f812c`).
Its sole direct caller allocates `0x58` bytes first and stores the result in
its own `+0x50` (`0x4f91c2–0x4f91ec`). That explicit-store candidate is
therefore another fresh-object initialization on its shown call path.

The stores at `0x4c268b` and `0x4c269b` are another real use of the shared
entry constructor `0x51f670`: derived constructor `0x4c2640` replaces its
vtable with `0x7954f0` and sets `+0x20` according to global state. Its two
direct calls allocate fresh `0x48`-byte entries at `0x4c2a98–0x4c2ac0` and
`0x4c2de1–0x4c2e09`; the reward constructor instead calls `0x51f670`
directly and installs tables `0x790e28`, `0x790e30` and `0x790e38`.
Thus these derived-constructor writes do not occur on the shown reward
construction path. This does not exclude other writers after construction.

The pair of writes at `0x502f7b` and `0x502fc2` operate on the function's
receiver after clearing its first 32 bytes. Its three direct callers pass
the fixed address `0x83a9e0` as receiver (`0x4e8efd–0x4e8f02`,
`0x4e8f41–0x4e8f46`, `0x4fbaf8–0x4fbafd`), so these direct paths write
the global object's byte rather than a reward entry.

The paired stores at `0x4a9378` and `0x4a9384` set the entry pointed to by
screen `+0x150`, using that same global name's flag from `0x502fe0`. The
screen builder at `0x4c58b0` allocates its entry, gives it table `0x7959d4`,
stores it at `+0x150` and calls this updater (`0x4c58d1–0x4c590d`,
`0x4c59ee–0x4c59f0`). The reward builder installs different entry tables and
does not call that updater on its construction path. The other direct call
at `0x4d98aa` is in the settings-screen message handler `0x4d9800`, slot
`+8` of table `0x797d14` installed by the constructor that calls this
builder (`0x4eb723–0x4eb738`; see `CRIB-SAVE.md`). Both identified calls
therefore operate on that settings screen's entry along those paths.

At `0x4a7b69`, the `+0x20` store uses a pointer from the indexed array at
`0x8900ac`. On the shown constructor path, `0x5f1670` installs its receiver
in that array (`0x5f170a–0x5f172c`); that receiver also has fields through
at least `+0x9b8` and embedded objects at `+0x2d4` and `+0x64c`
(`0x5f16d9–0x5f1713`). This is a different object layout from the reward
builder's freshly allocated `0x48`-byte entries. The indexed array could
still be changed through other aliases, so this is a path-specific result.
In the linear scan, the other explicit dword stores using the literal array bases
`0x8900ac` and `0x8900b4` are in `0x5f1cc0`: they write zero using
indices from receiver `+0x10` and the decremented count, respectively
(`0x5f1ce2`, `0x5f1d99–0x5f1dae`). Its direct caller at `0x60aa80`
selects the last pointer from the second array, calls that cleanup, and
frees the selected object; it repeats while the count remains nonzero
(`0x60aa6a–0x60aa95`). This scan does not constrain adjusted addresses,
overlapping stores, or out-of-range indices.

The one-instruction setter at `0x46a190` is slot `+0x1c` in table
`0x78a760`; it sets receiver byte `+0x20` to 1. Constructor `0x46a080`
installs that table and initializes fields through `+0x135`, including
zeroing the same byte (`0x46a0a4–0x46a10c`). A linked-list traversal can
invoke slot `+0x1c` on a selected member (`0x4797c2–0x4797db`,
`0x479868–0x47986c`). This is another virtual writer candidate, but its
shown table and object layout differ from the three reward entry tables;
the traversal alone does not establish a reward-entry receiver.

For `+0x22`, the nonzero write at `0x5457ff` follows allocation of a
fresh `0x40`-byte object with table `0x79be34` in `0x545700`
(`0x545723–0x54576a`). The writes at `0x5464ae` and `0x5464b9` operate
on the `0x54`-byte object freshly constructed by `0x53a6c0` earlier in
that routine (`0x5463b0–0x5463f2`). These paths classify additional scan
candidates without showing an update to an already built reward entry.

A check of wider direct stores in the generic-carousel range also finds
dword destinations at `+0x20`. The initializers at `0x51dfed`, `0x51e0bd`
and `0x51e1dd` install the distinct tables `0x79b2f8`, `0x79b338` and
`0x79b378` on their receivers. The stores at `0x51f31f`, `0x51f3bd` and
`0x51f427` instead update a linked-list receiver's count or position while
walking its embedded lists (`0x51f2e0–0x51f341`,
`0x51f3b0–0x51f439`); `0x5382e1` forwards that list receiver to the latter.
These observations classify those direct wider-store paths, but do not
exclude a different receiver alias or adjusted-base write.

A broader linear scan also checked explicit word and dword destinations
starting before `+0x20` and extending across it. The five matches at
`+0x1d` or `+0x1f` are all stack-relative (`0x4bbedf`, `0x4bd74d`,
`0x585558`, `0x58de82`, `0x58df82`). This is limited to the decoded
instructions and the searched store mnemonics; implicit, vector, adjusted
base and other forms still need separate consideration. Direct destinations
at `+0x20` remain numerous and include the list and initializer cases above.

The three reward entry tables share destructor slot 0 (`0x4aeb70`) and have
message slot `+4` handlers `0x4afb00`, `0x4afb20` and `0x4afb40`. On the
recognized message, these handlers forward the screen argument to
`0x53ddb0`, `0x53ddf0` or `0x537980`, respectively
(`0x4afb00–0x4afb5e`). They do not directly write entry `+0x20`; the
forwarded screen operations and any other aliases remain separate paths.
The first two forwarded functions copy the screen argument into
`0x837ca0`, set `0x838578` to 1 or 2, and, when `0x8384c4` is nonnull,
call `0x5377a0` (`0x53ddb0–0x53dde4`, `0x53ddf0–0x53de24`). The
third forwards to that same routine when the manager exists
(`0x537980–0x537999`). `0x5377a0` replaces a node in the manager's
linked list and renumbers it (`0x5377b0–0x537821`); its helper calls
and later screen processing remain separate from this direct-write check.
Following the helper exposes a wider store: `0x51cba0` obtains the
matched package node's `+0x18` pointer and passes it to `0x51ab20`, which
clears that pointed object's dwords at `+0x1c..+0x28`, including `+0x20`
(`0x51cbb3–0x51cbe7`, `0x51abc1–0x51abca`). One assignment route sets
the node's `+0x18` to the screen argument of `0x54e4a0` and writes a
back-reference at that object's `+0x40` (`0x54e516–0x54e53c`,
`0x51b9d0–0x51b9db`). This is a concrete screen-object path to the
wider write, not proof that the pointer is a reward entry. Other node
assignments and aliases must still be checked.

One constructor does explicitly set both bytes to the same value:
`0x522a00` stores the inverted input at `+0x22` and `+0x20` and installs
table `0x79b78c` (`0x522a2f–0x522a5e`). Its direct caller allocates a new
`0x4c`-byte object, and the seven calls to that caller belong to the dyno
category builder (`0x522a8b–0x522ac2`, `0x557680–0x557701`; see
`CRIB-DYNO.md`). This accounts for a shared disabled/lock initialization on
that derived type without establishing the same write on reward entries.

The nonzero-capable store at `0x54bfcf` belongs to the object held in
global `0x8383a4`. Its shown caller allocates `0x138` bytes, initializes
it with `0x4fe450`, stores it in that global, and passes it as the receiver
(`0x56606f–0x5660cc`). This constructor also uses the receiver's `+0x35`
as a string buffer; it is a separate layout from the `0x48`-byte reward
entries on this allocation path.

The nonzero writer at `0x4ebf8a` belongs to `0x4ebec0`, which reads and
writes its receiver's `+0x20` as a state byte. Its direct call at
`0x4ec659` takes that receiver from its caller's `+0x50`; the shown owner
construction path allocates a `0x58`-byte object, calls `0x4f80e0`, and
stores it at that offset (`0x4f91c2–0x4f91ec`). The owner constructor
`0x4f8bf0` is called when creating the object stored at vehicle `+0x9a4`,
the same member passed to `0x4ec5a0` (`0x5f19ea–0x5f1a1c`,
`0x6005cc–0x6005db`). The child constructor makes
the object's first two words self-links and initializes its `+0x20`
(`0x4f8104–0x4f8129`). This identifies a non-reward receiver on that
construction path, while leaving any other aliases to the caller's
`+0x50` to be assessed separately.

The direct byte store at `0x53466d` writes `+0x20` on the receiver of
`0x5344d0`. The same routine accesses offsets beyond `+0xa0f4`, and the
shown callers pass an embedded object at owner `+0x10`
(`0x534604–0x53466d`, `0x5347a4–0x5347ab`, `0x53480b–0x534812`).
Those paths therefore describe a much larger receiver than the freshly
allocated `0x48`-byte reward entries.

Two further `+0x20` scan matches are initialization writes on different
shown receivers. At `0x485569`, the code allocates `0x30` bytes, installs
table `0x789ec8`, clears the byte and stores the object in global
`0x82ba30` (`0x485548–0x485578`). At `0x495a23`, `0x495a00` clears six
adjacent bytes as part of initializing its receiver; the sole direct call in
the linear scan passes an embedded address at owner `+0xc0`
(`0x495a00–0x495a2c`, `0x6fcac0–0x6fcac8`). The helper `0x6fc259`
also tail-jumps to `0x495a00` after adjusting its receiver by eight bytes
(`0x6fc259–0x6fc26a`). Its direct calls at `0x6fca09`, `0x6fcaf8`,
`0x6fd283` and `0x6fd8da` pass embedded objects at owner `+0x278` or
`+0x2a8` (`0x6fc9fe–0x6fca09`, `0x6fcaed–0x6fcaf8`,
`0x6fd274–0x6fd283`, `0x6fd85f–0x6fd8da`). The other direct call is
inside `0x6fdaa6`, which first passes its own receiver plus eight to
`0x4aec00`, then calls `0x6fc259` on its original receiver. The two direct
calls to `0x6fdaa6` initialize the same two embedded objects in the PC
storage manager constructor (`0x6fdaa6–0x6fdab3`,
`0x6fcd38–0x6fcd44`, `0x6fcdcf–0x6fce17`). This also identifies the
second direct call to `0x4aec00` at `0x6fdaac`: on these construction
paths it clears an embedded storage object, not a reward entry. These
observations do not exclude indirect calls or other aliases.

The indexed candidates `0x59afd3` and `0x59b045` write relative to the
group beginning at receiver `+0x20`, selected by category `0x18`;
`0x59afe0` can also initialize all nine bytes of that group
(`0x59afca–0x59afd3`, `0x59afe0–0x59b04d`). One direct caller of
`0x59af80` passes its own embedded object at `+0x14` after computing a
normalized tuning value (`0x5b3f67–0x5b3f82`). This identifies that caller's
receiver, but does not establish the provenance of every indirect call or
bound the supplied index at the helper itself.
The `0x53c8fc` call to `0x59afe0` passes fixed address `0x83a611` and
category -1; it can then copy 41 bytes to that same destination from global
`0x83a540 +0x14` (`0x53c8f5–0x53c91b`). The call at `0x50fdfe` instead
passes its caller's embedded address `+0x9d1`, likewise with category -1,
and conditionally copies 41 bytes from its `+0x900` member's `+0x14`
(`0x50fdf0–0x50fe17`). Neither shown destination is a separately allocated
reward entry on these paths.

The `0x4e0d74` and `0x55f495` candidates also initialize freshly
allocated entries: the former allocates `0x30` bytes and installs table
`0x79afdc`, while the latter allocates `0x54` bytes and installs table
`0x79be44` (`0x4e0d57–0x4e0d87`, `0x55f457–0x55f4c9`). Both clear
`+0x20` on those construction paths, which does not establish a later
write to a reward entry.
The analogous store at `0x560e92` is another fresh `0x54`-byte allocation
with table `0x79be44` (`0x560e54–0x560ec6`).

`0x5c8600` initializes its receiver and conditionally sets `+0x20` from
an imported predicate (`0x5c8600–0x5c864e`). Its sole direct call in the
linear scan passes fixed address `0x8763d0` (`0x77e580–0x77e585`), so
that call does not initialize a reward entry. This does not exclude indirect
calls with other receivers.

The `0x4a3daa` byte store belongs to helper `0x4a3da0`. Its two direct
calls in the linear scan pass global `0x8363dc` plus 4 as receiver
(`0x4ea6ee–0x4ea6f7`, `0x4f4468–0x4f4471`), making the written byte
parent `+0x24` on those paths. One initializer allocates `0x3c` bytes,
constructs it through `0x4f3ea0` and stores the result in that global
(`0x4f41a7–0x4f41d2`, `0x4f3eb9–0x4f3ed5`, `0x4f4158`). This
identifies that allocation path, not every possible receiver or later alias.

The `0x4c7e83` store clears `+0x20` in the receiver of `0x4c7e20`.
The call at `0x4c8950` uses a stack-local receiver; the calls at
`0x4c8a2b` and `0x4c8a93` use fresh `0x2c`-byte allocations
(`0x4c8944–0x4c8950`, `0x4c8a0a–0x4c8a2b`,
`0x4c8a84–0x4c8a93`). In the earlier `0x4c85d0` route, `ebp` is
`edi +0x20`, so the clears at `0x4c8686` and `0x4c86a8` write the
outer object's `+0x40`, matching the adjusted receiver already noted for
the call to `0x4ab780` (`0x4c862a–0x4c8654`). Other calls and aliases
remain separate cases.
The `0x4fe483` candidate sets receiver `+0x20` in initializer
`0x4fe450`; its sole direct call in the linear scan supplies a fresh
`0x138`-byte allocation (`0x4fe450–0x4fe483`, `0x56606f–0x566082`).
That invocation is distinct from the `0x48`-byte reward-entry allocation,
while other calls or aliases are not excluded.
The `0x515af7` clear is in `0x515aa0`, which also accesses receiver
`+0xa0f9` (`0x515aa0–0x515aa7`, `0x515af1–0x515b02`). Its two
direct calls pass their owner's embedded addresses `+0x10` and `+0xab5c`,
so this byte store is at owner `+0x30` or `+0xab7c` on those paths
(`0x534726–0x53473b`). The receiver's size and the adjusted paths differ
from an independently allocated reward entry; other aliases remain possible.
The initializer candidates at `0x520cc4` and `0x520d24` belong to
`0x520cb0` and `0x520d10`. Their direct calls shown in the linear scan
use fresh allocations: `0x520d97` and `0x520e94` allocate `0x4c` bytes,
while `0x520f43` and `0x5305ca` allocate `0x48` bytes
(`0x520d7a–0x520d97`, `0x520e77–0x520e94`,
`0x520f28–0x520f43`, `0x5305ae–0x5305ca`). The latter size matches a
reward entry, but these calls create distinct objects on their shown paths;
indirect calls and later aliases are not excluded.
The inline stores `0x520dcc`, `0x520e2a` and `0x520ec3` also clear
`+0x20` directly in separately allocated `0x4c`-byte objects
(`0x520da9–0x520dcc`, `0x520e0c–0x520e2a`,
`0x520ea5–0x520ec3`). The `0x5210b4` initializer has one direct call,
`0x53acc8`, on a `0x50`-byte allocation (`0x53ac9d–0x53acc8`);
the two intervening lookup helpers retain `edx`, which carries that
allocation (`0x50e640–0x50e687`, `0x50e6f0–0x50e734`). These observations
do not rule out indirect initializer calls or later aliases.
The paired `+0x22` stores at `0x520cc7`, `0x520d27`, `0x520dd3`,
`0x520e31`, `0x520eca` and `0x5210b7` follow those same initializer or
allocation paths. `0x520fce` is in the `0x520f90` initializer used by
the previously noted fresh `0x54`-byte allocation. At `0x52102e`, the
allocation-failure branch first sets `eax` to zero, so it does not address
a valid allocated entry on that branch (`0x52102c–0x52102e`).
The initializer stores at `0x521f77`, `0x522017`, `0x522094`,
`0x5220e4` and `0x5226d4` likewise have allocation-backed direct
paths. Their shown callers allocate `0x5c`, `0x4c`, `0x48`, `0x4c`
and `0x48` bytes, respectively (`0x53bc93–0x53bcbf`,
`0x53bd85–0x53bda5`, `0x548392–0x5483cf`,
`0x5221ff–0x522217`, `0x52295a–0x522975`). The `0x521ff0`
initializer containing `0x522017` has additional direct calls in the
same builder, so this example does not by itself cover every call path.
The initializer at `0x522710`, containing store `0x522753`, has one
direct call on a new `0x48`-byte allocation (`0x522910–0x522933`).
Inline stores `0x522820`, `0x52287a`, `0x5228d4` and `0x5229a4`
likewise follow separate `0x48`-byte allocations in that builder
(`0x5227f9–0x522820`, `0x52285c–0x52287a`,
`0x5228b6–0x5228d4`, `0x522986–0x5229a4`). Equal allocation size
alone does not make these objects the reward entries created elsewhere.
The paired availability writes in those routines are `0x521f7a`,
`0x522046`, `0x522097`, `0x5220e7`, `0x5226d7`, `0x522759`,
`0x522827`, `0x522881`, `0x5228db` and `0x5229ab`; they share the
receiver and direct-call limitations just described. `0x522a5b` is the
paired availability write in the separately traced constructor
`0x522a00`.
The inline `0x524083` clear also writes a new object: `0x52403e`
allocates `0x4c` bytes and retains the result in `esi` through the store
(`0x52403e–0x524083`). The intervening string helper's behavior and any
later aliases remain separate considerations.
At `0x52eccb`, the code clears `+0x20` in a newly allocated `0x2c`-byte
object and then writes the caller-supplied byte to the same member through
`edi` (`0x52eca4–0x52ece1`). This identifies the successful-allocation
path for both `0x52eccb` and `0x52ece1`; it does not describe later aliases.
The `0x5304a3` clear follows a fresh `0x4c`-byte allocation and uses
the returned pointer in `eax` (`0x530469–0x5304a3`), giving another
allocation-backed candidate rather than identifying a pre-existing reward
entry on that path.
The reward-entry constructor `0x51f670` clears `+0x22` at `0x51f69e`
before the reward builder overwrites that byte. The successful
`0x520ff0` construction path clears it again at `0x52101c` on its
separate `0x54`-byte object, as described above.
The paired availability writes `0x52408a`, `0x52ecd3` and `0x530494`
use those same successful allocation paths. `0x530106` follows a separate
`0x54`-byte allocation and `0x520f90` initialization
(`0x5300db–0x530106`); on allocation failure its base is zero.
Stores `0x53a50d` and `0x53a65d` clear members in fresh `0x30`- and
`0x40`-byte allocations (`0x53a4f0–0x53a50d`, `0x53a62a–0x53a65d`).
The initializer containing `0x53a6d8` has a direct call at `0x5463ed`
on a fresh `0x54`-byte allocation (`0x5463cc–0x5463ed`). These shown
paths do not identify the separately allocated reward entries as receivers.
The inline `0x53bb27` and `0x53c317` stores follow separate `0x30`-byte
allocations (`0x53bb0a–0x53bb27`, `0x53c2fa–0x53c317`). Six stores in
the builder beginning at `0x53c9e3`—`0x53ca0a`, `0x53ca64`,
`0x53cabe`, `0x53cb18`, `0x53cb72` and `0x53cbcc`—each follow a
separate `0x48`-byte allocation (`0x53c9e3–0x53ca0a`,
`0x53ca46–0x53ca64`, `0x53caa0–0x53cabe`, `0x53cafa–0x53cb18`,
`0x53cb54–0x53cb72`, `0x53cbae–0x53cbcc`). These are distinct
allocation paths, subject to later aliasing.
Their paired `+0x22` stores are `0x53a514`, `0x53a678`, `0x53a6db`,
`0x53bb2e`, `0x53c31e`, `0x53ca11`, `0x53ca6b`, `0x53cac5`,
`0x53cb1f`, `0x53cb79` and `0x53cbd3`; each uses the same receiver
and path limitations as its paired `+0x20` write.
The `0x53ad44` store follows a `0x4c`-byte allocation retained in `edx`.
The intervening dispatch helpers return constants through `eax` and leave
`edx` intact (`0x53ad0a–0x53ad44`, `0x50e790–0x50e7ea`,
`0x50e820–0x50e87a`). Thus the shown store initializes that allocation,
subject to the usual later-alias limitations.
The paired stores `0x4e0d7b` and `0x53ad4b` write `+0x22` on those
same respective fresh `0x30`- and `0x4c`-byte objects.
Seven more inline candidates initialize separate `0x40`-byte allocations:
`0x54574f`, `0x5458bd`, `0x545966`, `0x545dfd`, `0x545e60`,
`0x545f18` and `0x545f7b` (`0x545723–0x54574f`,
`0x54588a–0x5458bd`, `0x54593e–0x545966`, `0x545dda–0x545dfd`,
`0x545dda–0x545e60`, `0x545ef5–0x545f18`,
`0x545ef5–0x545f7b`). The conditional branches share their size pushes;
the stores are on successful-allocation paths.
Stores `0x54822b`, `0x54828f` and `0x54834d` each follow a separate
`0x50`-byte allocation (`0x548204–0x54822b`, `0x548271–0x54828f`,
`0x54831a–0x54834d`). Stores `0x556e91`, `0x556fa8` and `0x557045`
likewise follow allocations of `0x4c`, `0x50` and `0x4c` bytes
(`0x556e68–0x556e91`, `0x556f7a–0x556fa8`, `0x557027–0x557045`).
These observations describe their successful construction paths.
The `0x5f91fd`, `0x5f977f` and `0x5fe633` stores also have a concrete
non-reward receiver: startup constructs the manager at `0x89cf48` through
`0x5f9050` (`0x77ede0–0x77ede5`, `0x5f906a`, `0x5f91fd`). On the
`0x4e52cd–0x4e52d2` / `0x601c80` path, that manager is passed to `0x5fe5e0`, which
first calls `0x5f9720` on the same receiver and can increment its `+0x20`
after creating a child (`0x601cbc–0x601cc2`, `0x5fe5e0–0x5fe5e4`,
`0x5fe61e–0x5fe633`). `0x5f9720` can decrement that byte as it releases
a child (`0x5f9723`, `0x5f9750–0x5f977f`). Other calls and aliases are
not excluded.
The two stores `0x5bb244` and `0x5bb395` are in `0x5bb220` and
`0x5bb320`. Their direct calls found in the linear scan all pass fixed
receiver `0x86b7a4` (`0x5d1dc9–0x5d1dde`, `0x5d27db–0x5d27ec`,
`0x5bb41f–0x5bb424`, `0x5c0e53–0x5c0e5c`). Those calls therefore
write a static object's byte, not an allocated reward entry; indirect calls
and aliases are not excluded.
The dword stores `0x4b1290` and `0x4b12e6` initialize separate
successful `0x30`-byte allocation branches. The size is pushed before
the branch at `0x4b1254`; each branch calls the allocator and writes its
result directly (`0x4b1260–0x4b1290`, `0x4b12a8–0x4b12e6`).
The `0x4b1490` store similarly follows a `0x38`-byte allocation and
constructor `0x4b1200`, which returns its receiver
(`0x4b1420–0x4b143e`, `0x4b1318–0x4b1326`). The successful path then
stores a computed dword in that newly constructed object.
In `0x4a7330`, stores `0x4a73f3` and `0x4a745b` use a nonnull
allocation from `0x401e80`, with requested counts 7 or 2
(`0x4a7380–0x4a73a1`, `0x4a742e–0x4a745b`). That allocator reserves
64 bytes per count from an arena (`0x401e80–0x401ec5`); the second store
uses the returned address plus `0x40` as its base. These are arena-backed
construction writes on the shown path, subject to the arena's own alias
and lifetime rules.
The related arena writes `0x4a74c2` start with the returned base plus
`0x88`, then advance in `0x40`-byte steps while walking three table rows
(`0x4a7494–0x4a74c2`, `0x4a75a6–0x4a75c4`). The later two-row loop
starts from base `+0x148` and advances by `0x40` before its next pass
(`0x4a75ce–0x4a760e`, `0x4a76e9–0x4a7700`). On the alternate branch,
`0x4a7734` uses base `+0x40` (`0x4a770f–0x4a7734`). These give
adjusted-base routes for the remaining stores in that construction.
The `0x4b0d74` dword store is in `0x4b0d50`; its only direct call found
in the linear scan supplies a fresh `0x2c`-byte allocation
(`0x4ee4ef–0x4ee50f`). This identifies that construction path without
excluding indirect callers.
The initializer containing dword store `0x4ae82e` has six direct calls
that pass stack addresses (`0x4d0234–0x4d023b`, `0x4d34b5–0x4d34b9`,
`0x58e5d6–0x58e5da`, `0x58e66f–0x58e676`,
`0x58e76b–0x58e76f`, `0x58e7fd–0x58e804`). Its other three direct
calls pass embedded receivers at owner offsets `+0x98`, `+0x5c` and `+8`
(`0x4d6a00–0x4d6a11`, `0x4f1c51–0x4f1c6a`,
`0x586722–0x58672d`). These trace the direct calls found in the linear
scan; indirect callers and owner aliases remain possible.
The `0x4a560c` dword store is in `0x4a55e0`; its sole direct call in
the linear scan passes owner `+0x23c`, so this store reaches owner
`+0x25c` on that route (`0x4c1d4c–0x4c1d74`). The caller also accesses
owner fields through `+0x274`. Indirect calls and aliases remain separate
cases.
The indexed loop containing `0x4a661d` starts `esi` at owner `+0x184`
and advances it by four for four iterations (`0x4a6467–0x4a6477`,
`0x4a6619–0x4a662d`). Its `+0x20` stores therefore target owner
`+0x1a4`, `+0x1a8`, `+0x1ac` and `+0x1b0` on that loop, rather than
owner `+0x20`. The owner's provenance and any adjusted aliases remain
separate questions.
The `0x583be2` store is in `0x583b50`. Its sole direct call in the
linear scan passes an embedded receiver at owner `+0x4c`, so the store
is at owner `+0x6c` on that route (`0x49cccf–0x49ccdb`,
`0x49cd61–0x49cd7c`). The same owner is accessed at offsets through
`+0x52c` in that constructor (`0x49ccf7–0x49cd1f`); this shown path
does not identify a standalone reward entry.
The five stores `0x55743a`, `0x557498`, `0x5574fa`, `0x55755c`
and `0x5575be` each initialize a separately allocated `0x4c`-byte object
(`0x557413–0x55743a`, `0x55747a–0x557498`,
`0x5574dc–0x5574fa`, `0x55753e–0x55755c`,
`0x5575a0–0x5575be`).
Similarly, `0x55f946`, `0x56029d`, `0x56038e`, `0x56079d` and
`0x5612f6` each follow a fresh `0x30`-byte allocation
(`0x55f925–0x55f946`, `0x56027d–0x56029d`,
`0x560371–0x56038e`, `0x560780–0x56079d`, `0x5612d5–0x5612f6`).
Those same allocations also explain ten `+0x22` scan matches:
`0x557441`, `0x55749f`, `0x557501`, `0x557563`, `0x5575c5`,
`0x55f94d`, `0x5602a4`, `0x560395`, `0x5607a4` and `0x5612fd`.
Each follows the corresponding `+0x20` initialization on the same
successful allocation path.
The same applies to `0x5458d8`, `0x545982`, `0x545e1e`, `0x545e81`,
`0x545f39` and `0x545f9c` on the previously identified `0x40`-byte
construction paths, and to `0x548262`, `0x5482c6`, `0x548378`,
`0x556e98`, `0x556faf` and `0x55704c` on the previously identified
`0x50`- or `0x4c`-byte construction paths. These observations concern
the shown successful allocations, not later aliases.
Stores `0x55f498`/`0x55f52d` and `0x560e95`/`0x560f26` retain the
same `esi` from their respective fresh `0x54`-byte allocations; each
second store derives the byte from whether a local count is zero
(`0x55f457–0x55f52d`, `0x560e54–0x560f26`). The `0x53bcda` write
follows the previously identified `0x5c`-byte allocation and
`0x521f40` call. `0x559791` follows a fresh `0x60`-byte allocation and
`0x53aa80`, which returns its receiver (`0x559750–0x559791`,
`0x53aa80–0x53aaae`); `0x53ab14` is in `0x53aac0`, whose sole direct
call found uses another fresh `0x60`-byte allocation
(`0x5598d8–0x5598f4`). Other calls and aliases remain separate cases.
The base initializer `0x53a9d0` writes `+0x22` at `0x53aa16`. Its
direct calls in the `0x559481–0x5599d9` builder and at `0x53ab81` use
fresh `0x5c`-byte allocations; the two derived initializers reached
through `0x53aa9a` and `0x53aaef` have identified fresh `0x60`-byte
call paths (`0x559544–0x55957c`, `0x559750–0x55977d`,
`0x5598d8–0x5598f4`). This covers the direct calls found in the linear
scan and their shown caller paths, subject to indirect calls and aliases.
`0x55700b` updates `+0x22` after a helper check on the same freshly
allocated `0x50`-byte object initialized at `0x556faf`; the pointer is
saved in a stack slot across the calls (`0x556f7a–0x55700b`). The
allocation-failure branch stores zero in that slot, so it does not
identify a valid entry on that branch.
`0x545ace` uses the pointer stored at `[ebp+0x10]`; the successful
`0x54593e` allocation path stores its new `0x40`-byte object there at
`0x545988`, while the failure path stores zero (`0x54598d`). If the
slot remains unchanged through the intervening calls, the later write
targets that constructed object (`0x545a91–0x545ace`).
The remaining explicit byte store `0x5f17ef` occurs in constructor
`0x5f1670`, which reads the byte from `0x83aa79 + 40 * argument`.
Its two direct calls in the linear scan pass freshly allocated `0x9c0`-byte
objects and arguments 0 and 1 (`0x5f429c–0x5f42c4`,
`0x5f42ef–0x5f4312`). The constructor also registers its receiver in the
arrays at `0x8900ac` and `0x8900b4` (`0x5f170d–0x5f1725`). These
construction paths do not identify a reward entry; indirect calls and
adjusted aliases remain possible.
Three word-store candidates also have a concrete non-entry receiver.
`0x4a9b0e` writes through `[0x836498]`; the direct calls to the helpers
containing `0x4a9722` and `0x4a97a2` pass that same pointer
(`0x4f3659–0x4f366e`). `0x4d9990` assigns the global a fresh
`0x6c`-byte allocation (`0x4d9990–0x4d99d5`). These shown paths write
that object's `+0x20` and `+0x21`, provided the global retains the
constructed pointer; indirect calls and later pointer changes remain
separate cases.
The word stores at `0x4c620b`, `0x4c6218` and `0x4c6487` also use
`[0x836498]` as their base, covering offsets `+0x20..+0x23` on that same
shown object (`0x4c6206–0x4c6218`, `0x4c6481–0x4c6487`). Their
receiver depends on the global pointer remaining unchanged.
The dword store `0x4aec73` is part of initializer `0x4aec40`, which
clears fields through `+0x58`. Its sole direct call in the linear scan
uses a fresh `0x5c`-byte allocation (`0x4c65f2–0x4c6606`). This gives
that wider-store candidate a separate construction path; indirect calls
and aliases are not excluded.

The `0x4af6e0` entry handler responds to `0x0c407210` by requesting a
replacement with the name at `0x78f5d4` and a zero final argument
(`0x4af6e0–0x4af6f6`). The back handler at `0x495c40` can request that
same named replacement on its `0xe1fde1d1` path when `0x836326` is zero
(`0x495c73–0x495cba`). Both use `0x537980`, so their replacement mask is
inherited from the outgoing package as described above; the zero final
argument is not the replacement mask. This identifies two more routes to
that named package, without fixing their predecessor's mask or execution
history.

A different entry point, `0x555e80`, supplies mask `0xff` to `0x555d00`
(`0x555e80–0x555e9d`). On its immediate-load branch, `0x555d00` passes
that mask to `0x555860`, which writes it to all four package dwords
(`0x555e18–0x555e5a`, `0x555925–0x555937`). This is conditional on the
frontend manager being present and the named package not already being
loaded; it does not prove that this entry point loads the predecessor of
the reward viewer. For example, `0x4976b0` calls it with one of two package
names depending on `0x514d30` (`0x4976b0–0x49771f`).

There is also a conditional direct-load route for the reward-options
package. `0x4a3dc0`, `0x4a7c70` and `0x4a7cc0` pass its name at
`0x78f5a4` to `0x50c8d0`, which stores the pointer at `0x8384c8`
(`0x4a3dc0–0x4a3dd4`, `0x4a7c70–0x4a7c84`,
`0x4a7cc0–0x4a7cd4`, `0x50c8d0–0x50c8d9`). The message handler at
`0x4f39a0` calls the first routine on `0x33c42e03`; another handler calls
the latter two on `0x43da9fd0` and `0x33c42e03` respectively
(`0x4f39d0–0x4f39dc`, `0x4f3a5b–0x4f3a5d`,
`0x4c226d–0x4c2291`). If that pointer still names the reward-options
package when `0x558e80` runs with a frontend manager, it passes the name
and mask `0xff` to `0x555d00` (`0x558eac–0x558ec7`). On the immediate
load branch described above, a not-already-loaded package consequently
receives `0xff` in all four mask dwords. The linear scan also shows other
writes to `0x8384c8`, so this does not establish the pointer or package
mask at a later sponsor selection. The scan finds a direct call to
`0x558e80` at `0x5800ae`; the order and intervening state changes must
still be established for any particular visit.

Two more writers can select that same name. `0x53cc70` selects it when
global `0x83a640` is zero, while values 1 and 2 select other names and
other values store zero (`0x53cc81–0x53ccc7`). `0x528560` also selects it
on one jump-table destination and on the unsigned out-of-range branch
(`0x528592–0x5285b4`, `0x5285d3`). The direct call to `0x558e80` is in
`0x580090`, whose address can be installed in callback slot `0x865484`
when byte `0x7f63e0` is nonzero (`0x578350–0x578375`). The slot has
other writers, so this identifies a possible callback route without
establishing its execution or the selected name at that time.

The callback slot is actively consumed by `0x5811c0`: it clears the slot,
passes the companion value at `0x865488`, and calls the saved pointer. It
continues with a newly installed callback until the slot is empty or the same
pointer is reinstalled (`0x581202–0x58123a`). It then processes the state
manager queue at `0x600fa0` and performs another callback pass
(`0x581247–0x58129c`). Thus, if `0x578350` is in the slot on either pass and
`0x7f63e0` is nonzero, that pass can immediately continue to `0x580090` and
its reward-options load. Intervening callback effects and the package name
still matter. The two literal stores found for `0x7f63e0` set it to one:
`0x4a844d` during the `0x4a8410` teardown, and `0x4f4890` on the null-result
branch of the `0xc98356ba` handler. Computed and overlapping writes are not
excluded.

The two handlers at `0x4a7c70` and `0x4a7cc0` also enqueue event 8 with
argument 6 immediately after selecting the reward-options name
(`0x4a7c7a–0x4a7c8f`, `0x4a7cca–0x4a7cdf`, `0x5f4240–0x5f424c`).
The queue processor dispatches that event through the state-indexed table at
`0x80214c` (`0x600fb5–0x600fe3`). For state indices 0, 7 and 8, the
respective handlers `0x6037c0`, `0x603eb0` and `0x603d10` all map event 8
to their default return paths, as shown by their byte and destination tables
at `0x6038c0`/`0x6038a4`, `0x604240`/`0x604214` and
`0x603dc8`/`0x603db4`. This does not establish the active state for either
handler or the behavior in the other states.

The same table check maps event 8 to default returns in states 1 through 5
(`0x603ad8`/`0x603ac0`, `0x603ba0`/`0x603b90`,
`0x603cec`/`0x603ccc`, `0x60b71c`/`0x60b6e4`,
`0x603e9c`/`0x603e88`). State 6 instead dispatches to `0x606a1d` via
`0x606c48`/`0x606c24`. With argument 6 it calls `0x481210(6)`, then
`0x503040(0)`, clears `0x89e7b0`, requests state 0 via `0x603630`, and
queues event 11 (`0x606a1d–0x606a27`, `0x606ad2–0x606ada`,
`0x606afc–0x606b5f`). During queue processing the state request appends
exit, entry and update events rather than dispatching them recursively
(`0x603630–0x603657`, `0x601057–0x601065`). State-0 event 11 reaches
`0x603862` through `0x6038c0`/`0x6038a4`.
Depending on `0x89e7b0` and the result of `0x5f00f0`, it either calls
`0x5819c0` or requests state 0 again and queues event 16
(`0x603862–0x603890`). If event 16 is processed in state 0, it reaches
`0x60381e`, which calls `0x5819f0` (`0x6038c0`/`0x6038a4`,
`0x60381e–0x603829`). That routine installs callback `0x581820` in
`0x865484` (`0x5819f0–0x581a0d`). If the queue processing leaves that
callback in the slot, the second callback pass can invoke it in the same
`0x5811c0` update. Its comparison and global-state branches select either
`0x57f210` or `0x57f2d0` (`0x581820–0x581984`, `0x581989–0x5819b5`);
each path can clear an existing callback slot during its next transition
(`0x57f2ad–0x57f2b3`, `0x57dc79–0x57dc85`,
`0x57f2f2–0x57f2fc`). These are conditional state-machine routes; they do not
prove the active state when either screen handler enqueues event 8, or an
unconditional path to the direct-load callback.

The literal writer of the name selector `0x83a640` is `0x530a22`, which
copies the third argument of `0x5309e0`. Its four direct call sites in the
linear scan pass 0, 1, 1 and 2, respectively: `0x495b06`, `0x54ff6b`,
`0x54ff7d` and `0x55e66c`. In particular `0x495af0` passes zero and is
called on message `0x34dc1bec` at `0x4af49f–0x4af4a5` and
`0x4af521–0x4af52d`; if no
intervening write changes the selector, a subsequent `0x53cc70` selects the
reward-options name. Indirect calls and computed writes remain separate
possibilities, and this alone does not establish a complete screen history.

For the state-6 argument-6 route, if `0x89e7b0` remains zero until state-0
event 11, `0x603862` takes the `0x5819c0` branch. That installs callback
`0x5817d0`; the callback performs teardown and installs `0x57ff10`
(`0x5819c0–0x5819d6`, `0x5817d0–0x581803`). If the callback loop reaches
`0x57ff10`, that routine schedules `0x57fda0` as a completion callback
(`0x580004–0x58003f`). The latter schedules `0x5783d0` at
`0x57fef7–0x57ff00`, and `0x5783d0` submits `0x5783a0` to `0x486e70`
(`0x5783e1–0x5783fd`); `0x5783a0` installs the previously described
`0x578350` callback. This is a chain of conditional callback and completion
routes, not evidence that each completion occurs or that no other writer
changes the package name along the way.

The `0x5783d0` completion submits `0x5783a0` through `0x486e70`.
When `0x7faaa8` is not 1, that helper calls the submitted function
synchronously (`0x486e70–0x486e99`). When it is 1, it calls `0x486b30`,
which performs setup and then calls the same function if the global remains
nonzero through its initial check (`0x486b30–0x486bbc`). The submitted
function installs `0x578350` in the callback slot. A subsequent callback pass
that reaches it installs `0x580090` when `0x7f63e0` is nonzero; otherwise it
reinstalls itself (`0x578350–0x578393`). The callback loop stops when the
same pointer is reinstalled, so the latter case waits for another pass rather
than spinning (`0x581202–0x58123a`). This narrows the completion route but
still depends on the earlier completion and intervening state.

The preceding `0x57bd70` call stores its completion function and argument at
receiver `+0xd0` and `+0xd4`, increments the global pending count, and, when
receiver `+0xdc` is nonzero, starts a request and increments `+0xc8`
(`0x57bd70–0x57be20`). The request callback `0x571050` decrements `+0xc8`.
The consumer at `0x57ef8f` chooses a list entry with `+0xcc` zero and calls
`0x577de0`. That function sets `+0xcc` to one only when `+0xc8` is zero,
after its resource processing; the consumer then decrements the pending
count and invokes `+0xd0` with `+0xd4` (`0x577de0–0x577e9f`,
`0x57ef8f–0x57eff7`). Thus `0x57fda0` is invoked by that consumer after
the relevant entry becomes ready, subject to the entry remaining in the list
and its callback fields not being replaced.

The update at `0x5811c0` also calls the completion consumer at `0x5814c7`,
after both callback passes and the state queue processing. Each call to
`0x57ef60` examines at most one not-yet-ready list entry
(`0x57ef8f–0x57eff7`). If this update's call reaches the relevant ready
entry and the completion chain installs `0x578350`, the two callback passes
in that update have already ended; a later callback pass is needed to invoke
it. Other calls to the consumer can occur at other points, so this ordering
does not establish which call completes the entry or guarantee a later pass.

The `0x57ff10` route creates its completion entry through `0x57cef0` with
second argument 2, then registers `0x57fda0` through `0x57bd70`
(`0x580004–0x58003f`). The constructor stores that argument at entry `+0xc`,
clears `+0xc8`, `+0xcc`, `+0xd0` and `+0xd4`, and returns the entry
(`0x57cde0–0x57ce4d`, `0x57cedd–0x57cee3`). The allocator appends it to
the circular list headed at `0x8651a4` before returning it
(`0x57cf48–0x57cf5c`), on the successful allocation path. One removal
routine, `0x581130`, searches backward for entries whose `+0xc` equals 8;
for each such entry it repeatedly calls the completion consumer until
`+0xcc` becomes nonzero, then unlinks and releases the entry
(`0x581133–0x5811af`). Consequently that routine does not select this
type-2 entry while its type remains unchanged. This establishes only that
particular removal path, not the entry's full lifetime or eventual completion.
A separate removal helper, `0x580e90`, accepts an entry pointer and likewise
calls `0x57ef60` until that entry's `+0xcc` is nonzero before unlinking it
(`0x580e90–0x580ed3`). Another list-clearing helper, `0x57a280`, unlinks and
releases entries without that readiness loop (`0x57a280–0x57a2b8`); whether
it is called on this list during the route remains to be established.

The list-clearing helper has a concrete registration path: initializer
`0x77d830` initializes the list at `0x8651a4` and registers `0x7821f0`,
which tail-calls `0x57a280` with that list (`0x77d830–0x77d845`,
`0x7821f0–0x7821fa`). The registration helper appends the function to the
array ending at `0x8bb5e8` (`0x75c5ed–0x75c5fd`,
`0x75c50d–0x75c58c`). The loop at `0x75d4fc–0x75d52d` consumes that
array in reverse order when its enclosing function's second argument is zero.
This identifies a route that can clear the same list without waiting for
readiness; it does not establish that the loop runs during the reward route
or exclude other callers and indirect aliases.
The consumer is `0x75d4c0`; its wrapper `0x75d593` passes zero as the
second argument (`0x75d593–0x75d5a3`). Startup calls that wrapper after
`0x580e00` returns when its flag permits (`0x75be2b–0x75be43`). Other
direct calls to the wrapper appear at `0x5d1db0`, `0x6f6621` and
`0x73b2ac`; their conditions and any indirect calls are separate cases.

The startup wrapper has a second cleanup route: after `0x580e00` returns,
`0x75be43` calls `0x75d5b5` whether or not the flag allowed the preceding
`0x75d593` call. That wrapper passes zero as the second argument and one as
the third to `0x75d4c0` (`0x75d5b5–0x75d5c3`), so it also enters the
registered-function loop, then takes the third-argument branch at
`0x75d56d–0x75d57c`. If the earlier wrapper already consumed the registration,
the later call need not invoke it again. The exceptional startup path instead
uses wrappers that pass one as the second argument and therefore skip that
loop (`0x75be4a–0x75be70`, `0x75d5a4–0x75d5b4`,
`0x75d5c4–0x75d5d2`).

The `0x5d1db0` call is guarded more narrowly than its presence in a direct
call scan suggests. Both shown branches into `0x5d1d98` immediately follow
an assignment to `esi` and a zero test (`0x5d1d1d–0x5d1d24`,
`0x5d1d7e–0x5d1d85`); the subsequent test at `0x5d1daa` skips the call
when `esi` is zero. Assuming the intervening `0x55dda0` call preserves the
callee-saved register, neither shown branch invokes that wrapper. The other
listed sites call it from `0x6f661a` after running a separate callback array,
and from `0x73b2a0` after setting `0x8b7bc0` to -1; both have an `int3`
after the call (`0x6f65a3–0x6f65c0`, `0x6f661a–0x6f6627`,
`0x73b2a0–0x73b2b1`). These observations do not rule out indirect entry or
establish when either latter routine runs.

The owner array has a concrete population route. Startup initializer
`0x77e760` calls `0x5e3f90` on `0x88a320`; that constructor zeros 0x5dc
pointers starting at `+0x14` (`0x5e3fc8–0x5e3fda`). Handler `0x5deb80`
passes a block whose first dword is `0x34121` to `0x5de1c0` on that same
manager (`0x5deb80–0x5deb93`). The helper starts at block `+8`, uses the
size at `+4` to determine the end, and inserts each variable-length record
into manager `+0x14` indexed by its unsigned word `+0xa`. It advances by
`0x8c + 0x38 * signed_word(record + 0x34)`
(`0x5de1c0–0x5de22a`). Thus the owner pointers on this route point into the
supplied block; this is the road-record chunk also described in
`GPS-ROUTING.md`. The block's provenance, validity and lifetime, other
stores, and indirect calls remain relevant to the alias question.

The road-block handler is in the fallback loader table at `0x7fa8a8`.
For a nonzero chunk ID, `0x570d70` first queries `0x43c100`; only if that
lookup returns null does it walk function pointers from `0x7fa858` up to
`0x7fa8e8`, stopping on the first nonzero return (`0x570d75–0x570dba`).
The chunk walker `0x577ab0` passes each block to this dispatcher and advances
by its stored size plus eight (`0x577ab0–0x577ae1`). The reward completion
processing already described can reach that walker through `0x577c70`
(`0x577e57–0x577e73`, `0x577cf3–0x577cfa`), subject to its input pointers
and processing branches. Thus the handler's table membership identifies a
possible loader dispatch, but does not prove that a particular reward entry
contains a road chunk, that earlier handlers decline it, or how long the
block backing the indexed road pointers survives.

The corresponding fallback unload table contains `0x5e4820` at
`0x7fa938` (`0x577c46–0x577c65`). For chunk `0x34121`, it calls
`0x5e3ff0` on the same road manager (`0x5e4820–0x5e483d`). That helper
iterates all 0x5dc owner slots, and for each nonnull pointer clears the
slot indexed by the record's `+0xa`, adjusts manager counts, and may call
`0x575630` depending on record flag bit 0 (`0x5e3ff0–0x5e4068`). It does
not restrict that loop using its chunk argument. The resource-entry cleanup
at `0x577d80` dispatches unload for a nonnull `+0xd8` buffer before it may
free that buffer (`0x577d96–0x577dce`). This is one concrete way to retire
road pointers, conditional on that buffer containing the relevant chunk and
on the fallback unload dispatch reaching the handler; it does not establish
whether the cleanup occurs during the reward route.

Another removal path does select type 2: `0x581a20` sets `ebx` to 2,
then scans the list at `0x8651a4` for entries whose `+0xc` equals `ebx`
(`0x581a20–0x581a2e`, `0x581ba5–0x581bce`). For each match it calls
`0x57ef60` until `+0xcc` becomes nonzero, unlinks the entry, and calls
`0x577d80` before releasing it (`0x581c5f–0x581c9f`). Thus this path can
remove the type-2 entry and dispatch its resource unload, but waits for
readiness first. Whether it executes in the reward route and whether the
entry's callback is still installed when readiness is reached remain
separate questions.

`0x578320` installs `0x581a20` at callback object `+4`
(`0x578320–0x57833d`). Its direct callers at `0x526bad`, `0x540437`, `0x54072b`, and
`0x5f927b` install it on `0x865480` when `0x8654a4` equals 3; their other
branch calls `0x581020` (`0x526b9b–0x526bb4`, `0x540429–0x54043e`,
`0x54071d–0x540732`, `0x5f926d–0x5f9282`). Other direct calls at
`0x4e1297` and `0x53fced` also pass that callback object. Installation alone does not
establish that the callback executes while the reward entry is present.

The previously described direct-load callback `0x580090` writes 3 to
`0x8654a4` (`0x5800b3–0x5800ba`). Therefore, after that callback and before
an intervening write changes the value, any of the four conditional caller
paths above can install the type-2 cleanup callback. The callback loop at
`0x5811c0` consumes `0x865484`, which is precisely `0x865480 +4`; if a pass
reaches the installed pointer, it can run the type-2 cleanup. The ordering
and persistence conditions still matter, so this is not an unconditional
cleanup during the reward route.

One caller of the conditional scheduler is reachable from message handling:
`0x4af3a0` handles message `0x461a18ee` or `0x8867412d` by deriving a
value with `0x50d2a0`, storing it at `0x83a9d8`, and entering
`0x5404a0` (`0x4af55f–0x4af59d`, `0x4af60f–0x4af61d`). Message
`0x9a3b571d` takes the same entry without that value update. Another message,
`0x451e768e`, calls `0x4af360`; if `0x52a4c0` returns zero, that helper
submits `0x9a3b571d` with the screen's `+4` value to `0x55dda0`
(`0x4af539–0x4af549`, `0x4af360–0x4af393`). In `0x5404a0`, the path to
`0x54072b` first sets `0x89e7b0` to zero and `0x89e7c4` to 3, then calls
`0x601600`, `0x53f000`, `0x5264a0` and `0x4fe9f0` before testing
`0x8654a4` (`0x54052f–0x540592`, `0x5406f3–0x54072b`). This identifies
additional conditional routes to scheduling the cleanup, but does not prove
message delivery, the value of `0x8654a4` after the intervening calls, or
that a reward entry is still present.

The handler is slot `+8` of vtable `0x797548`, installed by constructor
`0x4df3a0` before it calls list builder `0x4af820` (`0x4df3cd–0x4df3e5`).
The builder's first allocated entry has vtable `0x790cf4`, whose slot `+4`
is `0x4af630` (`0x4af839–0x4af884`). On message `0x0c407210`, that entry
handler calls `0x558790` with `0x451e768e` among its arguments and submits
`0x96dda9e6` through `0x55dda0` (`0x4af630–0x4af675`). The argument alone
does not establish a later response or dispatch to the screen handler.

For the `0x9a3b571d` submission, `0x55dda0` looks up the supplied package
name with `0x51bb70` and calls `0x55b5c0` only when both the lookup's
`+0x14` and `+0x18` fields are nonzero (`0x55dda0–0x55ddcd`). The latter
can return early, including when `0x54e5b0` returns nonzero; on its common
forwarding path it invokes the receiver's vtable slot `+8`
(`0x55b5ee–0x55b5fc`, `0x55bc63–0x55bc75`). If that receiver still has
vtable `0x797548` and the forwarding path is taken, the message reaches
`0x4af3a0` synchronously. The lookup and early-return conditions therefore
still have to hold for the route.

For `0x9a3b571d`, the modal check is more specific: `0x54e5b0` returns
zero when screen `+0xc` is zero, but returns one when that pointer is
nonzero, since this message is neither `0xc98356ba` nor `0xd15c04ec`
(`0x54e5b2–0x54e5f3`, `0x54e648–0x54e690`). The base constructor clears
the pointer, and `0x51dc80` also clears it after releasing its former value
when nonzero (`0x551e1f`, `0x51dc80–0x51dcc1`). The latter is called by
the `0xd15c04ec` path in `0x54e5b0`. Two further cleanup paths clear the
same screen field through the modal object's `+4` backpointer:
`0x54c7f0` and `0x54c8a0` (`0x54c855–0x54c890`,
`0x54c8fe–0x54c939`). Their execution and intervening writes remain
conditions on message delivery.

A concrete writer is `0x555f80`: it allocates 12 bytes, puts the receiving
screen in the allocation's `+4`, initializes its other fields, and stores
the allocation at screen `+0xc` (`0x555f98–0x555ff5`). On allocation
failure it stores zero instead. It also clears `0x83a9c0` and sets screen
byte `+0x10` to one. The direct call scan includes `0x556253`, which passes
its screen receiver after an elapsed-time comparison
(`0x5561f6–0x556253`), as well as `0x4a3034` and `0x556523`. These
identify ways the field can become nonzero, but do not establish that any
of those calls runs on this particular reward screen. The confirmation
request from `0x4af630` goes through `0x558790`, `0x558680` and `0x558020`
(`0x4af650–0x4af665`, `0x55880c`, `0x558737`); it is not itself a direct
call to the `0x555f80` writer.

The named lookup's registration fields have a concrete lifecycle:
`0x51b9d0` stores its package argument at node `+0x18`, sets that package's
`+0x40` backpointer to the node, and stores the result of factory `0x50b790`
at node `+0x14` (`0x51b9d0–0x51ba37`). The factory scans a table of names
and function pointers, and returns zero if no matching entry has a nonzero
factory (`0x50b790–0x50b7e8`). Teardown `0x51ba60` destroys a nonzero
`+0x14`, clears that field, clears the package backpointer when present,
and clears `+0x18` (`0x51ba60–0x51baaa`). The screen setup at `0x54e4a0`
calls registration only when lookup by the package name succeeds
(`0x54e516–0x54e53c`). This connects the dispatch checks to setup and
teardown, without establishing their state at the time of the message.
The factory table is mutable: `0x50b8e0` compares the supplied name with
each table name and writes the supplied function at matching entry `+4`
(`0x50b8e0–0x50b90c`). In the confirmation request path, `0x558020` copies
the request to `0x838640`, updates the request identifier, and calls that
table writer with the request's name and factory `0x5542a0`
(`0x55821b–0x558244`). That factory allocates `0x390` bytes and calls
`0x5541c0` on success (`0x5542a0–0x5542ed`). This shows a concrete factory
installation for that request, conditional on a matching table name and
successful allocation; it does not prove that the later package lookup
selects the same entry or that the response message is sent.
The constructed object copies the request into its own `+0x58` and installs
vtable `0x79c88c` (`0x5541c0–0x55421b`). Its destructor `0x5511e0` calls
`0x51cdf0` with object fields `+0x50`, `+0x378` and `+0x54` when `+0x50`
is not -1 (`0x5511fd–0x551239`). That helper checks the frontend manager,
its `+8` member, and a named node's `+0x18`, then submits an entry through
`0x51aa20` (`0x51cdf0–0x51ce49`). The latter links an allocated entry into
the receiver's list and increments its count (`0x51aa20–0x51aae3`). This
is a conditional response-submission path; object destruction and eventual
delivery depend on subsequent state.

For this request, the fifth argument to `0x558790` is `0x451e768e`.
Tracing the argument through `0x558680` places it at request `+0x304`,
and the copy in `0x5541c0` places it at the constructed object's `+0x35c`
(`0x4af650–0x4af665`, `0x5587e0–0x55880c`,
`0x5586b0–0x5586da`, `0x5541ea–0x554219`). If `0x54c050` is invoked
for that object with message `0x0c407210` and an argument whose `+0x10`
equals `0xb8a7c6cc`, its nonzero `+0x380` branch copies `+0x35c` to
`+0x50` (`0x54c140–0x54c145`, `0x54c1bc–0x54c1c8`,
`0x54c264–0x54c279`). The destructor can then submit that value through
the response path described above. This is conditional on the handler and
selection being reached, and on the response field remaining intact.
Slot `+8` of the installed vtable is `0x54c050`. The same request builder
writes 2 to request `+0x328`, which is copied to
object `+0x380`; thus the nonzero test succeeds while that value is intact
(`0x55871e`, `0x55821b–0x55822c`, `0x554211–0x554219`).

The queue has a consumer at `0x541fc0`: for an entry whose destination
field `+0x10` is -1, it calls vtable slot `+0x18` on the manager's `+0x10c`
object, then destroys and removes the entry (`0x542019–0x54201f`,
`0x542208–0x54224c`, `0x5422c5–0x542329`). The submission in `0x51cdf0`
passes -1 for that destination (`0x51ce39–0x51ce49`). A frontend update
calls the queue consumer at `0x558df7`, and again if the queue remains
nonempty (`0x558df1–0x558e0f`). Constructor `0x5372e0` installs vtable
`0x79bcd8` and stores its receiver in the new queue manager's `+0x10c`
(`0x5372fa–0x53735a`); slot `+0x18` is `0x55dd50`. The normal creation
path stores that constructed receiver at `0x8384c4`
(`0x537869–0x537898`). For message `0x451e768e`, `0x55dd50` tail-calls
`0x55dce0`, which searches nodes for the package pointer and calls
`0x55b5c0` when the node also has a nonzero screen pointer
(`0x55dd50–0x55dd6b`, `0x55dcf5–0x55dd32`). This links the queued response
to the earlier screen dispatch under those conditions, provided the vtable
and registration remain intact and an update consumes the entry.

The `0x52a4c0` test on the response route compares a saved snapshot with a
fresh serialization. Its snapshot pointer is `0x83a9d0 + 0x16778`, or
`0x851148`. A null pointer returns zero immediately; otherwise the helper
serializes the current state, compares the buffers, frees the temporary and
snapshot buffers, clears the snapshot pointer, and returns the comparison
result (`0x52a4c0–0x52a5c9`). A full-disassembly scan for that offset and
literal address finds nonzero-capable writers at `0x52a496` and `0x552cfb`.
The first is reached from this screen on messages `0x1fab5998`,
`0x43da9fd0`, `0x35f8620b` and `0x28c2c1b8`, passing zero as its argument
(`0x4af3df–0x4af3ed`, `0x4af4a7–0x4af4c2`, `0x4af502–0x4af515`). It
allocates and serializes only when no snapshot exists and receiver byte
`+0xa108` is nonzero for that argument (`0x52a460–0x52a4b1`). The other
writer has its own global and argument guards (`0x552cc0–0x552d16`).
Thus the response can either take the save-confirmation path or send
`0x9a3b571d`, depending on the snapshot's creation and comparison; indirect
or adjusted-address writes and intervening state remain relevant.
Receiver byte `+0xa108` on this route is `0x844ad8`, the save-setting byte
discussed in `CRIB-SAVE.md`. The settings handler changes it at
`0x49b18c–0x49b1e8`; the setting display distinguishes Prompt from Off using
that byte when autosave is clear (`0x49b221–0x49b254`). The same reward
handler frees and clears the snapshot on message `0x34dc1bec`, and on
`0x30ed2368` after an intervening call (`0x4af451–0x4af46e`,
`0x4af521–0x4af526`, `0x5032c0–0x5032d6`). These paths explain additional
state changes but do not determine their order relative to the response.

The second snapshot writer also has a route from the same list builder as the
confirmation entry. `0x4af820` installs vtable `0x790cfc` on another entry
(`0x4af936–0x4af95c`); its slot `+4` is `0x4af680`. On message
`0x0c407210`, that handler calls `0x552cc0` with first argument 1
(`0x4af683–0x4af69a`), satisfying that writer's nonzero-argument test.
The writer still requires `0x838540` to be zero, the snapshot pointer to be
null, and the save-setting byte to be nonzero (`0x552cc7–0x552ce4`).
The first confirmation entry uses a different vtable and handler, so this
identifies another possible history rather than a snapshot created by the
confirmation itself. `0x55bef6–0x55bf0a` can set `0x838540` from the
snapshot comparison result when the byte was zero, and `0x50e2d0` clears it;
the order of these paths remains material.
A further direct caller, at `0x4fcc21–0x4fcc3a`, clears that global through
`0x50e2d0` immediately before invoking `0x552cc0` with first argument 2.
On that path the global-byte guard is therefore satisfied absent an
intervening write; the null-snapshot and save-setting guards still apply.
Another entry reaches the same call instruction by a jump: for message
`0xc519bfc0`, argument 8, and a nonzero screen byte `+0x1a7`, the handler
can clear `0x838540` through `0x50e2d0` and jump from `0x4fcb75` to the
call at `0x4fcc3a` with first argument 4 (`0x4fc94d–0x4fc958`,
`0x4fca07–0x4fca29`, `0x4fcabe–0x4fcb75`). This route requires the
`0x503590` check to return zero and, when `0x516360` returns nonzero,
also requires `0x5165e0` to return nonzero. It additionally requires
`0x7f444c` to differ from both 4 and 0x10; the latter value routes to
`0x552e30` instead. Calls between the clear and the snapshot writer can
still affect state. The null-snapshot and save-setting checks remain
necessary, and this separate screen path does not establish that it runs
before the reward confirmation.
The same handler also calls `0x552cc0` with first argument 3 at
`0x4fc44d–0x4fc461`, for message `0x0c407210` or `0x406415e3`
(`0x4fc231–0x4fc250`). Reaching it requires screen byte `+0x1a7` to be
nonzero and the value tested at `0x4fc359` to be 0x20. If the incoming
value was 0x20, `0x5165e0` must return nonzero and the handler replaces
that value with `0x850078` before the test (`0x4fc2e5–0x4fc35c`). This
path does not itself clear `0x838540` immediately before the call; all
three snapshot state checks therefore remain relevant.
Message `0x35f8620b` sets that screen byte to one (`0x4fc2ad–0x4fc2c0`),
subject to the handler's initial argument and global-state check
(`0x4fc1f0–0x4fc215`). Its ordering relative to the selection message
and any other writers remains relevant.

A full linear-disassembly scan for direct accesses at displacement `0x1a7`
finds the initialization at `0x4f9e45` and the message-handler write at
`0x4fc2ba`. Constructor `0x4f9d90` clears the byte and installs vtable
`0x79770c`; that table's slot `+8` points to the handler `0x4fc1f0`
(`0x4f9db9–0x4f9dbe`, `0x4f9e3e–0x4f9e45`, table entry `0x797714`).
Factory `0x4fc190` allocates `0x1b8` bytes and invokes that constructor
(`0x4fc1a6–0x4fc1ca`). In the captured registration table, the entries
at `0x7f85c4` and `0x7f85e0` associate that factory with
`UI_QRCarSelect.fng` and `UI_OLCarSelect.fng`, respectively. The scan does
not exclude adjusted-base, wider, or indirect writes. The separate derived
constructor `0x4fb320` replaces the table with `0x797a30`, whose slot `+8`
is `0x4f2ca0`; the base handler is therefore not guaranteed for every object
initialized by `0x4f9d90`. These registration entries identify separate
screen histories, not proof that either screen precedes the reward response.

The car-selection state at `0x7f444c` is copied from the indexed dword at
`0x83aac0 + 0xab4c * [0x85ad28]` by the screen constructor and again when
the screen changes its index (`0x4f9e6d–0x4f9e97`,
`0x4fa2a0–0x4fa2c2`). The constructor also calls `0x4eeb90`, which can
replace both values with 3 if `0x534850` finds no matching entries
(`0x4fa0ac`, `0x4eeb93–0x4eebdb`). That helper checks 91 pointers, including
each candidate's `+0x14` mask and either its `+0x7f5` byte or a further
predicate (`0x534869–0x5348d1`). On the first-argument-2 snapshot route,
the handler writes 3 to both values immediately before clearing `0x838540`
and calling `0x552cc0` (`0x4fcc05–0x4fcc3a`). The separate jump from
`0x4fcb75` enters at the call and bypasses those writes. These observations
do not establish the state at a later confirmation or rule out intervening
and indirect writes.

The selection value can change after initialization through the same screen
handler. A full linear-disassembly scan for direct references to `0x7f444c`
finds a writer in `0x4eed10`, called from `0x4fc8b5` and `0x4fcccb`.
The latter call requires message `0xd9feec59` and nonzero screen byte
`+0x1a7` (`0x4fcca8–0x4fcccb`). The other call uses either `0x5073ef13`
or `0xd9feec59` after testing screen members `+0xd0` and `+0xd4` through
`0x52d100`, and also requires the byte to be nonzero
(`0x4fc809–0x4fc8b5`). Depending on the current value, `0x850078`, the
argument and results from `0x497ee0`, `0x4eed10` selects another value;
when it changes, it writes both the indexed dword and `0x7f444c`
(`0x4eed10–0x4eef9d`). A separate call from the handler to `0x4ef090`
can also write 3 to both fields after its own checks
(`0x4fc5a1`, `0x4ef090–0x4ef189`). These writers mean that the constructor's
initial value alone cannot determine the later snapshot branch. The scan does
not rule out indirect or adjusted-address writes.

One concrete producer of the `0x20` mode used by the first-argument-3
snapshot route is menu entry handler `0x4aed30`. On message `0x0c407210`
it sets `0x850078` to `0x20`, clears `0x838540` through `0x50e2d0`, and
calls `0x537980` with `UI_QRCarSelect.fng` (`0x4aed30–0x4aed76`; string
at `0x78f354`). The intervening `0x404800` returns zero in this executable,
so the package-opening branch is taken. `0x537980` forwards only if the
frontend manager at `0x8384c4` is nonzero (`0x537980–0x53799e`). The entry
has vtable `0x790c48`, whose slot `+4` is the handler; builder `0x4aee30`
constructs it with label key `0xb0c46023` (`0x4aef6f–0x4aefb1`). Screen
constructor `0x4df140` initializes the mode to 2 before invoking that builder
(`0x4df172–0x4df1a9`), and factory `0x4ed6b0` allocates and constructs the
screen (`0x4ed6c6–0x4ed6ea`). This identifies a possible history for the
snapshot call, subject to screen dispatch, the later selection checks and
intervening mode or snapshot-state changes; it does not establish that the
history precedes a reward confirmation.

The `0x5165e0` check scans 20 records at receiver `+0x544`, stride
`0x434`, for the first zero dword at record `+8`; it returns false if all
20 are occupied and otherwise tests the computed record pointer
(`0x5165e0–0x516612`). The car-selection handler obtains the receiver from
`0x495240`, using screen `+0x5c` as an index; that helper accepts only
indices 0 and 1 (`0x4fc2f3–0x4fc308`, `0x495240–0x49525f`). Record
construction clears `+8` (`0x52a602–0x52a620`, `0x516b50–0x516b56`),
and `0x52a8a0` also clears it across the 20 records (`0x52a8ad–0x52a8d8`).
Conversely, `0x52a710` can select an empty record through `0x5036c0` and
write a generated nonzero-capable key at its `+8` while copying another
record's data (`0x52a720–0x52a787`). `0x52a6c0` can clear a matching
record's `+8` under its lookup checks (`0x52a6c3–0x52a6ee`). These
indexed and pointer-based stores would not be found by a scan for an
instruction storing directly to receiver `+0x54c`; their ordering matters
to the capacity check.
The snapshot-route helper `0x552cc0` itself calls `0x52a710` when its key
matches an entry in the receiver's first indexed list
(`0x552d48–0x552d93`), after the optional snapshot serialization. Thus the
same operation can consume a free record after the preceding capacity check.
The screen's `0x4ef090` path calls `0x52a6c0` for the selected key after
`0x5163a0` succeeds and `0x516340` fails (`0x4ef0b2–0x4ef10d`,
`0x4ef146–0x4ef149`); the lookup and non-protected-record checks in
`0x52a6c0` still determine whether it clears a record. This connects both
the potential allocation and release to the car-selection flow without
fixing their order in a particular history.

The occupancy keys also have a bulk restore writer. `0x516850` walks 20
records at receiver `+0x544`, stride `0x434`, and copies each key from its
input buffer to record `+8` (`0x5168b8–0x51691e`). Its counterpart
`0x5166b0` serializes those keys (`0x51672a–0x516795`). The direct-offset
scan for `+0x54c` finds the address calculation, but the actual restore store
uses the adjusted pointer at `0x5168d0`. Thus occupancy can change without
passing through either the allocation or release helpers above.

One caller is snapshot rollback `0x5347c0`: if the snapshot pointer is
nonzero and manager `+0x156a8` equals 4, it restores the indexed profile
through `0x516850`; otherwise it calls `0x5344d0`, which also invokes that
restore helper (`0x5347c0–0x534817`, `0x5344d0–0x534504`). The ordinary
non-success memory-card response calls rollback at `0x4fd623–0x4fd633`,
subject to the earlier flag and profile-name branch (`0x4fd5ee–0x4fd623`).
Another route, `0x534770`, is called by the memory-card callback at
`0x4a9931` when the operation fields satisfy its checks
(`0x4a98f4–0x4a9931`). It likewise chooses the indexed restore or
`0x5344d0` based on manager `+0x156a8` (`0x534770–0x5347ab`). These
routes make saved or snapshot contents relevant to the capacity check; they
do not establish the restored keys or their ordering in a particular screen
history.

The restore selector `manager +0x156a8` is the same global `0x850078`
used for the car-selection mode above. A full linear-disassembly scan for
the displacement finds a store of 2 at `0x534753`; scanning the absolute
address also finds a store of 4 at `0x54044c`. The latter executes at the
end of `0x53feb0` when `0x7faa1c` equals 2 (`0x540443–0x540456`). The
same function can first overwrite `0x7faa1c` with 1 when `0x8650b0` is
nonzero (`0x53fed6–0x53ff0f`), so the incoming value alone does not determine
that branch. The scan does not exclude adjusted-address or indirect stores.

Another direct writer of `0x7faa1c` is `0x580130`. With a nonzero
`0x8650d0` at that point, it takes the value returned by `0x57e2a0`;
otherwise it writes zero (`0x580177–0x5801ec`). `0x57e2a0` reads a
variable-length value from the input associated with `0x8650d8` and returns
the assembled value (`0x57e2a0–0x57e311`, `0x57e384–0x57e39f`).
`0x580d90` calls the writer after setting up input, if `0x8650d0` is
nonzero (`0x580d90–0x580de9`). A separate path at `0x580e00` calls
`0x53feb0` when `0x580880` returns zero and `0x864fac` is nonzero
(`0x580e2c–0x580e45`); `0x4eb39c` is another direct caller on message
`0xed5a2448`. These links identify sources for the mode-4 restore branch,
but the input value and ordering relative to rollback remain to be traced.

The input to that mode writer has a concrete replay-file route. If
`0x8650c8` is nonzero, `0x57d6e0` tries `ReplayJoylog.jlg`, and when the
name is nonempty and the file check succeeds it constructs a stream with
that name and the file size, stores it at `0x8650d8`, and sets `0x8650d0`
to 1 (`0x57d6ee–0x57d792`; filename at `0x7a09d0`). The stream constructor
copies the name to object `+0x24` and initializes its positions and buffer
(`0x572fd0–0x573016`); `0x57e210` opens that name and fills the buffer
(`0x57e232–0x57e25c`). The initializer `0x580d90` calls this setup, then
reads a string through `0x57e4d0` before calling `0x580130`
(`0x580d96–0x580de9`). Within the latter, `0x7faa1c` receives the third
32-bit value read after that string; the first two go to `0x864fac` and
`0x7faa18` (`0x580130–0x5801ec`). Each read can end the active stream, so
later fields can instead receive zero. The read helper consumes tagged,
variable-length values and can skip tags using the table at `0x7fb441`
(`0x57e2b0–0x57e39f`). This identifies a replay-file history, not the value
in a particular file or proof of its ordering before a reward response.

The boot override also has a file output route: when `0x8650b0` is nonzero
and `0x89e830` is zero, `0x5fca35` passes its address and four bytes to
`0x57cb00` with the name `FinishedBooting.bin`, then sets `0x89e830`
(`0x5fca35–0x5fca60`; name at `0x7a63c4`). That helper writes the supplied
bytes to the named file (`0x57cb00–0x57cb63`). This is a read of the flag,
not a writer; a direct absolute-reference scan does not identify how the
flag becomes nonzero, and indirect or adjusted-address stores remain to be
investigated.
The caller supplies tag 1 for the string and these three values. The table
entry for tag 1 names it `JOYLOG_CHANNEL_JOYEVENTS`; entries 11 and 12 have
nonzero skip bytes and name `JOYLOG_CHANNEL_REPLAY_SNAPSHOT_DATA` and
`JOYLOG_CHANNEL_PRINTF`, respectively (table at `0x7fb440`, stride 12).
The skipped entries may therefore occur between the values without becoming
the mode value. This classification comes from the executable's captured
table and does not determine the contents of the replay file.
The matching capture path writes those same three globals in that order:
`0x57ddf0` writes `0x864fac`, `0x7faa18`, then `0x7faa1c` as tag-1
32-bit values when capture flag `0x8650d4` remains nonzero
(`0x57ddf0–0x57de53`). The alternate setup in `0x57d6e0` constructs the
capture stream with `CaptureJoylog.jlg` and sets that flag
(`0x57d7a8–0x57d7fb`). A recorded value thus reflects the earlier capture
state; the writer does not establish that state's value.

The initialization order constrains that capture history. `0x580e00` calls
`0x57ed10`, which calls `0x580d90`; the latter reads the replay header when
playback is active and then tail-calls the capture writer `0x57ddf0`
(`0x580e1a–0x580e29`, `0x57ed42–0x57ed4c`,
`0x580d96–0x580df4`). Only after `0x57ed10` returns does `0x580e00` test
playback and `0x864fac` and potentially call `0x53feb0`
(`0x580e2c–0x580e45`). Thus this initialization's header capture occurs
before its own possible boot override of `0x7faa1c`; it does not record that
later override as its header value. Calls within `0x57ed10` after the header
and other indirect writers could still alter the value before the mode test.
The executable's direct startup caller reaches `0x580e00` at `0x75be2b`.
The playback check at `0x580880` immediately returns false if either
`0x8650d0` or `0x864fec` is zero (`0x580880–0x58089d`), so the
`0x53feb0` route does not require playback to have ended when the latter
word is zero. When the check succeeds instead, `0x580e00` calls `0x4fef60`,
which sets `0x864fac` to 1 and enters `0x581020`; it bypasses that call to
`0x53feb0` (`0x580e2c–0x580e4a`, `0x4fef60–0x4fef74`). A linear scan
finds only the read at `0x58088f` for the literal address `0x864fec`;
this does not rule out indirect writes or determine its runtime value.
One computed store can address that word: `0x571130` clears
`0x864f80 + 4 * argument` without checking the argument, so argument 27
would clear `0x864fec` (`0x571130–0x57113f`). The four direct calls found
in the linear disassembly all come from `0x5db010` and pass 0, 1, 2 and 3
(`0x5db027–0x5db03d`), which clear only `0x864f80–0x864f8c`.
The same unchecked helper could also clear `0x8650b0`, `0x8650c8`, or
`0x8650e4` if passed 76, 82, or 89 respectively; the four observed direct
calls do not use those indices. Another indexed reader at `0x57a510` loops
over only indices 0 through 3 (`0x57a515–0x57a574`). These observations
leave indirect callers or other computed stores to investigate; they do not
establish that any of these words is cleared in a given startup.

There is a further cursor dependency in the startup route. When capture is
inactive and playback is active, `0x580d90` calls `0x57e690` before reading
the replay header (`0x580d9b–0x580dbc`). That helper loads the replay file
into a separate buffer and repeatedly calls `0x573090` for tag 13 until the
reader returns zero (`0x57e690–0x57e702`). The reader advances the shared
offset at `0x8650e4` while scanning tagged records and stops when the offset
reaches the buffer size (`0x5730a2–0x57312b`). The helper frees its buffer
without resetting that offset (`0x57e704–0x57e715`). Later, `0x580880` loads
the replay file again and uses the same offset for its first tag-11 read;
it resets the offset after the first read returns nonzero and the subsequent
scan ends (`0x58089e–0x58090e`). The next read may return zero immediately:
the loop increments its counter before making that read, so a single nonzero
read is sufficient to reach the reset. The reader returns the number of
matching payload bytes copied, so even a short nonzero read satisfies the
check; the caller does not require all 12 requested bytes
(`0x573104–0x573130`, `0x5808c8–0x5808e8`). Consequently, if the earlier
scan reaches the end of the same-size file and no intervening write changes
the offset, the first tag-11 read returns zero and `0x580880` returns false, even when both initial
flag checks pass. The direct absolute-reference scan finds only the reader's
offset store and the later reset, but does not exclude indirect writes,
changes to the file, or malformed input; it also does not establish that
this playback-without-capture branch runs in a particular history.

The other direct caller of the shared reader is `0x579200`, which requests
tag 12 in four-byte units (`0x579220–0x579235`). The linear disassembly
finds its only direct calls at `0x58093a` and `0x58094e`, both within the
successful snapshot path of `0x580880` and after that path resets the cursor
at `0x58090e`. The remaining direct reader calls are the tag-13 scan and
the tag-11 reads in `0x580880`. Thus none of the reader's direct call sites
identifies an independent cursor reset between the tag-13 scan and the
startup check. The initialization routine still makes many calls in that
interval (`0x57ed4c–0x57edf2`), and the direct-call scan does not rule out
indirect calls or computed writes to the cursor.

In the captured executable, `0x864fec`, `0x8650b0`, and `0x8650e4` lie
in the virtual, zero-filled tail of the `.data` section: its RVA is
`0x3e8000`, virtual size is `0xd35f8`, and raw size is `0x35000`.
Consequently their initial mapped bytes are zero, before any runtime writes.
This establishes an initial state only; it does not exclude subsequent
indirect or computed stores before the startup checks.

The replay setup switch `0x8650c8` and the playback and capture flags
`0x8650d0` and `0x8650d4` also start in that zero-filled section. When
`0x57d6e0` sees the switch clear it returns without setting either flag
(`0x57d6ee–0x57d702`, `0x57d805–0x57d819`). A full linear-disassembly
search finds only the read at `0x57d6ee` for the switch's literal address;
the unchecked indexed clear described above is not a nonzero writer. This
does not exclude computed or indirect writers to the switch or flags.

Playback can also be enabled outside file setup. The state machine at
`0x57be30`, called with the nonzero object at `0x8650b8` by `0x5812d0`,
sets `0x8650d0` to 1 in state 4 when its `+0x28` count is at least `+0x30`
and the object at `0x8900d8` begins with 4 (`0x57bfb3–0x57bfd5`). In
state 1 it instead clears the playback flag and advances the state
(`0x57bec6–0x57bed1`). This is another possible runtime writer, but its
state and ordering relative to startup or reward handling are not established.
The object is allocated by `0x60a680` and constructed by `0x57a860`
(`0x60a6a5–0x60a6d4`). The constructor clears its state at `+0x24` and
its counters at `+0x28` and `+0x30` (`0x57a907–0x57a90d`), so the
state-4 playback enable requires subsequent state changes; construction
alone does not take that branch.
In the state-machine routine itself, the transition from state 0 to state 1
requires playback already to be nonzero and `0x7fb724` to equal object
`+0x20` minus 1 (`0x57be30–0x57be57`). State 1 then clears playback;
state 2 can set state 3, and state 3 can advance to state 4
(`0x57bec6–0x57bfad`). Thus, starting from the constructed state and
following only these transitions, the state-4 writer cannot be the first
source of nonzero playback. Other writers of the object's state and indirect
writes remain possible.

The state-4 count has a concrete advancing writer. `0x5809c0` reloads the
object from `0x8650b8`, and, while `+0x28` is less than `+0x30`, either
decrements the nonzero delay at `+0x2c` or reads the next two bytes from the
word array at `+0x34`, increments `+0x28`, and sets the delay to 2
(`0x580b3a–0x580b79`). A nonzero low byte is then passed to `0x579390`
with the other byte (`0x580b7b–0x580b97`). State 3 sets the count to zero,
the limit to 23, and the delay to zero before entering state 4
(`0x57bf9c–0x57bfad`). In the frame routine `0x5812d0`'s containing
function, the state-machine call precedes the conditional calls to
`0x5809c0` at `0x5813af`, `0x5813ed`, `0x581434`, and `0x58146b`.
Thus this call order can advance the state-4 count after the state check;
it does not by itself establish the number of frames, the game-state
condition, or a first source of playback.

The frame word `0x7fb724` used in the state transitions has an indirect
restore path in addition to its direct stores. `0x57bba0` passes its address
to `0x571770` (`0x57bbcb–0x57bbd2`). When serializer byte `+0x40` is
clear and byte `+0x41` is set, that helper forwards to `0x5715b0`, which
copies bytes from the serializer buffer to the supplied address when its
bounds check passes (`0x5717d6–0x5717e1`, `0x571670–0x57168a`,
`0x5715b0–0x5715ee`). The direct call chain includes
`0x60a610 → 0x5ff890 → 0x57bba0` (`0x60a624–0x60a636`, `0x5ff989–0x5ff98b`).
Separately, `0x576cf0` clears the word and `0x57a0e0` increments it
(`0x576cff–0x576d24`, `0x57a16b–0x57a18d`); the frame routine calls the
latter at `0x5814ea`, after its state-machine call. These sources identify
possible values and ordering within that frame, but do not determine the
restored bytes or the frame on which a transition occurs.
The caller immediately above this chain is `0x57bfe0`: after its name
comparison selects the non-early-return path, it passes the same serializer
to `0x60a610` (`0x57bfe5–0x57c05c`). Direct calls to `0x57bfe0` occur at
`0x57c120`, `0x57c1c2`, and `0x57c1e6`; this establishes a route through
the replay object, without assuming which serializer mode or data is present.
At `0x57c1d0`, the third caller resets the serializer position, sets byte
`+0x41`, calls `0x57bfe0`, clears the byte, and copies the resulting frame
word to the replay object at `+0xd0` (`0x57c1d3–0x57c1f3`). This is the
restore-mode route when `+0x40` is clear and the other checks above pass.
The linear disassembly has direct calls to `0x57c1d0` at `0x4c1166`,
`0x57d1b8`, and `0x57d1e0`.
`0x57d190` can make the latter two calls after lookups for the names at
`0x7a08c0` and `0x7a082c`, respectively; each call requires its lookup to
return nonzero (`0x57d1a3–0x57d1e0`). The object-setup path calls
`0x57d190` when byte `0x89e7ad` is nonzero (`0x60a89e–0x60a8b1`).
The subsequent name comparison in `0x57bfe0` and serializer mode checks
still determine whether the frame word is restored.

The restore-enable byte `0x89e7ad` also has a direct initialization route.
`0x4fef60` calls `0x579190`, which resets the structure at `0x89e7a0`
with `0x5ed5f0`, deserializes a selected list entry through `0x5ed6b0`,
then sets the byte to 1 (`0x5791cb–0x5791f6`). The reset clears 32 words
starting at `0x89e7a0`, including that byte (`0x5ed5f0–0x5ed5fc`).
The linear disassembly finds `0x4fef60`'s only direct call at `0x580e35`,
after the successful `0x580880` check described above. The successful
check itself clears playback at `0x58099f` before returning true. This links
that direct writer to the snapshot path rather than supplying an independent
first source of playback. It does not exclude indirect calls or other writes.

The selected entry is connected to that snapshot path: before returning true,
`0x580880` links two buffers into the list rooted at `0x86519c`, assigning
one the name `REPLAY_RACE_SNAPSHOT` at `0x7a082c`
(`0x58092a–0x580987`). `0x579190` searches
that list for the same name (`0x579190–0x5791c9`). Later, `0x57d190`
looks up that name before its second restore call, as noted above. The
contents still depend on the replay data and serializer checks, and list
search or subsequent calls do not establish the bytes restored in a
particular history.

The separate restore call at `0x4c1166` obtains its serializer from screen
object `+0xcc`. One writer is `0x4a4bf0`, which stores its argument there
and clears `+0xd1` (`0x4a4c74–0x4a4c7e`). A caller at `0x4c1220` looks up
the name `THE_PRESENT` at `0x790618` in the replay object's `+0x98` list
and, if found,
passes the result to that writer (`0x4c1236–0x4c1260`,
`0x578fd0–0x57901b`). The frame routine calls `0x4c1210`, which dispatches
to the update at `0x4c10b0` when the screen pointer is nonzero
(`0x581247`, `0x4c1210–0x4c121f`). That update checks the pointer and
other state and timing conditions before calling the restore routine
(`0x4c10e3–0x4c1166`). This identifies a path from a named list entry to
the restore; it does not establish that the screen is active or the entry's
serialized contents in a particular history.
The same screen update can create a `THE_PRESENT` entry first: when its
byte `+0xd0` is set, it calls `0x57c080` with that name and clears the byte
only if the call returns nonzero (`0x4c10b4–0x4c10dd`). The creator returns
zero immediately when replay object `+0x78` is negative; otherwise it
serializes a list entry through `0x57bfe0` (`0x57c080–0x57c120`). Thus
the lookup can refer to an entry created by the screen, subject to creation
and list lifetime; the name alone does not establish that it does.
