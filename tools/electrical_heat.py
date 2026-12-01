#!/usr/bin/env python3
"""Bounded offline ESP dissipation -> Thermal cycle adapter. No electrical equations."""
import argparse
import copy
from fractions import Fraction
import hashlib
import json
import math
import os
from pathlib import Path
import select
import stat
import subprocess
import sys
import electrical_identity

LIMIT = 16 * 1024 * 1024
KINDS = {'load_resistor', 'source_shunt', 'branch_shunt'}
MODEL_FILES = {'power_ledger.py', 'electrical.py', 'composition.py', 'scenario.py'}


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def pairs(items):
    result = {}
    for key, value in items:
        require(key not in result, 'duplicate JSON key')
        result[key] = value
    return result


def encoded(value):
    return (json.dumps(value, sort_keys=True, separators=(',', ':'), allow_nan=False) + '\n').encode()


def identity(value):
    return hashlib.sha256(encoded(value)).hexdigest()


def sha(data):
    return hashlib.sha256(data).hexdigest()


def decode(data):
    require(0 < len(data) <= LIMIT, 'file size bound')
    value = json.loads(data, object_pairs_hook=pairs,
                       parse_constant=lambda _: require(False, 'nonfinite JSON'))
    # Also rejects floating point overflow such as 1e999.
    encoded(value)
    return value


def read(path):
    path = Path(path)
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    try:
        info = os.fstat(fd)
        require(stat.S_ISREG(info.st_mode) and 0 < info.st_size <= LIMIT, 'regular bounded file required')
        with os.fdopen(fd, 'rb', closefd=False) as stream:
            data = stream.read(LIMIT + 1)
        require(len(data) == info.st_size, 'source changed during read')
        return data
    finally:
        os.close(fd)


def keys(value, names):
    require(isinstance(value, dict) and set(value) == set(names.split()), 'schema keys')


def number(value, nonnegative=False):
    require(type(value) in (int, float) and math.isfinite(value), 'finite numeric value required')
    require(not nonnegative or value >= 0, 'negative dissipation or energy')
    return value


def integer(value, low, high):
    require(type(value) is int and low <= value <= high, 'integer bound')
    return value


def close(a, b):
    number(a); number(b)
    require(abs(a-b) <= 1e-12 + 1e-10 * max(abs(a), abs(b)), 'declared electrical balance/integration mismatch')


def digest(value):
    require(isinstance(value, str) and len(value) == 64 and set(value) <= set('0123456789abcdef'), 'SHA256 identity')


