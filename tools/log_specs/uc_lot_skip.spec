expect 1 /career: continue stage 5 bank 200000 /
order /career: shop zone UC_CAR_LOT/ /career: shop question answered Yes/ /career: shop drive-in start/ /script: wrote early\.png/ /script: wrote eligible\.png/ /career: shop entry skipped at tick / /career: shop entry finished, door open 0\.850/ /fem: screen CAREER_LOT/
expect 1 /career: shop entry skipped at tick (3[1-9]|[4-9][0-9]|1[0-9][0-9]|2[0-7][0-9]) to 280/
expect 1 /career: shop exit skipped at tick (3[1-9]|[4-9][0-9]|1[0-9][0-9]|2[0-3][0-9]) to 240/
expect 2 /career: shop scene car on its path/
forbid /career: shop scene car off its path/
forbid /career: could not restore/
forbid /career: bought /
expect 2 /car switched in process: GOLF /
order /fem: screen CAREER_LOT/ /car switched in process: 240SX / /car switched in process: CIVIC / /career: back to free roam/ /career: shop drive-out start/
within /career: back to free roam/ /car switched in process: GOLF / 2
order /career: shop drive-out start/ /script: wrote leaving\.png/ /script: wrote eligibleExit\.png/ /career: shop exit skipped at tick / /career: shop drive-out finished/ /script: wrote road\.png/
within /career: shop drive-out finished/ /SCRIPT .*screen=NONE .*car=GOLF / 12
