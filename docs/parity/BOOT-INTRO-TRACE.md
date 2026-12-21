# Boot and intro: partial static trace

PC executable `speed2.nocd12.exe`; addresses below are virtual addresses. This is
static evidence, not a capture of the actual first-run sequence.

The pointer arrays at `0x7f65e8` and `0x7f6620` list, in order,
`DiscErrorPC.fng`, `MC_Bootup.fng`, `LS_BlankMovie.fng`, `LS_EAlogo.fng`,
`LS_THXMovie.fng`, `LS_PSAMovie.fng`, `UG_LS_IntroFMV.fng`,
`UG_LS_Splash.fng`, `MC_Background.fng`, `UI_Main.fng`, with empty entries
interspersed. The arrays differ by an empty entry; their selection and all
conditional omissions still need tracing. The advance routine at `0x4c4f50`
walks a list and conditionally skips `MC_Background.fng`; the table alone does
not prove that every screen is displayed on every startup.

The movie package constructors identify `ealogo` (`0x4a895a`), `THX_logo`
(`0x4a8cea`), `PSA` (`0x4a8b73`), and `FMVOpening` (`0x4a888a`). The local
data root supplies `ealogo_en.vp6`, `THX_logo.vp6`, `PSA_en.vp6`,
`FMVOpening.vp6`, `blank.vp6`, and `Scene01_en.vp6`, among other reels.
These are references to external game data, not bundled assets. Locale suffix
selection and missing-file handling are not established by the table.

The splash constructor records a clock at `0x4a9225`; its update handler
compares elapsed time with 30.0 at `0x4c55f8`–`0x4c5629` and requests
`UG_LS_IntroFMV.fng` when the threshold is exceeded. A separate path at
`0x4c5635`–`0x4c5689` enables two objects after 0x3e80 clock ticks, but its
starting message and presentation must be resolved before interpreting this as
a fixed delay. Input messages at `0x4c5580`–`0x4c55cc` advance only when the
`0x836495` flag is set. Movie completion and skip message meanings, and whether
the clock can be reset by input, remain to be established.

`LS_LangSelect.fng` has a registered constructor at `0x4f48a0` (registration
at `0x7f8c1c`), but its entry condition and ordering relative to profile and
boot screens have not been traced. Autosave notice behavior, profile decisions,
the retail trigger for `Scene01`, list selection and omissions, movie completion
and skip messages, splash input and clock reset, and the career transition remain
unresolved. Visual presentation and timing need a matched retail capture.

The port now plays the four identified movie references in table order on a
normal front-end startup. It displays the authored splash when available and,
after strictly more than 30 seconds, requests the opening movie once before
continuing to Main. Missing movies are skipped; a missing splash preserves the
previous Main transition. Other table entries are recorded but are not presented
without traced conditions. The English suffixes and the fallback to Main are
port choices, not established retail behavior. Scripted launches and the
explicit `--boot-movie` path retain their previous behavior.
