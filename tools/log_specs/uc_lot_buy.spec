expect 1 /career: continue stage 5 bank 200000 /
order /career: shop zone UC_CAR_LOT/ /career: asking to enter UC_CAR_LOT/ /career: shop question answered Yes/ /career: shop drive-in start/ /career: shop entry finished, door open 0\.850/ /fem: screen CAREER_LOT/
expect 2 /career: shop scene car on its path/
forbid /career: shop scene car off its path/
forbid /career: could not restore/
expect 1 /career: shop drive-out finished/
expect 1 /career: bought /
expect 1 /career: bought CIVIC for \$35000 at UC_CAR_LOT, bank 165000 stage 5/
expect 2 /car switched in process: CIVIC /
order /fem: screen CAREER_LOT/ /car switched in process: 240SX / /script: wrote tooSoon\.png/ /car switched in process: CIVIC / /script: wrote ready\.png/ /script: wrote buyNow\.png/ /career: bought CIVIC / /career: purchase drive-out start/ /career: shop drive-out finished/ /script: wrote free\.png/
within /career: bought CIVIC / /car switched in process: CIVIC / 12
within /career: shop drive-out finished/ /SCRIPT .*screen=NONE .*car=CIVIC / 12
