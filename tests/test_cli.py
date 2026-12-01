import subprocess
import sys
from pathlib import Path

binary = str(Path(sys.argv[1]).resolve())
cases = [([], 0, 'Usage:'), (['--help'], 0, 'Usage:'),
         (['--version'], 0, 'thermal_sim ' + Path('VERSION').read_text().strip()),
         (['--capabilities'], 0, 'thermal_solve=true'),
         (['--headless-smoke'], 0, 'model=none numerical_steps=0')]
for args in (['solve'], ['--model', 'rod'], ['--headless-smoke=1'], ['--version', 'x'],
             ['--help', '--version'], ['--help', '--help'], ['--trace-lifecycle'] * 2,
             ['--'], [''], ['--fail-after', '3']):
    cases.append((args, 2, ''))
for args, code, output in cases:
    result = subprocess.run([binary, *args], capture_output=True, text=True, timeout=5)
    assert result.returncode == code, (args, result)
    assert output in result.stdout, (args, result)
    if code:
        assert not result.stdout and 'invalid arguments' in result.stderr, result
    else:
        assert not result.stderr, result
trace = subprocess.run([binary, '--headless-smoke', '--trace-lifecycle'],
                       capture_output=True, text=True, timeout=5)
assert trace.returncode == 0
assert trace.stderr.splitlines() == ['stage=' + x for x in (
    'bootstrap', 'config_load', 'state_seed', 'subsystems_init',
    'runtime_start', 'run_loop', 'shutdown')]
assert trace.stdout == 'status=ok profile=ts0-headless model=none numerical_steps=0\n'
print(f'PASS CLI: {len(cases) + 1} command/refusal/trace cases')
