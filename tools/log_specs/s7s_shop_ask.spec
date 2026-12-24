# s7s_shop_ask.spec - the shop-ask gate: the retail "enter the car lot?" question, asked by the game
# and answered Yes by the player, opens the lot with the player's own car on its list.
#   python3 -I tools/log_assert.py tools/log_specs/s7s_shop_ask.spec <gate>/s7s_shop_ask.log
# No --career-dev runs this step, so 'asking to enter' can only come from the player's Enter Race
# (s7 automates the lot and s7m never drives to a shop, so neither prints it). The order is the
# whole point: the purchase closes the must-buy visit, the zone line proves the bought car stands in
# the lot's own zone, the question comes after the zone, the Yes after the question, and the starred
# lot the Yes reopens carries the owned car.
#
# Task AX put the retail opening in front of this step, and the review made the opening car a loan. The run
# now reads: movie hook, scripted drive, the player's own race-pause keys leaving it ("Return to Explore
# Mode"), hand-over in the airport car park with the loaned 350Z, then the lot: the must-buy lot the hand-over
# leaves open is bought through with the player's Returns (gate11's proven cadence), and --career-place-raw
# --career-place-raw-rearm places the bought car at the lot zone's centre so the same zone can ask its retail
# question a second time - the round trip a retail player completes by driving back themselves, the one
# stretch (~3 km of nav route) no headless key script can steer (see the matching note on s7m_lot.spec and
# TASK-AX-LOG for the measurements). The ask, the dialog and the Yes are still the step's own keys.
# The first lot list of the run belongs to the must-buy lot that opens BEFORE the ask (it counts the
# cars, 'lot 6 cars:'); the rules below pin the lot the ANSWER reopens - the list with the player's
# owned car starred ('*' suffix) - which is what the retail question is for.
#
# The zone line repeats every frame the car sits in a shop zone, so 'exactly 1' is not its grammar (an
# older probe with a slower reload logged 71 of them); 'asking' and 'answered' print once per press and
# keep their exact counts.
capture ZONE /career: shop zone (CC_CAR_LOT_1)/
expect /career: shop zone {ZONE}/
expect 1 /career: asking to enter {ZONE}/
expect 1 /career: shop question answered Yes/
forbid /career: shop question answered No/
order /career: new stage 0/ /career: prologue done/ /career: bought/ /career: shop zone {ZONE}/ /career: asking to enter {ZONE}/ /career: shop question answered Yes/
expect 1 /career: prologue done/
expect 1 /career: lot [A-Z0-9]+ \S+.*\*/
order /career: shop question answered Yes/ /career: lot [A-Z0-9]+ \S+.*\*/
within /career: asking to enter/ /career: shop question answered/ 60
# The car must be drawn where the scene puts it (build 31 drew it elsewhere).
expect 2 /career: shop scene car on its path/
forbid /career: shop scene car off its path/
forbid /Segmentation|ASan|AddressSanitizer|LeakSanitizer|abort/