def ledger(raw):
    root = decode(raw)
    require(isinstance(root, dict), 'ledger object required')
    if root.get('schema') == 'esp_resistor_result_v1':
        # Preserve a native binary64 negative-zero token only in this authored
        # profile. Integer schema fields below still require exact int types.
        root = json.loads(raw, object_pairs_hook=pairs,
                          parse_int=lambda token: -0.0 if token == '-0' else int(token))
        root = electrical_identity.canonical_authored(root, keys=keys, number=number,
                   integer=integer, require=require, encoded=encoded)
        keys(root, 'schema prepared ledger')
        prepared = root['prepared']
        keys(prepared, 'schema setup builder_sha256 template_sha256 ledger_plan ledger_plan_id plan_id')
        require(prepared['schema'] == 'esp_resistor_prepared_v1', 'prepared schema')
        require(prepared['plan_id'] == identity({k:v for k,v in prepared.items() if k != 'plan_id'}), 'prepared identity')
        digest(prepared['builder_sha256']); digest(prepared['template_sha256'])
        require(prepared['ledger_plan'] == root['ledger']['plan'] and prepared['ledger_plan_id'] == root['ledger']['plan_id'], 'prepared/ledger mismatch')
        require(prepared['setup']['duration_us'] == root['ledger']['plan']['duration_us'], 'prepared duration mismatch')
        root = root['ledger']
    keys(root, 'schema plan_id plan physical_hardware thermal_allocation port_voltage_convention integration tolerance intervals totals')
    require(root['schema'] == 'codework_dc_resistor_ledger_v1', 'unsupported ledger')
    require(root['physical_hardware'] is False and root['thermal_allocation'] is False, 'modeled unallocated source required')
    require(root['port_voltage_convention'] == 'volts_relative_to_reference_ground', 'voltage convention')
    require(root['integration'] == 'piecewise_constant_model_power_exact_us_intervals', 'integration policy')
    require(root['tolerance'] == {'absolute':1e-12, 'relative':1e-10}, 'unsupported producer tolerances')
    plan = root['plan']
    keys(plan, 'model run_id timebase duration_us circuit scenario model_sources circuit_sha256')
    require(plan['model'] == 'source_shunt_fixed_resistor_v1', 'electrical profile')
    require(isinstance(plan['run_id'], str) and 0 < len(plan['run_id']) <= 256, 'run identity')
    require(plan['timebase'] == {'origin':'run_start', 'ticks_per_second':1000000}, 'electrical timebase')
    duration = integer(plan['duration_us'], 1, 300000000)
    require(root['plan_id'] == identity(plan) and plan['circuit_sha256'] == identity(plan['circuit']), 'plan/circuit identity mismatch')
    require(set(plan['model_sources']) == MODEL_FILES, 'model sources')
    for value in plan['model_sources'].values(): digest(value)
    rows = root['intervals']
    require(isinstance(rows, list) and 1 <= len(rows) <= 64, '1..64 source intervals required')
    expected = 0; totals = {}; kinds = {}; sources = []; dissipations = []; first_ids = None
    for row in rows:
        keys(row, 'begin_us end_us plan_id interval_id valid reason components source_power_w dissipated_power_w balance_residual_w')
        begin = integer(row['begin_us'], 0, duration-1); end = integer(row['end_us'], begin+1, duration)
        require(begin == expected, 'missing/overlapping/out-of-order coverage'); expected = end
        require(row['valid'] is True and row['reason'] == 'supported_dc_operating_point', 'unaccepted operating interval')
        require(row['plan_id'] == root['plan_id'] and row['interval_id'] == identity({'plan':root['plan_id'], 'begin_us':begin, 'end_us':end}), 'interval identity')
        components = row['components']
        require(isinstance(components, list) and 1 <= len(components) <= 64, 'component bound')
        ids = set(); supply = []; loss = []
        dt = (end-begin)/1000000
        for c in components:
            base = 'id kind positive_terminal negative_terminal reference_ground voltage_in_v voltage_out_v current_a power_in_w power_out_w dissipated_power_w external_supply_power_w balance_residual_w energy_in_j energy_out_j dissipated_energy_j external_supply_energy_j storage_change_j storage_model origin'
            keys(c, base + (' switch_closed' if c.get('kind') == 'ideal_switch' else ''))
            cid = c['id']; require(isinstance(cid, str) and 0 < len(cid) <= 95 and cid not in ids, 'component identity/duplication'); ids.add(cid)
            require(c['kind'] in KINDS | {'ideal_source', 'equivalent_source_resistance', 'ideal_switch'}, 'component kind')
            if cid in kinds: require(kinds[cid] == c['kind'], 'component kind changed')
            kinds[cid] = c['kind']
            for label in ('positive_terminal', 'negative_terminal', 'reference_ground'):
                require(isinstance(c[label], str) and 0 < len(c[label]) <= 256, 'terminal identity')
            require(c['origin'] == 'modeled' and c['storage_model'] == 'memoryless_no_electrical_storage' and c['storage_change_j'] == 0, 'unsupported origin/storage')
            for key, value in c.items():
                if key.endswith(('_j', '_w', '_v', '_a')): number(value)
            number(c['dissipated_power_w'], True); number(c['dissipated_energy_j'], True)
            for power, energy in [('power_in_w','energy_in_j'), ('power_out_w','energy_out_j'), ('dissipated_power_w','dissipated_energy_j'), ('external_supply_power_w','external_supply_energy_j')]:
                close(c[energy], c[power]*dt)
                totals.setdefault(cid, {}).setdefault(energy, []).append(c[energy])
            residual = c['power_in_w'] + c['external_supply_power_w'] - c['power_out_w'] - c['dissipated_power_w']
            close(residual, c['balance_residual_w']); close(c['power_in_w'] + c['external_supply_power_w'], c['power_out_w'] + c['dissipated_power_w'])
            if c['kind'] in {'ideal_source', 'ideal_switch'}: require(c['dissipated_energy_j'] == 0, 'ideal component loss')
            if c['kind'] == 'ideal_switch': require(type(c['switch_closed']) is bool, 'switch state')
            supply.append(c['external_supply_power_w']); loss.append(c['dissipated_power_w'])
        if first_ids is None: first_ids = ids
        else: require(ids == first_ids, 'component coverage changed')
        close(row['source_power_w'], math.fsum(supply)); close(row['dissipated_power_w'], math.fsum(loss))
        close(row['source_power_w'], row['dissipated_power_w'])
        close(row['balance_residual_w'], row['source_power_w']-row['dissipated_power_w'])
        sources.append(row['source_power_w']*dt); dissipations.append(row['dissipated_power_w']*dt)
    require(expected == duration, 'incomplete horizon')
    summary = root['totals']
    keys(summary, 'components known_source_energy_j known_dissipated_energy_j balance_residual_j covered_us uncovered_us complete')
    require(summary['complete'] is True and type(summary['covered_us']) is int and summary['covered_us'] == duration and type(summary['uncovered_us']) is int and summary['uncovered_us'] == 0, 'incomplete totals')
    require(isinstance(summary['components'], list) and len(summary['components']) == len(totals), 'component totals coverage')
    seen = set()
    for c in summary['components']:
        keys(c, 'id kind storage_change_j known_energy_in_j known_energy_out_j known_dissipated_energy_j known_external_supply_energy_j')
        require(c['id'] in totals and c['id'] not in seen and c['kind'] == kinds[c['id']] and c['storage_change_j'] == 0, 'component totals identity')
        seen.add(c['id'])
        for key, values in totals[c['id']].items(): close(c['known_'+key], math.fsum(values))
    close(summary['known_source_energy_j'], math.fsum(sources)); close(summary['known_dissipated_energy_j'], math.fsum(dissipations))
    close(summary['balance_residual_j'], summary['known_source_energy_j']-summary['known_dissipated_energy_j'])
    return root


