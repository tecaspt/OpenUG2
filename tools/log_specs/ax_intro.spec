# ax_intro.spec - the retail career start sequence, end to end from the menu, with player keys only
# (task AX).   python3 -I tools/log_assert.py tools/log_specs/ax_intro.spec <out>/career-intro.log
# What the sequence must say, in order: the story movie is named and not played (VP6 is a later
# milestone); the scripted drive launches as the race and car the data names (STAGE_0_CIRCUIT_0, event
# 4011, the 350Z from the DDAY_PLAYER_CAR preset row); the new Stage-0 career is created behind it; that
# drive is really played, not just launched - the pause line quotes the car's position mid-drive; and
# leaving it through the race pause hands the career the 350Z at the opening's own location, with the
# position printed as numbers ([data] the CIRCUIT_0 locator zone, see docs/parity/M6-CAREER.md).
# No forced car lot may appear: the prologue hands the player a car, so nothing has to be bought.
capture STAGE /career: new stage (\d+) bank/
equal STAGE 0
capture MOVIE /career: intro movie ([A-Za-z0-9_]+) \(not played\)/
equal MOVIE Scene01
capture PRO /career: prologue ([A-Z0-9_]+) \(event ([0-9]+), (STREAM[A-Z0-9]+), car ([A-Z0-9]+)\)/
equal PRO STAGE_0_CIRCUIT_0
expect /career: prologue STAGE_0_CIRCUIT_0 \(event 4011, STREAM[A-Z0-9]+, car 350Z\)/
expect /pause: opened at \(-?[\d.]+ -?[\d.]+ -?[\d.]+\)/
expect /pause: race left for explore mode \(STREAM[A-Z0-9]+\)/
# The hand-over names its place (the airport car park is three words, a derived fallback is two) and quotes the
# heading, so both are matched loosely here - career_host_check pins the pose itself to CR_INTRO_PARK_*.
expect /career: prologue done, car 350Z \(lent\), spawn [A-Za-z0-9_ ]+ \(-?[\d.]+ -?[\d.]+ head -?[\d.]+\), CC_CAR_LOT_1 next, stage 0/
expect /career: placed at \(-?[\d.]+ -?[\d.]+ -?[\d.]+\) heading -?[\d.]+/
# The retail order the review asked to see in the log: the loaned car is handed over, and only then does the
# first instruction say where to drive. This path is the pause-menu one, so no lot may be opened on it.
order /career: intro movie/ /career: prologue / /career: new stage/ /career: prologue done/
order /career: prologue done/ /career: placed at/
order /pause: opened at/ /pause: race left for explore mode/
expect 4 /script: wrote ax-/
forbid /career: lot [1-9][0-9]* cars:/
forbid /career: prologue skipped/
forbid /Segmentation|ASan|AddressSanitizer|LeakSanitizer|ERROR: /
