# s7m_lot.spec - buying a car by hand, with no --career-dev help: the lot opens, one screenshot
# proves the confirm prompt is up, and the purchase is made.
#   python3 -I tools/log_assert.py tools/log_specs/s7m_lot.spec <gate>/s7m.log
# gate.sh grepped '^career: (lot |bought)'. The purchase alone would also be printed by career-dev,
# so the capture of the question precedes the purchase in the manual sequence.
#
# Task AX put the retail opening in front of this step, and the review made the opening car a loan, so the run
# now reads: movie hook, scripted drive, hand-over in the airport car park, then the must-buy lot that leaving
# the drive leaves the host owing. One documented flag carries the one obstacle a key script cannot drive
# around: --career-place-shop CC_CAR_LOT_1 (the car park is a measured 2976 m from the lot marker). It moves
# the car and nothing else - the drive is closed with the race pause and player keys (Escape, two Rights,
# Return, Left, Return), the lot screen, the confirm shot and the purchase are still player keys, so relaxing
# the count or the buy is still not the fix, and pointing the step at --career-dev is still out (that flag is
# the auto-buy this step exists to exclude).
capture LOT /career: lot (\d+) cars:/
equal LOT 6
expect 1 /career: bought \S+ for/
expect 1 /script: wrote s7m_confirm\.png/
# The order anchor is 'new stage 0', not 'new stage': the promotion line 'career: stage 0 -> 1' also
# contains 'stage' and would match first on an 'earliest occurrence' read. This step quits before any
# promotion, but anchoring the stage number costs nothing and cannot be stolen by a later line.
order /career: new stage 0/ /career: prologue done/ /career: lot {LOT} cars:/ /script: wrote s7m_confirm\.png/ /career: bought/
order /career: prologue done/ /career: intro message opened SMS_INSTRUCTION/ /career: bought/
order /career: prologue done/ /career: first message after the hand-over/ /career: bought/
forbid /[Ss]egmentation fault/

# Why 'bought <CAR>' and not 'bought <CAR> for $0 at <SHOP>': the purchase line is written to stdout
# in pieces and the frontend's 'fem: screen ...' logging can land between them, splitting the line in
# two (seen on a real run: 'career: bought PEUGOT106 fem: screen LOADING' with 'for $0 at
# CC_CAR_LOT_1...' on the following line). What the game has logged as one unbroken line is 'career:
# bought <CAR>', so that is what is asserted. The split itself is a game bug, not a gate one - see
# TASK-U-LOG - and is left visible in the log rather than papered over.