def prepare(manifest, source, source_path):
    keys(manifest, 'schema source_path source_sha256 expected_plan_id allocations scenario')
    require(manifest['schema'] == 'thermal-electrical-import-v1', 'import schema')
    require(isinstance(manifest['source_path'], str) and manifest['source_path'], 'source path')
    require(sha(source) == manifest['source_sha256'], 'source bytes changed')
    value = ledger(source)
    require(value['plan_id'] == manifest['expected_plan_id'], 'unexpected source plan')
    scenario = copy.deepcopy(manifest['scenario'])
    require(scenario.get('schema') == 'thermal-assembly-v2', 'zero-power TS9 scenario required')
    require(isinstance(scenario.get('layers'), list) and 1 <= len(scenario['layers']) <= 4, 'thermal layers')
    layers = [l['id'] for l in scenario['layers']]
    require(len(set(layers)) == len(layers), 'duplicate layer IDs')
    require(all(l['power_w'] == 0 for l in scenario['layers']), 'authored power would double count')
    phases = scenario.get('power_schedule')
    require(isinstance(phases, list) and 1 <= len(phases) <= 8 and all(len(p['power_w']) == len(layers) and all(x == 0 for x in p['power_w']) for p in phases), 'authored cycle power would double count')
    steps = integer(scenario['steps'], 1, 1000)
    dt = Fraction(integer(scenario['step_num'],1,1000000), integer(scenario['step_den'],1,1000000))
    require(dt*steps == Fraction(value['plan']['duration_us'], 1000000), 'exact horizons differ')
    allocations = manifest['allocations']
    require(isinstance(allocations, list) and 1 <= len(allocations) <= 3, '1..3 component allocations required')
    kinds = {c['id']:c['kind'] for c in value['intervals'][0]['components']}
    allocated = set(); mapping = []
    for a in allocations:
        keys(a, 'component_id layer_id')
        cid = a['component_id']; require(cid in kinds and kinds[cid] in KINDS and cid not in allocated, 'unsupported/duplicate component allocation')
        require(a['layer_id'] in layers, 'unknown target layer'); allocated.add(cid)
        mapping.append((cid, layers.index(a['layer_id'])))
    # Uniform-rate reconstruction is explicit in the admitted producer profile.
    # Only overlap lengths/fractions are rational; accepted joules remain binary64.
    transferred = [0.0]*len(mapping); schedule = []; per_step = []
    for step in range(steps):
        begin = dt*step*1000000; end = dt*(step+1)*1000000
        contributions = [[] for _ in mapping]
        for row in value['intervals']:
            overlap = min(end, row['end_us']) - max(begin, row['begin_us'])
            if overlap <= 0: continue
            weight = overlap / (row['end_us']-row['begin_us'])
            components = {c['id']:c for c in row['components']}
            for i, (cid, _) in enumerate(mapping): contributions[i].append(components[cid]['dissipated_energy_j']*float(weight))
        energies = [math.fsum(x) for x in contributions]; per_step.append(energies)
        power = [math.fsum(energies[i] for i, (_, li) in enumerate(mapping) if li == layer)/float(dt) for layer in range(len(layers))]
        for i, energy in enumerate(energies): transferred[i] += energy
        if schedule and schedule[-1]['power_w'] == power: schedule[-1]['end_step'] = step+1
        else: schedule.append({'end_step':step+1, 'power_w':power})
    require(len(schedule) <= 8, 'mapped schedule exceeds existing eight-phase profile; no resampling or dropped intervals')
    expected = [math.fsum(c['dissipated_energy_j'] for r in value['intervals'] for c in r['components'] if c['id'] == cid) for cid, _ in mapping]
    for a,b in zip(transferred, expected): close(a,b)
    scenario['power_schedule'] = schedule
    total = math.fsum(expected)
    unallocated = value['totals']['known_dissipated_energy_j']-total
    require(unallocated >= -1e-12, 'overallocated dissipation')
    receipt = {'schema':'thermal-electrical-transfer-v1', 'source_path':str(source_path),
               'source_sha256':sha(source), 'plan_id':value['plan_id'], 'circuit_sha256':value['plan']['circuit_sha256'],
               'model_sources':value['plan']['model_sources'], 'integration':value['integration'],
               'time_policy':'exact_overlap_uniform_rate_to_native_step_average',
               'scenario_sha256':identity(scenario), 'allocations':[dict(a, kind=kinds[a['component_id']], energy_j=e) for a,e in zip(allocations,expected)],
               'allocated_energy_j':total, 'unallocated_dissipation_j':max(0.0,unallocated),
               'source_supply_energy_j':value['totals']['known_source_energy_j'],
               'total_dissipation_j':value['totals']['known_dissipated_energy_j'],
               'per_step_component_j':per_step}
    return {'scenario':scenario, 'receipt':receipt}


