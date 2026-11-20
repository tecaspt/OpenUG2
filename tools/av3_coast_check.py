#!/usr/bin/env python3
r"""Read the post-finish RCP trace and say whether the finished car still answers the inputs.

  python3 -I tools/av3_coast_check.py LOG_FILE [LOG_FILE ...] [--json [OUT]]

tools/log_assert.py checks one line at a time; it cannot compare two captures of the same
column. This tool reads the `--race-control-probe` lines that the av3 runs emit
(`RCP <race_state> tick=<n> pos=<x>,<y> speed=<km/h> heading=<rad>`, one per finished tick) and
checks the two properties the coast contract is actually about, over the whole post-finish
stretch:

  speed never rises  - a held gas pedal must not accelerate a finished car. Each tick's speed is
                       compared with the previous tick's; the run fails on the first rise larger
                       than SPEED_TOL km/h (the suspension and drivetrain shake the reported speed
                       by well under 0.1 km/h between ticks; coasting drags it down by ~1).
  heading stays put  - a held steering input must not turn a finished car. Every post-finish
                       heading is compared with the first one; the run fails if any later tick
                       differs by more than HEADING_TOL rad (a held wheel at speed turns the car
                       by more than 1 rad per second, so a live steer path cannot hide inside it).

Both rules are vacuously true when the log has no RCP lines or only one, so the tool also asserts
there is a post-finish stretch to read at all: at least MIN_TICKS RCP lines, with the first
`race: player finished` line coming before them (the scripts hold gas/steer across that line, so
the same log is the evidence the input was still down). Several LOG_FILEs are read as one stream
in the order given, the way log_assert numbers them.

The log is cut into cycles at every `race: player finished` line, and each cycle is judged on its
own stretch of probe lines that follow it. That matters because a run may race more than once (the
career automation engages several races back to back): comparing the first cycle's heading with the
last one's measures the drive between races, not the wheel, and would report a drift of radians for
a car whose post-finish heading never moved. Each cycle is reported separately, and a cycle with too
few probe lines to judge is skipped rather than counted either way - the `probe lines` rule above
still requires at least one cycle with a trace to speak about.

Output is one line per rule, PASS or FAIL, then the evidence lines; exit 0 all passed, 1 a rule
failed, 2 usage or unreadable log. --json PATH (or bare --json for stdout) writes the same report
as JSON in addition to the human one on stdout.
"""
import argparse
import json
import os
import re
import sys

EXIT_PASS, EXIT_FAIL, EXIT_USAGE = 0, 1, 2

SPEED_TOL = 0.1          # km/h a finished car's speed may wobble up by between ticks
HEADING_TOL = 0.02       # rad the finished car's heading may drift by, total
MIN_TICKS = 20           # below this many probe lines there is no trace to judge
RCP = re.compile(r'^RCP (\d+) tick=(\d+) pos=(-?[\d.]+),(-?[\d.]+) speed=([\d.]+) heading=(-?[\d.]+)')
FINISHED = 'race: player finished, control -> coast'


def read(path):
    try:
        with open(path, 'r', errors='replace') as fh:
            return fh.read().splitlines()
    except OSError as exc:
        sys.stderr.write('av3_coast_check: cannot read %s: %s\n' % (path, exc))
        sys.exit(EXIT_USAGE)


