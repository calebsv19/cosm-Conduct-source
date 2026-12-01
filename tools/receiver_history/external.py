"""Inspection adapters for two existing, explicitly selected PhysicsSim receipts.
These receipts remain external diagnostics, not native Thermal result imports.
"""
import math
from decimal import Decimal, localcontext
from fractions import Fraction
from pathlib import Path
from .common import (Account, D, close, decode, digest, heat, hex_number, json_lines,
                     manifested, member, observation, pinned, require, sha)


def _base(root, manifest_name, manifest_sha, identity_name, identity_sha):
    manifest_raw = pinned(member(root, manifest_name), manifest_sha)
    identity_raw = pinned(member(root, identity_name), identity_sha)
    manifest, identity = decode(manifest_raw), decode(identity_raw)
    require(isinstance(manifest, dict) and isinstance(identity, dict), 'manifest/identity object required')
    for k in ('source', 'fixture_sha256'):
        digest(identity[k])
    require(identity['core_version'] == '0.3.3', 'only identified frozen 0.3.3 receipts supported')
    return manifest, identity, dict(manifest_path=manifest_name, manifest_sha256=manifest_sha,
                                  identity_path=identity_name, identity_sha256=identity_sha,
                                  producer_source_sha256=identity['source'],
                                  fixture_sha256=identity['fixture_sha256'],
                                  producer_core_version=identity['core_version'])


def _result(profile, case, provenance, capacity, initial, rate, rows, accounts, source_off, files):
    # Recheck the same pinned inputs after parsing; refuse producer drift.
    pinned(member(provenance['root'], provenance['manifest_path']), provenance['manifest_sha256'])
    pinned(member(provenance['root'], provenance['identity_path']), provenance['identity_sha256'])
    for item in files:
        pinned(member(provenance['root'], item['storage_path']), item['storage_sha256'])
    require(len(rows) >= 2, 'complete receiver history required')
    for i, row in enumerate(rows):
        if i:
            dt = Fraction(row['tick']-rows[i-1]['tick'], rate)
            require(dt > 0, 'non-increasing exact time')
            row['interval_average_supplied_w'] = (row['supplied_j']-rows[i-1]['supplied_j']) / float(dt)
        else:
            row['interval_average_supplied_w'] = None
    return dict(schema='thermal-receiver-inspection-v1', profile=profile, case=case,
                evidence_class='pinned_external_diagnostic_accounting_checked',
                native_verified_result=False, source_root=str(Path(provenance.pop('root')).absolute()),
                provenance={**provenance, 'files': files}, reference_k=300.0,
                capacity_j_k=capacity, initial_energy_j=initial, ticks_per_second=rate,
                heater_off_time=dict(num=source_off.numerator, den=source_off.denominator),
                absolute_k_basis='derived reference + observed enthalpy/capacity; binary64 may round to reference',
                supplied_energy_basis='signed interface joules into selected solid; separate from gas heater source',
                validation=dict(accepted_packet_records=sum(a.steps for a in accounts),
                    max_native_energy_residual_j=max(a.maximum_residual_j for a in accounts),
                    solver_reexecuted=False, physical_accuracy_requalified=False),
                observations=rows,
                limits=['External receipt integrity, exact-time and energy consistency only; no new solver/physical qualification.',
                        'Heater-off does not mean interface heat transfer stops.',
                        'Absolute K may round to 300 while compensated energy-derived rise remains nonzero.',
                        'No native result admission, restart, feedback or producer mutation.'])


