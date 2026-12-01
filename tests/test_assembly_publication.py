"""Exercise production dispatch with test-only persistence syscall faults."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def exercise(root, mode, operation, cycle):
    target = root / 'saved'
    env = dict(os.environ, THERMAL_TEST_PARENT=str(root), THERMAL_TEST_PUBLICATION=mode)
    with subprocess.Popen([sys.argv[1]], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          env=env, text=True) as agent:
        meta = {}

        def call(op, **args):
            agent.stdin.write(json.dumps(dict(meta, op=op, args=args)) + '\n')
            agent.stdin.flush()
            line = agent.stdout.readline()
            if not line:
                assert mode == 'exit' and agent.wait() == 75
                return None
            reply = json.loads(line)
            meta.update({key: reply[key] for key in ('instance', 'revision')})
            return reply

        assert call('inspect')['ok']
        if cycle:
            scenario = call('examples', index=3)['scenario']
            assert call('replace', scenario=scenario)['ok']
        if mode == 'occupied':
            if operation == 'checkpoint_save':
                target.mkdir()
                inode = target.stat().st_ino
            else:
                target.write_bytes(b'original')
        reply = call(operation, path=str(target))
        if mode == 'exit':
            assert reply is None and not target.exists()
        elif mode == 'close':
            assert not reply['ok'] and not target.exists()
        elif mode == 'occupied':
            assert not reply['ok']
            if target.is_dir():
                assert target.stat().st_ino == inode and not list(target.iterdir())
            else:
                assert target.read_bytes() == b'original'
        else:
            if mode == 'parent':
                assert not reply['ok'] and reply['error'] == 'published_confirmation_incomplete'
                assert reply['published_path'] == str(target)
            else:
                assert reply['ok']
            reopen = 'checkpoint_open' if operation == 'checkpoint_save' else 'scenario_open'
            assert call(reopen, path=str(target))['ok']
        agent.stdin.close()
        if mode != 'exit':
            assert agent.wait(timeout=5) == 0
            assert not list(root.glob('.thermal-*'))


for op, cycle in [('scenario_save', False), ('checkpoint_save', False), ('checkpoint_save', True)]:
    for mode in ('exit', 'close', 'occupied', 'short', 'parent'):
        with tempfile.TemporaryDirectory() as temp:
            exercise(Path(temp), mode, op, cycle)
print('Passed 15 native publication cases (scenario, static checkpoint, cycle checkpoint)')
