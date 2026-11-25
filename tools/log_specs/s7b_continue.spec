# s7b_continue.spec - the save survives a restart: the career is continued, not recreated, and the
# car the previous run ended with is the one the player is placed in.
#   python3 -I tools/log_assert.py tools/log_specs/s7b_continue.spec <gate>/s7b.log
# 'continue' with a stage number is the whole point: a run that silently started a new game would
# print 'new stage 0' and still drive fine, so a new game is forbidden here rather than merely absent.
#
# Task AX changed one word of this on purpose. The previous run (s7) no longer buys a 240SX: the retail
# opening hands over the 350Z, and with a car already owned nothing is bought - so the car that save
# carries is now 350Z (measured against that save: it continues at stage 2, bank 1250, car 350Z). Same
# rule, naming the car the flow actually produces.
capture STAGE /career: continue stage (\d+) bank/
range STAGE 1 99
expect 1 /car switched in process: 350Z/
order /career: continue stage/ /career: placed at/ /car switched in process: 350Z/
forbid /career: new stage/
forbid /[Ss]egmentation fault/