def warm(root, manifest_sha, identity_sha, case):
    require(case in ('warm', 'off', 'reverse'), 'warm case must be warm/off/reverse')
    manifest, identity, provenance = _base(root, 'data-manifest.json', manifest_sha, 'identity.json', identity_sha)
    fixture = identity['fixture']
    require(fixture['receiver_tps'] == 6400 and fixture['solid_capacity_j_k'] == [50, 50]
            and fixture['reference_k'] == 300 and fixture['heater_off_s'] == 1
            and fixture['duration_s'] == 5 and fixture['receiver_window_steps'] == 1, 'unsupported warm fixture identity')
    packets, packet_id = manifested(root, manifest, f'runs/{case}-probe.packets', True)
    native_raw, native_id = manifested(root, manifest, f'runs/{case}-probe.jsonl', True)
    native = json_lines(native_raw)
    require(len(native) == 502 and native[-1].get('terminal') is True, 'complete 501-observation native history required')
    terminal = native.pop()
    require(terminal['receiver_steps'] == 32000 and terminal['memory_live_bytes'] == 0, 'native terminal mismatch')
    source = {}
    for i, row in enumerate(native):
        require(row['time_s'] == i/100, 'incompatible native observation calendar')
        require(all(math.isfinite(row[k]) for k in ('q_j', 'solid0_k', 'solid1_k', 'source_j')), 'nonfinite native observation')
        close(row['source_j'], 4.7109375*min(i/100, 1))
        source[i*512] = row
    require(all(row['source_j'] == native[100]['source_j'] for row in native[100:]), 'heater source continued after off event')
    initial = [1000.0, 1000.0] if case == 'reverse' else [0.0, 0.0]
    close(native[0]['q_j'], 0.0)
    for d in range(2):close(native[0][f'solid{d}_k'], initial[d]/50)
    account = Account(initial)
    rows = [observation(0, 51200, initial, [50.0]*2, 300, initial, 0.0, 0.0)]
    lines = packets.splitlines()
    require(len(lines) == 6500, 'complete event-split warm packet horizon required')
    last = 0
    for line in lines:
        fields = line.decode('ascii').split()
        require(len(fields) >= 6, 'short warm packet')
        tick, count = int(fields[0]), int(fields[1])
        require(1 <= count <= 5 and tick-last == 8*count and len(fields) == 3+3*count, 'incompatible packet interval/coverage')
        q = hex_number(fields[2]); allocated = []
        for j in range(count):
            amount, e0, e1 = [hex_number(v) for v in fields[3+3*j:6+3*j]]
            allocated.append(amount)
            account.observe(amount, (e0, e1))
        close(math.fsum(allocated), q, *allocated)
        native_row = source.get(tick)
        supplied = float(account.total)
        if native_row is not None:
            close(native_row['q_j'], supplied)
            close(native_row['solid0_k'], account.old[0]/50)
            close(native_row['solid1_k'], account.old[1]/50)
        rows.append(observation(tick, 51200, account.old, [50.0]*2, 300, initial,
                                supplied, native_row['source_j'] if native_row else None))
        last = tick
    require(last == 256000 and account.steps == 32000 and set(source) <= {r['tick'] for r in rows}, 'incomplete warm coverage')
    if case == 'off':
        require(all(r['supplied_j'] == 0 and r['stored_energy_j'] == [0, 0] for r in rows), 'exchange-off control mismatch')
    provenance['root'] = root
    return _result('physics-warm-solid-20261020', case, provenance, [50.0]*2, initial,
                   51200, rows, [account], Fraction(1), [packet_id, native_id])