def load_manifest(path, allowed_root=None):
    manifest = decode(read(path))
    source = Path(manifest['source_path'])
    if not source.is_absolute(): source = Path(path).absolute().parent/source
    # Do not resolve the final component before O_NOFOLLOW.
    source = source.absolute()
    if allowed_root is not None:
        require(source.resolve().is_relative_to(Path(allowed_root).resolve()), 'source escapes configured root')
    return manifest, read(source), source


class Native:
    def __init__(self, binary):
        self.proc = subprocess.Popen([str(Path(binary).resolve(strict=True))], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=False)
        try: self.meta = self.call('inspect')
        except BaseException:
            self.close(); raise
    def call(self, op, args=None):
        request = {'op':op, 'args':args or {}}
        if hasattr(self, 'meta'): request.update(instance=self.meta['instance'], revision=self.meta['revision'])
        data = encoded(request); require(len(data) <= 65536, 'native request bound')
        self.proc.stdin.write(data); self.proc.stdin.flush()
        # Unbuffered fd reads preserve timeouts even on a partial line.
        result = bytearray(); fd = self.proc.stdout.fileno()
        import time
        deadline = time.monotonic()+10
        while b'\n' not in result:
            remaining = deadline-time.monotonic()
            require(remaining > 0 and select.select([fd], [], [], remaining)[0], 'native response timeout')
            chunk = os.read(fd, 16384); require(chunk, 'native disconnected')
            result.extend(chunk); require(len(result) <= 65536, 'native response bound')
        self.meta = decode(bytes(result)); require(self.meta.get('ok') is True, 'native refused: '+str(self.meta))
        return self.meta
    def close(self):
        self.proc.stdin.close()
        try: self.proc.wait(timeout=2)
        except subprocess.TimeoutExpired: self.proc.kill(); self.proc.wait()
        self.proc.stdout.close()


