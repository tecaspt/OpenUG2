# s7_carlot.spec - the M6 car-lot gate: stage 0, a full lot, a purchase, the crib, stage 0 -> 1.
# What tonight's s7 run had to prove, said as rules instead of a hand grep:
#   python3 -I tools/log_assert.py tools/log_specs/s7_carlot.spec <gate>/s7.log
capture STAGE /career: new stage (\d+) bank/
equal STAGE 0
# Task AX moved the first rules on purpose. A new career no longer opens the lot and buys its
# first car: the retail opening runs first, and its scripted drive has to end before anything else can
# (the log shows the movie hook, the drive and the hand-over, bank still 0 because the drive was ended
# rather than won). Under the review's correction the opening car is *lent* rather than given, so the lot
# still has to be bought in - and because this step ends the drive on the developer's word, which pays no
# purse, the host opens that must-buy lot at the hand-over (ch->lot_pending). 'lot 6 cars:' still lands
# after this step's 175-frame screenshot window. What this step owns, and checks, is the whole tail: the
# instruction, the purchase, the crib, and stage 0 -> 1. The manual route is s7m, the shop ask is s7s.
expect /career: intro movie [A-Za-z0-9_]+ \(not played\)/
expect /career: prologue done, car [A-Z0-9]+ \(lent\), spawn [A-Za-z0-9_ ]+ \(-?[\d.]+ -?[\d.]+ head -?[\d.]+\), CC_CAR_LOT_1 next, stage 0/
# The retail instruction that follows the hand-over, and the must-buy lot that the developer's short close of
# the drive leaves the host owing (ch->lot_pending) - a player who raced the drive earns a purse instead and
# drives to the lot. The purchase is what makes the crib step below reachable again.
expect /career: first message after the hand-over: CC_CAR_LOT_1/
expect /career-dev: buy first lot car/
expect /career: bought \S+ for/
order /career: prologue done/ /career: intro message opened SMS_INSTRUCTION/ /career: bought/ /career-dev: crib/
order /career: prologue done/ /career: first message after the hand-over/ /career: bought/
expect /career: stage {STAGE} ->/
order /career: new stage/ /career: prologue done/ /career-dev: crib/
order /career-dev: crib/ /career: stage (\d+) -> (\d+)/
# Exactly one crib promotion (stage 0 -> 1). The bare "stage complete" word also ends a race-result line once the
# run has got far enough to win a stage-1 event inside the 5600-frame window, so it is anchored on the promotion line.
expect 1 /career: stage [0-9]+ -> [0-9]+ at [A-Z0-9_]+, .*stage complete/
# The promotion line carries the crib it happened at and the purse it paid, so the pairing is checkable here
# rather than by a hand grep: STAGE is the stage left, so the line must name stage {STAGE} -> {STAGE}+1 at a crib.
expect /career: stage {STAGE} -> [0-9]+ at [A-Z0-9_]+, \+[0-9]+ cash \+[0-9]+ rep, stage complete/
within /career: stage (\d+) -> (\d+)/ /stage complete/ 500
# The brief's crash set was Segmentation|ASan|abort; a sanitizer's own banner is
# "ERROR: AddressSanitizer:" / "SUMMARY: AddressSanitizer:" / "ERROR: LeakSanitizer:", which a bare
# "ASan" never matches, so all three spellings are forbidden here. None of them is in any gate log.
forbid /Segmentation|ASan|AddressSanitizer|LeakSanitizer|abort/