def shear(root, manifest_sha, identity_sha, patch):
    heat.integer(patch, 0, 7)
    manifest, identity, provenance = _base(root, 'runs/native-sha256.json', manifest_sha,
                                          'runs/selected-identity.json', identity_sha)
    fixture = identity['fixture']
    require(fixture['normal_cells'] == 256 and fixture['source_off_s'] == .4
            and fixture['lateral_solid_conduction'] is False
            and fixture['solid_capacity_per_column'] == '50/nx per depth cell', 'unsupported shear fixture')
    # This manifest is relative to runs/, unlike the compressed warm manifest.
    packets, packet_id = manifested(Path(root)/'runs', manifest, 'selected-full.packets', False)
    native_raw, native_id = manifested(Path(root)/'runs', manifest, 'selected-full.jsonl', False)
    for item in (packet_id, native_id):
        item['path'] = 'runs/'+item['path']
        item['storage_path'] = 'runs/'+item['storage_path']
    native = json_lines(native_raw)
    require(len(native) == 22 and native[-1].get('terminal') is True, 'complete shear observations required')
    terminal = native.pop()
    require(terminal['steps'] == 3200 and terminal['memory_live_bytes'] == 0, 'shear terminal mismatch')
    source = {}
    for i, row in enumerate(native):
        require(type(row['tick']) is int and row['tick'] == i*160, 'shear observation calendar')
        require(all(isinstance(row[k], list) and len(row[k]) == 8 for k in ('solid0_k', 'solid1_k', 'local_q_j')), 'patch coverage')
        close(row['source_j'], .147216796875*min(row['tick']/6400, .4))
        source[row['tick']] = row
    require(all(v == 0 for key in ('solid0_k','solid1_k','local_q_j') for v in native[0][key]), 'initial shear state mismatch')
    require(all(r['source_j'] == native[16]['source_j'] for r in native[16:]), 'shear source-off mismatch')
    lines = packets.splitlines()
    header = lines.pop(0).decode('ascii').split()
    require(header[:6] == ['columns_solid_v2', '128', '256', '5', '3200', '6400']
            and len(header) == 8 and header[6] == identity['source']
            and header[7] == identity['fixture_sha256'], 'packet/producer identity or exact-time profile mismatch')
    require(len(lines) == 640, 'incomplete shear packet coverage')
    accounts = [Account([0.0, 0.0]) for _ in range(128)]
    rows = [observation(0, 6400, [0.0]*2, [6.25]*2, 300, [0.0]*2, 0.0, 0.0)]
    begin, end = patch*16, (patch+1)*16
    for i, line in enumerate(lines):
        fields = line.decode('ascii').split()
        require(len(fields) == 1+128*10 and int(fields[0]) == (i+1)*5, 'shear packet sequence/field count')
        for j, account in enumerate(accounts):
            q, debit, received, e0, e1, *amounts = [hex_number(v) for v in fields[1+j*10:1+(j+1)*10]]
            close(math.fsum(amounts), q, *amounts)
            close(debit, q); close(received, q)
            # The source exposes only the final native state for this batch.
            # Check supplied microstep sum against that state; do not invent
            # intermediate energies or run a second heat solver.
            account.observe(q, (e0, e1))
        tick = (i+1)*5
        energies = [math.fsum(a.old[d] for a in accounts[begin:end]) for d in range(2)]
        supplied = float(sum((a.total for a in accounts[begin:end]), Decimal(0)))
        native_row = source.get(tick)
        if native_row is not None:
            for k in range(8):
                block = accounts[k*16:(k+1)*16]
                close(native_row['local_q_j'][k], float(sum((a.total for a in block), Decimal(0))))
                for d in range(2):
                    close(native_row[f'solid{d}_k'][k], math.fsum(a.old[d] for a in block)/6.25)
        rows.append(observation(tick, 6400, energies, [6.25]*2, 300, [0.0]*2,
                                supplied, native_row['source_j'] if native_row else None))
    provenance['root'] = root
    result = _result('physics-shear256-20261020', f'patch-{patch}', provenance,
                     [6.25]*2, [0.0]*2, 6400, rows, accounts, Fraction(2, 5), [packet_id, native_id])
    result['validation']['accepted_packet_records'] = len(lines)*128
    result['validation']['checked_native_observations'] = len(source)
    result['validation']['max_all_columns_energy_residual_j'] = result['validation']['max_native_energy_residual_j']
    result['validation']['max_native_energy_residual_j'] = max(abs(r['balance_residual_j']) for r in rows)
    result['selection'] = dict(patch=patch, columns=[begin, end], x_m=[patch/32, (patch+1)/32])
    return result
