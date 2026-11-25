# s6c_career.spec - the first career run from the menu: the retail opening sequence starts.
#   python3 -I tools/log_assert.py tools/log_specs/s6c_career.spec <gate>/s6c.log
# gate.sh grepped '^career: (new|placed)' and printed the first three lines. A save that is created but
# never gets its opening (or the reverse) is the bug the order rule catches.
#
# Task AX changed what "new career" does on purpose, so the spec moved with it: the retail sequence is
# movie -> scripted drive in a preset car -> the player loose at the airport. The lot rule is gone (the
# prologue leaves the player owning the 350Z, so nothing has to be bought to drive) and the movie and
# drive lines take its place.
# Two rules had to move, not just be reworded:
#  - 'career: placed at' used to land a few frames after 'new stage', because a new career was placed in
#    free roam immediately. It now waits for the drive to end, and this step runs 401 frames of a two-lap
#    circuit it has no steering for, so the rule is unreachable here. The step that does play the drive -
#    career-intro, which ends it through the race pause - asserts placement instead.
#  - the order is movie -> prologue -> new stage, which is what the game prints: the movie hook and the
#    drive line are logged from inside the career host while it starts, and the new-stage summary follows
#    them (checked against a real run, not reasoned out).
capture STAGE /career: new stage (\d+) bank/
equal STAGE 0
expect /career: intro movie [A-Za-z0-9_]+ \(not played\)/
expect /career: prologue [A-Z0-9_]+ \(event [0-9]+, STREAM[A-Z0-9]+, car [A-Z0-9]+\)/
order /career: intro movie/ /career: prologue / /career: new stage/
forbid /career: lot [1-9][0-9]* cars:/
forbid /[Ss]egmentation fault/
