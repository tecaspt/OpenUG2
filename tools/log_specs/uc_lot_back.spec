expect 1 /career: continue stage 5 bank 200000 /
order /career: shop zone UC_CAR_LOT/ /career: asking to enter UC_CAR_LOT/ /career: shop question answered Yes/ /career: shop drive-in start/ /career: shop entry finished, door open 0\.850/ /fem: screen CAREER_LOT/
expect 2 /career: shop scene car on its path/
forbid /career: shop scene car off its path/
forbid /career: could not restore/
expect 1 /career: shop drive-out finished/
forbid /career: bought /
expect 2 /car switched in process: GOLF /
order /fem: screen CAREER_LOT/ /car switched in process: 240SX / /car switched in process: CIVIC / /career: back to free roam/ /career: shop drive-out start/ /career: shop drive-out finished/ /script: wrote roam\.png/
within /career: back to free roam/ /car switched in process: GOLF / 12
within /career: shop drive-out finished/ /SCRIPT .*screen=NONE .*car=GOLF / 12
