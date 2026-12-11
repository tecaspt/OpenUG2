# Car-list region filter

The decrypted US PC v1.2 capture (`reports/parity/retail-emu/run-d1/dump_205s.bin`
in the rig reports) shows the filter at `0x5022C0`. It reads the build region
through `0x570A30`, which returns the value at `0x864F24`. The rig recorded 0
before the region probe changed it. The byte at `0x838464` bypasses the retail
check when set.

| Build region | Table address | Excluded type IDs and data names |
| --- | --- | --- |
| 0 (US) | `0x7F7C48` | 7 `CORSA`, 6 `PEUGOT106` |
| Nonzero | `0x7F7C50` | 5 `CIVIC`, 18 `RSX` |

The capture has two direct calls to `0x5022C0`. The career lot builder at
`0x4DF9C0` calls it at `0x4DFA83`. Quick Race car select calls it at
`0x4E2374`. The immediate at `0x529D48` uses `0x7F7C48` as the exclusive
end of a scan starting at `0x7F7C28`. It reads the preceding table.

OpenUG2 shares the name-based predicate between career lot eligibility
(including purchase validation) and Quick Race car select. The installed-car
catalogue supplies the candidates to both screens.

The data-root heuristic gives `LANGUAGES/agree.usa` priority because the US rig
also has European and Asian language packs. In its absence, Dutch, Danish,
Japanese, Korean, Chinese or Thailand language packs (`.bin` or `.bin.bacc`)
select the non-US table. Roots without these markers default to US. The build
region used here is independent of the career save's unlock column.

## Career data check

The first career container in retail `GLOBAL/GLOBALB.BUN` has a 288-byte
`0x34A1F` unlock table (header at file offset `0x762A10` in the US data).
Each row stores the car hash, column A race hash and column B race hash
as little-endian u32 values. Two rows have a zero race.

| Car | Car hash | Column A | Column B |
| --- | --- | --- | --- |
| MIATA | `0x03455D6B` | `0` | `0x1185EF07` (S2_URL_2) |
| RSX | `0x0000DB7C` | `0x5E802BCD` (S3_URL_7) | `0` |

The full US data directory supplies both cars. Both columns qualify under
the installed-car rule and the tie selects A. The six-starter B expectation
requires the non-US fixture catalogue. Excluding RSX makes A incomplete,
and excluding CIVIC removes it from the starters. MIATA is locked by
S2_URL_2 in B. The check applies each retail filter to an explicit fixture
catalogue and verifies both starter lists.
