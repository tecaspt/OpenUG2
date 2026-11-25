# s7s_shop_ask.spec - the shop-ask gate: a brand-new career buys a car by hand, drives onto the
# lot, is asked the retail question, answers Yes, and the lot opens with an owned car on the list.
#   python3 -I tools/log_assert.py tools/log_specs/s7s_shop_ask.spec <gate>/s7s_shop_ask.log
# No --career-dev runs this step, so 'asking to enter' can only come from the player's Enter Race
# (s7 automates the lot and s7m never drives to a shop, so neither prints it). The order is the
# whole point: the question comes after the zone, the Yes after the question, and a lot carrying an
# owned car (the '*' suffix on a car name) only exists after the purchase.
#
# BROKEN BY TASK AX, AND WHAT A FIX HAS TO SURVIVE - read before touching this.
# The assertions still describe retail and still hold post-opening (a new career does own a car after
# the prologue, so the '*' rule is satisfiable); what no longer reaches them is the step's route to the
# lot. A new career now runs the retail opening before free roam, so the step's early keys fall inside
# the prologue drive, and after the hand-over the player is placed at CIRCUIT_0 (353.0, -485.0) - 1142 m
# from the CC_CAR_LOT_1 marker - with the objective set to CRIB_1, not the lot, and at_shop -1. Getting
# to the lot now needs ~1.1 km of steered driving, which this step never scripted because the forced
# first purchase used to hand it a parked car. Keep the rules; give the step either a documented flag
# that parks a new career at a shop, or a scripted route. Both are gate-design calls outside task AX's
# ownership (see the identical note on s7m_lot.spec and TASK-AX-LOG for the measurements).
capture ZONE /career: shop zone (CC_CAR_LOT_1)/
expect 1 /career: shop zone {ZONE}/
expect 1 /career: asking to enter {ZONE}/
expect 1 /career: shop question answered Yes/
forbid /career: shop question answered No/
order /career: new stage/ /career: shop zone {ZONE}/ /career: asking to enter {ZONE}/ /career: shop question answered Yes/
expect 1 /career: bought /
expect 1 /career: lot [A-Z0-9]+ \S+.*\*/
order /career: shop question answered Yes/ /career: lot [A-Z0-9]+ \S+.*\*/
within /career: asking to enter/ /career: shop question answered/ 60
forbid /Segmentation|ASan|AddressSanitizer|LeakSanitizer|abort/