def main(argv):
    ap = argparse.ArgumentParser(
        description='check the post-finish coast trace in --race-control-probe logs',
        epilog='LOG_FILE(s) are read as one stream, in the order given.')
    ap.add_argument('logs', nargs='+', metavar='LOG_FILE')
    ap.add_argument('--json', nargs='?', const='-', metavar='OUT', default=None,
                    help='also write the report as JSON to OUT (stdout when OUT is left out)')
    ap.add_argument('--json-out-dir', metavar='DIR', default=None,
                    help='write the JSON report to DIR/<first log name>.check.json, where DIR is '
                         'a directory the caller owns (a gate step dir, for instance) and the log '
                         'name keeps the report tied to the run it came from')
    opts = ap.parse_args(argv)

    lines = []
    for p in opts.logs:
        lines.extend(read(p))

    # Cut the log into cycles: everything from one `race: player finished` line up to the next.
    # A run that races several times back to back would otherwise have its last race's heading
    # compared with its first, which measures the drive between races rather than the wheel.
    cycles = []                     # [{'finish': line_no, 'probes': [(line_no, tick, speed, heading)]}]
    cur = None
    finish_line = None
    for idx, text in enumerate(lines):
        if FINISHED in text:
            cur = {'finish': idx + 1, 'probes': []}
            cycles.append(cur)
            if finish_line is None:
                finish_line = idx + 1
            continue
        m = RCP.match(text)
        if m and cur is not None:
            cur['probes'].append((idx + 1, m.group(2), float(m.group(5)), float(m.group(6))))

    probes = [p for c in cycles for p in c['probes']]
    results = []

    def check(name, ok, detail, evidence):
        results.append({'rule': name, 'pass': bool(ok), 'detail': detail,
                        'evidence': evidence[:3]})

    # There has to be a stretch of finished ticks to judge, and the finish has to be in the log:
    # an empty or truncated run proves nothing about the coast contract.
    check('probe lines', len(probes) >= MIN_TICKS,
          '%d RCP line(s) after %d finish line(s), wanted at least %d'
          % (len(probes), len(cycles), MIN_TICKS),
          [] if len(probes) >= MIN_TICKS else
          ['first probe line at %d, last at %d' % (probes[0][0], probes[-1][0]) if probes
           else 'no probe lines'])
    check('finish line', finish_line is not None,
          '%s in the log' % ('found' if finish_line else 'missing'),
          [] if finish_line else ['expected a line containing "%s"' % FINISHED])

    judged = 0
    for n, c in enumerate(cycles, 1):
        tag = 'cycle %d (finish at line %d)' % (n, c['finish'])
        cp = c['probes']
        if len(cp) < 2:
            # No trace in this cycle: neither rule can say anything about it. Skipping rather than
            # passing keeps the counts honest - the `probe lines` rule above still has to be met by
            # some cycle.
            continue
        judged += 1

        # A rise in speed after the finish means the throttle still reached the car. Report the tick
        # pair, not just the count, so the failure points into the log.
        rises = []
        for (ln_a, ta, sa, ha), (ln_b, tb, sb, hb) in zip(cp, cp[1:]):
            if sb - sa > SPEED_TOL:
                rises.append('tick %s->%s speed %.4f -> %.4f km/h (+%.4f) at %d'
                             % (ta, tb, sa, sb, sb - sa, ln_b))
        check('%s speed never rises' % tag, not rises,
              '%d tick pair(s) with speed rising more than %.2f km/h, over %d tick(s)'
              % (len(rises), SPEED_TOL, len(cp)), rises)

        # A heading change after the finish means the wheel still reached the car. The base is this
        # cycle's first post-finish heading, so the drive that got the car to the line is not counted.
        base = cp[0][3]
        worst, worst_line, worst_head = 0.0, cp[0][0], cp[0][3]
        for ln, tick, speed, heading in cp:
            drift = abs(heading - base)
            if drift > worst:
                worst, worst_line, worst_head = drift, ln, heading
        check('%s heading stays put' % tag, worst <= HEADING_TOL,
              'drift %.6f rad over %d tick(s), tolerance %.2f' % (worst, len(cp), HEADING_TOL),
              ['base tick %s heading %.6f rad, furthest %.6f rad at line %d'
               % (cp[0][1], base, worst_head, worst_line)])

    if not judged:
        check('a cycle had a trace to judge', False,
              '%d finish line(s), none followed by %d probe line(s)' % (len(cycles), 2), [])

    failed = [r for r in results if not r['pass']]
    for r in results:
        print('%s %s - %s' % ('PASS' if r['pass'] else 'FAIL', r['rule'], r['detail']))
        for ev in r['evidence']:
            print('    %s' % ev)
    print('%d rules, %d pass, %d fail' % (len(results), len(results) - len(failed), len(failed)))

    if opts.json is not None or opts.json_out_dir is not None:
        report = {'logs': opts.logs, 'probes': len(probes),
                  'finish_line': finish_line, 'rules': results}
        if opts.json_out_dir is not None:
            name = os.path.splitext(os.path.basename(opts.logs[0]))[0] + '.check.json'
            with open(os.path.join(opts.json_out_dir, name), 'w') as fh:
                json.dump(report, fh, indent=1)
        if opts.json == '-':
            print(json.dumps(report, indent=1))
        elif opts.json:
            with open(opts.json, 'w') as fh:
                json.dump(report, fh, indent=1)

    return EXIT_FAIL if failed else EXIT_PASS


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
