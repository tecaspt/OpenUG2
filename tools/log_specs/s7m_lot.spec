# s7m_lot.spec - buying a car by hand, with no --career-dev help: the lot opens, one screenshot
# proves the confirm prompt is up, and the purchase is made.
#   python3 -I tools/log_assert.py tools/log_specs/s7m_lot.spec <gate>/s7m.log
# gate.sh grepped '^career: (lot |bought)'. The purchase alone would also be printed by career-dev,
# so the shot taken between the lot and the bought line is what pins this run to the manual path.
#
# BROKEN BY TASK AX, AND WHAT A FIX HAS TO SURVIVE - read before touching this.
# The rules below are still what retail does, and they still hold after the new-career opening: at the
# post-prologue hand-over cr_lot_list returns 6 cars and all six Stage-0 starters cost $0, so a manual
# purchase succeeds at bank 0. What no longer reaches them is the step's key choreography. A new career
# now runs the retail opening first, so at frame 100 (this step's first lot key) the car is staging for
# STAGE_0_CIRCUIT_0 - a real run logs 'race armed: event 4011 ... 2 lap(s)' and then nothing the lot
# could answer (measured, see TASK-AX-LOG). It used to get its lot visit free: the forced first
# purchase placed the player on the CC_CAR_LOT_1 marker and set at_shop. After the hand-over the player
# is at CIRCUIT_0 (353.0, -485.0) - 1142 m from that marker, the objective is CRIB_1 rather than the
# lot, and at_shop is -1 - so no replay of the old keys can open a shop without ~1.1 km of steered
# driving. Do not "fix" this by relaxing the count or the buy, or by pointing the step at --career-dev
# (that flag is the auto-buy this step exists to exclude). Either park a new career at a lot through a
# documented flag, or give the step a scripted route; both are gate-design calls outside task AX's
# ownership, so it is reported rather than guessed at.
capture LOT /career: lot (\d+) cars:/
equal LOT 6
expect 1 /career: bought [A-Z][A-Z0-9]+/
expect 1 /script: wrote s7m_confirm\.png/
order /career: new stage/ /career: lot {LOT} cars:/ /script: wrote s7m_confirm\.png/ /career: bought/
forbid /[Ss]egmentation fault/

# Why 'bought <CAR>' and not 'bought <CAR> for $0 at <SHOP>': the purchase line is written to stdout
# in pieces and the frontend's 'fem: screen ...' logging can land between them, splitting the line in
# two (seen on a real run: 'career: bought PEUGOT106 fem: screen LOADING' with 'for $0 at
# CC_CAR_LOT_1...' on the following line). What the game has logged as one unbroken line is 'career:
# bought <CAR>', so that is what is asserted. The split itself is a game bug, not a gate one - see
# TASK-U-LOG - and is left visible in the log rather than papered over.
