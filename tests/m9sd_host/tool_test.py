"""tools/m9_sd_check.py against a scripted device: results, failures and the stop on every early exit."""
import contextlib, io, json, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'tools'))
import m9_sd_check as tool

IDLE = dict(phase='idle', running=False, sd=True, limit_hz=40000000, read_hz=40000000, write_hz=20000000,
            high_speed=True, errors=0)
DONE = dict(IDLE, phase='done', raw=True, size=1572864, done=1572864, read_mbs=3.4, check_mbs=1.9,
            bench_read_hz=40000000, bench_check_hz=20000000, bench_errors=0)


class Device:
    def __init__(self, end, start='OK'):
        self.end, self.start, self.state, self.log = end, start, IDLE, []

    def __call__(self, text):
        self.log.append(text)
        if text == 'map sd':
            state = self.state
            if state.get('running') and self.end:
                self.state = self.end
            return json.dumps(state)
        if text == 'map sd stop':
            self.state = dict(IDLE, phase='cancelled')
            return 'OK SD test stopped'
        self.state = dict(DONE, phase='compare', running=True) if self.start == 'OK' else self.end
        return self.start


tool.time.sleep = lambda _: None
run = tool.run
now = [0.0]
tool.run = lambda ask, start, limit: run(ask, start, limit, clock=lambda: now.__setitem__(0, now[0] + 1) or now[0], sleep=lambda _: None)


def result(device, write=False):
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        try:
            return tool.check(device, 2, write), out.getvalue()
        except (RuntimeError, TimeoutError) as e:
            return type(e), str(e)


d = Device(DONE)
good, text = result(d)
assert good is True and text.count('PASS') == 2 and 'map sd bench' not in d.log and 'map sd stop' not in d.log
d = Device(dict(DONE, write_mbs=1.4))
assert result(d, True)[0] is True and 'map sd bench' in d.log
assert result(Device(dict(DONE, phase='failed', fault='mismatch')))[0] is False
assert result(Device(dict(DONE, bench_errors=1, read_hz=26666666)))[0] is False
assert result(Device(dict(DONE, leftover=True)), True)[0] is False
d = Device(dict(IDLE, phase='failed', fault='no_space'), 'ERR SD read check')
assert result(d) == (RuntimeError, 'ERR SD read check (no_space)')
d = Device(None)
assert result(d)[0] is TimeoutError and d.log[-1] == 'map sd stop'
d = Device(DONE)
d.state = dict(DONE, running=True, phase='write')
d.end = None
assert result(d)[0] is RuntimeError and 'map sd stop' not in d.log  # somebody else's test is left alone
print('PASS USB check tool: results, failures, stop on a time-out')
