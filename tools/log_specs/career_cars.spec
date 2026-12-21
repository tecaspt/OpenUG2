# Run tools/gates/career-cars.json with --out build/scratch/career-cars.
# The gate checks both game logs in order using this spec.
capture FIRST /career: bought ([A-Z0-9_]+) /
expect 2 /career: bought /
order /career: bought {FIRST} / /career: asking to enter / /career: bought (?!{FIRST} )/ /career: opened crib car select/ /career: active car {FIRST}/
expect /career: active car {FIRST}/
forbid /career: cannot save active car|Segmentation|AddressSanitizer/
