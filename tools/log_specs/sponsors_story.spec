# Full empty-profile story loop, contract selection and signing credit.
capture START /career: new stage (\d+) bank/
equal START 0
# Task AX replaced the forced car-lot opening with the retail prologue, so this run no longer buys its
# first car: the scripted drive hands over the 350Z and bank stays 0, so 'career: bought' cannot appear.
# 'career: prologue done' is the same step now - a car to drive - and the manual lot purchase stays
# covered by s7m and s7s. Signing is what this step owns, and the stage-1 purse arithmetic below pins it.
expect 1 /career: prologue done, car [A-Z0-9]+, spawn [A-Za-z0-9_]+ \(-?[\d.]+ -?[\d.]+\), stage 0/
expect 1 /career: stage 0 -> 1/
expect 5 /career: STAGE_1_\S+ place 1 \+250 cash \+100 rep/
expect 1 /career: sponsor offer stage 2 bank 1250/
expect 1 /career: sponsor STREETGLOW signing 1275 bank 2525 stage 2/
order /career: new stage/ /career: prologue done/ /career: stage 0 -> 1/ /stage complete/ /career: sponsor offer/ /career: sponsor STREETGLOW signing/
forbid /[Ss]egmentation fault|AddressSanitizer|LeakSanitizer|Assertion/
