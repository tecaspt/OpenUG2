# s7s_shop_ask.spec - the shop-ask gate: a brand-new career buys a car by hand, drives onto the
# lot, is asked the retail question, answers Yes, and the lot opens with an owned car on the list.
#   python3 -I tools/log_assert.py tools/log_specs/s7s_shop_ask.spec <gate>/s7s_shop_ask.log
# No --career-dev runs this step, so 'asking to enter' can only come from the player's Enter Race
# (s7 automates the lot and s7m never drives to a shop, so neither prints it). The order is the
# whole point: the question comes after the zone, the Yes after the question, and a lot carrying an
# owned car (the '*' suffix on a car name) only exists after the purchase.
#
# Task AX put the retail opening in front of this step, and the review made the opening car a loan. The run now
# reads: movie hook, scripted drive, hand-over in the airport car park, the must-buy lot that leaving the drive
# leaves the host owing (that is where the owned car on the '*' rule below comes from), then the free-roam drive
# onto the lot and the retail question. One documented flag carries what a key script cannot drive around -
# --career-place-shop CC_CAR_LOT_1, the car park being a measured 2976 m from the lot marker; the drive itself
# is closed with the race pause and player keys. The flag only moves the car, so 'asking to enter' can still
# only come from the player's own Enter Race and the Yes is still a keypress; the rules below are the same
# ones, only reachable again (see the matching note on s7m_lot.spec and TASK-AX-LOG for the measurements).
capture ZONE /career: shop zone (CC_CAR_LOT_1)/
expect 1 /career: shop zone {ZONE}/
expect 1 /career: asking to enter {ZONE}/
expect 1 /career: shop question answered Yes/
forbid /career: shop question answered No/
order /career: new stage 0/ /career: shop zone {ZONE}/ /career: asking to enter {ZONE}/ /career: shop question answered Yes/
expect 1 /career: bought /
expect 1 /career: lot [A-Z0-9]+ \S+.*\*/
order /career: shop question answered Yes/ /career: lot [A-Z0-9]+ \S+.*\*/
within /career: asking to enter/ /career: shop question answered/ 60
forbid /Segmentation|ASan|AddressSanitizer|LeakSanitizer|abort/
