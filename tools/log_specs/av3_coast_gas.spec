# av3_coast_gas.spec - a throttle held across the finish must not accelerate a finished car (TASK-AV 3).
#   python3 -I tools/log_assert.py tools/log_specs/av3_coast_gas.spec <out>/av3_coast_gas.log
#
# The run is a scripted career race (--career-dev 1) driven with `hold=kb:throttle` from frame 240 and
# no release near the finish, so the press outlives it; the automation then force-finishes the race
# about 120 frames after the green flag. --race-control-probe prints one line per finished tick:
#   RCP <race_state> tick=<n> pos=<x>,<y> speed=<km/h> heading=<rad>
# which is what the rules below read. The shape of the trace lives here; whether the speed column
# actually behaves is tools/av3_coast_check.py, which can compare one capture with another (a log spec
# cannot), and reports through the av3_coast_trace step.
#
# --career-dev engages several races in one run, so the career markers are matched with >=1; the trace
# rules are per race cycle inside the checker.
expect >=1 /career-dev: engage at zone of/
expect >=1 /career-dev: finish in place 1/
expect >=1 /race: player finished, control -> coast/
order /career-dev: engage/ /race: player finished, control -> coast/
# The race was really driven before the finish: a racing frame that also has speed means the held
# throttle reached the car, so the post-finish rules are reading a live pedal rather than a coasting
# car that was never accelerated. (The Script trailer reports the racing state in rs and the armed
# race in ract; ev is 0 because career races are engaged through the career list, not --event.)
expect >=1 /SCRIPT f=[0-9]+ screen=NONE rs=1 ract=1 .* spd=[1-9]/
# There is a stretch of finished ticks for the checker to speak about, and the probe reports the car
# as finished on every one of them - a tick still marked racing after the coast line names the
# release that never happened.
expect >=20 /RCP 2 tick=/
forbid /RCP 1 tick=/
# A held brake or handbrake would also hold the car down, and the fixture would then prove nothing:
# the script presses the throttle and nothing else.
forbid /held=0x[^0][0-9a-f]* /
forbid /Segmentation|ASan|AddressSanitizer|LeakSanitizer|abort/
