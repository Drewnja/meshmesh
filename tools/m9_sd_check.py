#!/usr/bin/env python3
"""M9 microSD check over USB: the clocks in use, a comparison of real reads and, on request, the write test.

  python3 tools/m9_sd_check.py                 read-only: the same sectors at 20 MHz and at the working clock
  python3 tools/m9_sd_check.py --write         also the file test: one new file up to 4 MB, removed afterwards
  python3 tools/m9_sd_check.py --port PORT --runs 3

The M9 compares the data itself and answers with numbers only: no names, contents or coordinates leave it.
The clock limit is not changed. Exit code 1: an error, wrong data or a clock lowered during the check.
"""
import argparse, json, sys, time


def run(ask, start, limit, clock=time.monotonic, sleep=time.sleep):
    """Starts one test and waits for its end. Stops it on a time-out, an error or Ctrl+C."""
    reply = ask(start)
    if not reply.startswith('OK'):
        state = json.loads(ask('map sd'))
        raise RuntimeError(f'{reply} ({state.get("fault", state["phase"])})')
    ended = False
    try:
        deadline = clock() + limit
        while clock() < deadline:
            sleep(.4)
            state = json.loads(ask('map sd'))
            if not state['running']:
                ended = True
                return state
        raise TimeoutError(f'{start}: no result in {limit} s')
    finally:
        if not ended:
            ask('map sd stop')


def mhz(hz):
    return f'{hz / 1e6:.3g} MHz'


def show(name, state):
    good = state['phase'] == 'done' and not state['bench_errors'] and not state.get('leftover')
    write = f'write {state["write_mbs"]:.2f} MB/s, ' if 'write_mbs' in state else ''
    print(f'{"PASS" if good else "FAIL"} {name}: {state["done"] // 1024} KB, {write}'
          f'read {state["read_mbs"]:.2f} MB/s at {mhz(state["bench_read_hz"])}, '
          f'control {state["check_mbs"]:.2f} MB/s at {mhz(state["bench_check_hz"])}, '
          f'lowered clocks {state["bench_errors"]}' + (f', {state["fault"]}' if state.get('fault') else '')
          + (', the test file could not be removed' if state.get('leftover') else '')
          + ('' if state['phase'] in ('done', 'failed') else f', {state["phase"]}'))
    return good


def check(ask, runs, write):
    before = json.loads(ask('map sd'))
    if not before['sd']:
        raise RuntimeError('no SD card')
    if before['running']:
        raise RuntimeError('a test is already running on the device')
    print(f'clocks: read {mhz(before["read_hz"])}, write {mhz(before["write_hz"])}, limit {mhz(before["limit_hz"])}, '
          f'High Speed {"on" if before["high_speed"] else "off"}, lowered since the last check {before["errors"]}')
    if before.get('hs_trial', 'not_tried') != 'not_tried':
        reads = ', '.join(f'{mhz(r["hz"])}{" HS" if r["hs"] else ""} {r["r"]} (R1 {r["r1"]}, token {r["token"]})'
                          for r in before.get('hs_reads', []))
        print(f'High Speed trial: {before["hs_trial"]}, {before["hs_ms"]} ms' + (f': {reads}' if reads else ''))
    good = True
    for i in range(runs):
        good &= show(f'sector comparison {i + 1}/{runs}', run(ask, 'map sd test', 20))
    if write:
        good &= show('file test', run(ask, 'map sd bench', 45))
    after = json.loads(ask('map sd'))
    if after['read_hz'] != before['read_hz']:
        print(f'FAIL read clock changed to {mhz(after["read_hz"])}')
        good = False
    return good


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--port')
    p.add_argument('--runs', type=int, default=3, choices=range(1, 11), metavar='1..10')
    p.add_argument('--write', action='store_true', help='also write, read back and remove one temporary file')
    a = p.parse_args()
    import device
    s = device.connect(a.port or device.M9_PORT)
    try:
        return 0 if check(lambda text: device.command(s, text), a.runs, a.write) else 1
    except (RuntimeError, TimeoutError) as e:
        print('FAIL', e)
        return 1
    finally:
        s.close()


if __name__ == '__main__':
    sys.exit(main())
