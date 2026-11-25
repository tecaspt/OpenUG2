# s7_carlot.spec - the M6 car-lot gate: stage 0, a full lot, a purchase, the crib, stage 0 -> 1.
# What tonight's s7 run had to prove, said as rules instead of a hand grep:
#   python3 -I tools/log_assert.py tools/log_specs/s7_carlot.spec <gate>/s7.log
capture STAGE /career: new stage (\d+) bank/
equal STAGE 0
# Task AX moved the first two rules on purpose. A new career no longer opens the lot and buys its
# first car: the retail opening runs first, and the prologue hands the player the 350Z (the log shows
# the movie hook, the scripted drive and the hand-over, and bank stays 0 because the drive was ended
# rather than won). So the lot never has to be bought from, and 'lot 6 cars:' / 'bought ...' cannot
# appear. What this step still owns - and still checks - is that a Stage-0 career reaches the crib and
# completes its stage; the lot itself is covered by s7m (manual purchase) and s7s (the shop ask).
expect /career: intro movie [A-Za-z0-9_]+ \(not played\)/
expect /career: prologue done, car [A-Z0-9]+, spawn [A-Za-z0-9_]+ \(-?[\d.]+ -?[\d.]+\), stage 0/
expect /career: stage {STAGE} ->/
order /career: new stage/ /career: prologue done/ /career-dev: crib/
order /career-dev: crib/ /career: stage (\d+) -> (\d+)/
expect 1 /stage complete/
within /career: stage (\d+) -> (\d+)/ /stage complete/ 500
# The brief's crash set was Segmentation|ASan|abort; a sanitizer's own banner is
# "ERROR: AddressSanitizer:" / "SUMMARY: AddressSanitizer:" / "ERROR: LeakSanitizer:", which a bare
# "ASan" never matches, so all three spellings are forbidden here. None of them is in any gate log.
forbid /Segmentation|ASan|AddressSanitizer|LeakSanitizer|abort/
