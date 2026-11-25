# s7m_lot.spec - buying a car by hand, with no --career-dev help: the lot opens, one screenshot
# proves the confirm prompt is up, and the purchase is made.
#   python3 -I tools/log_assert.py tools/log_specs/s7m_lot.spec <gate>/s7m.log
# gate.sh grepped '^career: (lot |bought)'. The purchase alone would also be printed by career-dev,
# so the shot taken between the lot and the bought line is what pins this run to the manual path.
#
# Task AX put the retail opening in front of this step, and the review made the opening car a loan, so the run
# now reads: movie hook, scripted drive, hand-over in the airport car park, then the must-buy lot that the
# developer's short close of that drive leaves the host owing. Two documented flags carry the two obstacles a
# key script cannot drive around - --career-end-drive (a two-lap circuit with no steering to script) and
# --career-place-shop CC_CAR_LOT_1 (the car park is a measured 2976 m from the lot marker). Neither buys,
# enters or answers anything: the lot screen, the confirm shot and the purchase below are still player keys, so
# relaxing the count or the buy is still not the fix, and pointing the step at --career-dev is still out (that
# flag is the auto-buy this step exists to exclude).
capture LOT /career: lot (\d+) cars:/
equal LOT 6
expect 1 /career: bought [A-Z][A-Z0-9]+/
expect 1 /script: wrote s7m_confirm\.png/
order /career: new stage/ /career: prologue done/ /career: lot {LOT} cars:/ /script: wrote s7m_confirm\.png/ /career: bought/
forbid /[Ss]egmentation fault/

# Why 'bought <CAR>' and not 'bought <CAR> for $0 at <SHOP>': the purchase line is written to stdout
# in pieces and the frontend's 'fem: screen ...' logging can land between them, splitting the line in
# two (seen on a real run: 'career: bought PEUGOT106 fem: screen LOADING' with 'for $0 at
# CC_CAR_LOT_1...' on the following line). What the game has logged as one unbroken line is 'career:
# bought <CAR>', so that is what is asserted. The split itself is a game bug, not a gate one - see
# TASK-U-LOG - and is left visible in the log rather than papered over.
