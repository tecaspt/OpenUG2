# s6c_career.spec - the first career run from the menu: a new save is created, the retail opening
# sequence starts, and the player is placed in the world, in that order.
#   python3 -I tools/log_assert.py tools/log_specs/s6c_career.spec <gate>/s6c.log
# gate.sh grepped '^career: (new|placed)' and printed the first three lines. A save that is placed
# but never created (or the reverse) is the bug the order rule catches.
#
# Task AX changed what "new career" does on purpose, so the spec moved with it: the retail sequence
# is movie -> scripted drive in a preset car -> the player loose at the airport, so the run now
# logs the movie hook and the prologue launch before it places the car, and the forced car lot is
# gone (the prologue leaves the player owning the 350Z, so nothing has to be bought to drive). The
# edit is exactly that swap - the lot rule becomes the prologue rules - and nothing else moved.
# The order is the one the game actually prints: the movie hook and the drive are logged from inside
# the career host while it starts, and the new-stage summary follows them (verified on a real run).
capture STAGE /career: new stage (\d+) bank/
equal STAGE 0
expect /career: intro movie [A-Za-z0-9_]+ \(not played\)/
expect /career: prologue [A-Z0-9_]+ \(event [0-9]+, STREAM[A-Z0-9]+, car [A-Z0-9]+\)/
expect /career: placed at \(-?[\d.]+ -?[\d.]+ -?[\d.]+\) heading -?[\d.]+/
order /career: intro movie/ /career: prologue / /career: new stage/ /career: placed at/
forbid /career: lot [1-9][0-9]* cars:/
forbid /[Ss]egmentation fault/