def write_new(path, data):
    fd = os.open(path, os.O_WRONLY|os.O_CREAT|os.O_EXCL|os.O_NOFOLLOW, 0o600)
    with os.fdopen(fd, 'wb') as stream:
        stream.write(data); stream.flush(); os.fsync(stream.fileno())


def contract_id():
    return sha(Path(__file__).read_bytes()+Path(electrical_identity.__file__).read_bytes())


def bundle(path, native=None, restart=False):
    path = Path(path).absolute()
    require(not path.is_symlink(), 'symlink bundle')
    record = decode(read(path/'complete.json'))
    keys(record, 'schema contract manifest_sha256 source_sha256 scenario_sha256 receipt_sha256 checkpoint_sha256 result_sha256 completed_steps')
    require(record['schema'] == 'thermal-external-experiment-v1', 'experiment schema')
    for name in ('manifest','source','scenario','receipt'):
        require(sha(read(path/(name+'.json'))) == record[name+'_sha256'], 'bundle '+name+' drift')
    require(sha(read(path/'checkpoint'/'assembly.json')) == record['checkpoint_sha256'], 'checkpoint drift')
    require(record['result_sha256'] is None or sha(read(path/'result.json')) == record['result_sha256'], 'result drift')
    manifest = decode(read(path/'manifest.json')); receipt = decode(read(path/'receipt.json'))
    prepared = prepare(manifest, read(path/'source.json'), receipt['source_path'])
    require(encoded(prepared['scenario']) == read(path/'scenario.json') and encoded(prepared['receipt']) == read(path/'receipt.json'), 'frozen transfer mismatch')
    if restart:
        require(record['contract'] == contract_id(), 'adapter changed; native restart refused')
        require(sha(read(receipt['source_path'])) == receipt['source_sha256'], 'original source changed/unavailable; restart refused')
    checkpoint = decode(read(path/'checkpoint'/'assembly.json'))
    require(checkpoint['payload']['trace']['scenario'] == prepared['scenario'], 'checkpoint scenario differs from frozen transfer')
    require(checkpoint['payload']['trace']['next_step'] == record['completed_steps'], 'checkpoint time mismatch')
    if record['result_sha256'] is not None:
        result = decode(read(path/'result.json'))
        require(result['payload']['trace']['scenario'] == prepared['scenario'] and result['payload']['trace']['next_step'] == record['completed_steps'], 'result scenario/time mismatch')
    if native:
        native.call('checkpoint_open', {'path':str(path/'checkpoint')}) if restart else native.call('result_replay', {'path':str(path/'result.json')})
        state = native.call('inspect')['state']
        require(state['completed_steps'] == record['completed_steps'], 'native/bundle time mismatch')
        close(state['source_j'], math.fsum(math.fsum(row) for row in receipt['per_step_component_j'][:state['completed_steps']]))
    return manifest, prepared, record


