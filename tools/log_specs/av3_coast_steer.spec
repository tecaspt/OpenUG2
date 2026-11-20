# av3_coast_steer.spec - a wheel held across the finish must not steer a finished car (TASK-AV 3).
#   python3 -I tools/log_assert.py tools/log_specs/av3_coast_steer.spec <out>/av3_coast_steer.log
#
# The run is a scripted career race (--career-dev 1) driven with `hold=kb:steer_left` from frame 240
# and no release near the finish, and no throttle: the trace then isolates the steering path.
# --race-control-probe prints one line per finished tick:
#   RCP <race_state> tick=<n> pos=<x>,<y> speed=<km/h> heading=<rad>
# Whether the heading column actually stays put is tools/av3_coast_check.py, which compares captures
# across ticks (a log spec cannot) and reports per race cycle through the av3_coast_trace step. The
# rules here pin the shape of the trace and the honesty of the fixture.
#
# --career-dev engages several races in one run, so the career markers are matched with >=1.
expect >=1 /career-dev: engage at zone of/
expect >=1 /career-dev: finish in place 1/
expect >=1 /race: player finished, control -> coast/
order /career-dev: engage/ /race: player finished, control -> coast/
expect >=20 /RCP 2 tick=/
# Post-finish the reported race_state is 2 on every probe line; a tick still reporting the car as
# racing after the coast line names the release that never happened.
forbid /RCP 1 tick=/
# No throttle in this fixture: a racing frame that is also accelerating would mix the two inputs, and
# the steering rule would be reading the wrong pedal.
forbid /SCRIPT f=[0-9]+ screen=NONE rs=1 ract=1 .* spd=[1-9]/
forbid /Segmentation|ASan|AddressSanitizer|LeakSanitizer|abort/
