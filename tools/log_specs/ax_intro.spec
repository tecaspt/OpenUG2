# ax_intro.spec - the retail career start sequence, end to end from the menu, with player keys only
# (task AX).   python3 -I tools/log_assert.py tools/log_specs/ax_intro.spec <out>/career-intro.log
# What the sequence must say, in order: a new Stage-0 career is created; the story movie is named and
# not played (VP6 is a later milestone); the scripted drive launches as the race and car the data names
# (STAGE_0_CIRCUIT_0, event 4011, the 350Z from the DDAY_PLAYER_CAR preset row); that drive is played -
# a result line proves the race actually ran and finished, not just launched; and its Continue places
# the career at the airport in the 350Z, with the position printed as numbers, because the airport spot
# is derived from the zone grid rather than read from data (see docs/parity/M6-CAREER.md).
# No forced car lot may appear: the prologue hands the player a car, so nothing has to be bought.
capture STAGE /career: new stage (\d+) bank/
equal STAGE 0
capture MOVIE /career: intro movie ([A-Za-z0-9_]+) \(not played\)/
equal MOVIE Scene01
capture PRO /career: prologue ([A-Z0-9_]+) \(event ([0-9]+), (STREAM[A-Z0-9]+), car ([A-Z0-9]+)\)/
equal PRO STAGE_0_CIRCUIT_0
expect /career: prologue STAGE_0_CIRCUIT_0 \(event 4011, STREAM[A-Z0-9]+, car 350Z\)/
expect /race: result|results: /
expect /career: prologue done, car 350Z, airport spawn \(-?[\d.]+ -?[\d.]+\), stage 0/
expect /career: placed at \(-?[\d.]+ -?[\d.]+ -?[\d.]+\) heading -?[\d.]+/
order /career: new stage/ /career: intro movie/ /career: prologue / /career: prologue done/
order /career: prologue done/ /career: placed at/
expect 4 /script: wrote ax-/
forbid /career: lot [1-9][0-9]* cars:/
forbid /career: prologue skipped/
forbid /Segmentation|ASan|AddressSanitizer|LeakSanitizer|ERROR: /