def execute(manifest_path, binary, destination, until=None, resume=None):
    native = Native(binary)
    try:
        if resume:
            manifest, prepared, _ = bundle(resume, native, True)
            source = read(prepared['receipt']['source_path'])
        else:
            manifest, source, source_path = load_manifest(manifest_path)
            prepared = prepare(manifest, source, source_path)
            native.call('replace', {'scenario':prepared['scenario']})
        state = native.call('inspect')['state']; steps = prepared['scenario']['steps']
        until = steps if until is None else integer(until, state['completed_steps'], steps)
        while state['completed_steps'] < until:
            native.call('step', {'steps':min(64, until-state['completed_steps'])}); state = native.call('inspect')['state']
        require(read(prepared['receipt']['source_path']) == source, 'source changed during execution')
        close(state['source_j'], math.fsum(math.fsum(row) for row in prepared['receipt']['per_step_component_j'][:until]))
        require(state['sink_j'] == 0, 'unexpected thermal sink in imported power')
        dest = Path(destination).absolute(); dest.mkdir(mode=0o700)  # Exclusive; no existing experiment overwritten.
        # complete.json is the final publication marker. An interrupted directory is never resumable.
        for name, data in [('manifest',encoded(manifest)), ('source',source), ('scenario',encoded(prepared['scenario'])), ('receipt',encoded(prepared['receipt']))]:
            write_new(dest/(name+'.json'), data)
        native.call('checkpoint_save', {'path':str(dest/'checkpoint')})
        result_hash = None
        if until == steps:
            native.call('result_export', {'path':str(dest/'result.json')}); result_hash = sha(read(dest/'result.json'))
        record = dict(schema='thermal-external-experiment-v1', contract=contract_id(),
                      **{name+'_sha256':sha(read(dest/(name+'.json'))) for name in ('manifest','source','scenario','receipt')},
                      checkpoint_sha256=sha(read(dest/'checkpoint'/'assembly.json')), result_sha256=result_hash, completed_steps=until)
        write_new(dest/'complete.json', encoded(record))
        fd = os.open(dest, os.O_RDONLY|os.O_DIRECTORY)
        try: os.fsync(fd)
        finally: os.close(fd)
        return {'ok':True, 'experiment':str(dest), 'completed_steps':until, 'state':state, 'receipt':prepared['receipt']}
    finally: native.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=['prepare','run','resume','replay'])
    parser.add_argument('input'); parser.add_argument('--native'); parser.add_argument('--output'); parser.add_argument('--until', type=int)
    args = parser.parse_args()
    if args.command == 'prepare':
        require(args.output is not None, '--output new directory required')
        manifest, source, path = load_manifest(args.input); prepared = prepare(manifest, source, path)
        require(args.native is not None, '--native required for authoritative scenario admission')
        n = Native(args.native)
        try: n.call('validate', {'scenario':prepared['scenario']})
        finally: n.close()
        dest = Path(args.output); dest.mkdir(mode=0o700)
        for name, value in prepared.items(): write_new(dest/(name+'.json'), encoded(value))
        print(json.dumps({'ok':True, 'prepared':str(dest), 'receipt':prepared['receipt']}))
    elif args.command in ('run','resume'):
        require(args.native and args.output, '--native and --output required')
        print(json.dumps(execute(args.input, args.native, args.output, args.until, args.input if args.command == 'resume' else None)))
    else:
        require(args.native is not None, '--native required for read-only native replay')
        n = Native(args.native)
        try:
            _, prepared, record = bundle(args.input, n)
            print(json.dumps({'ok':True, 'completed_steps':record['completed_steps'], 'receipt':prepared['receipt']}))
        finally: n.close()

if __name__ == '__main__':
    try: main()
    except (OSError, ValueError, KeyError, TypeError, OverflowError, RecursionError) as error:
        sys.exit('external heat refused: '+str(error))
