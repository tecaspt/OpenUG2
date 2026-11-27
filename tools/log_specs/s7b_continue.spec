# s7b_continue.spec - the save survives a restart: the career is continued, not recreated, and the
# car the previous run ended with is the one the player is placed in.
#   python3 -I tools/log_assert.py tools/log_specs/s7b_continue.spec <gate>/s7b.log
# 'continue' with a stage number is the whole point: a run that silently started a new game would
# print 'new stage 0' and still drive fine, so a new game is forbidden here rather than merely absent.
#
# Task AX is why this rule names a car at all. The retail opening *lends* the prologue car, so a career that
# finished the prologue still had nothing to keep and had to buy a starter at the lot; the s7 save this step
# resumes therefore carries a purchased starter, not the loaned 350Z. `cd_lot_preset` (column B of the Stage-0
# car-lot row, from the data: 240SX / E36 / GOLF / MIATA / MR2 / RX7 / SUNB, in that order) is the engine's own
# pick-list order, so `240SX` is the one the auto-buy in s7 takes - the same name s7_carlot.spec checks, from
# the same table, rather than a string copied from a log. Measured state of that save before and after the
# change: stage 2, bank 1250. The name itself is re-confirmed by this run.
capture STAGE /career: continue stage (\d+) bank/
range STAGE 1 99
expect 1 /car switched in process: 240SX/
order /career: continue stage/ /career: placed at/ /car switched in process: 240SX/
forbid /career: new stage/
forbid /[Ss]egmentation fault/
