"""Create-only static inspection artifacts and pinned read-only frozen replay."""
import copy
import csv
import html
import io
import json
import math
from decimal import Decimal, localcontext
from fractions import Fraction
from pathlib import Path
from .common import D, close, decode, heat, member, observation, pinned, read, require, sha


def validate(view):
    require(isinstance(view, dict) and view['schema'] == 'thermal-receiver-inspection-v1', 'inspection schema')
    require(view['native_verified_result'] is False and view['evidence_class'] == 'pinned_external_diagnostic_accounting_checked', 'external evidence class cannot be upgraded')
    require(view['validation']['solver_reexecuted'] is False and view['validation']['physical_accuracy_requalified'] is False, 'unsupported qualification claim')
    profile = view['profile']
    require(profile in ('physics-warm-solid-20261020', 'physics-shear256-20261020'), 'inspection profile')
    capacity, initial = view['capacity_j_k'], view['initial_energy_j']
    require(len(capacity) == len(initial) == 2 and all(type(x) in (int, float) and math.isfinite(x) and x > 0 for x in capacity), 'capacity')
    require(all(type(x) in (int, float) and math.isfinite(x) and x >= 0 for x in initial), 'initial energy')
    rate = heat.integer(view['ticks_per_second'], 1, 1000000)
    rows = view['observations']; require(isinstance(rows, list), 'observations list')
    warm = profile.startswith('physics-warm')
    expected_count,expected_end=(6501,256000) if warm else (641,3200)
    coverage=view.get('coverage')
    partial=coverage is not None and coverage.get('status')=='partial'
    if coverage is not None:
        heat.keys(coverage,'status expected_observations expected_end_tick')
        require(partial and coverage['expected_observations']==expected_count and coverage['expected_end_tick']==expected_end,'partial coverage declaration')
    require((2<=len(rows)<expected_count if partial else len(rows)==expected_count) and rate==(51200 if warm else 6400),'complete history or explicit partial prefix required')
    require(capacity == ([50.0]*2 if warm else [6.25]*2) and view['reference_k'] == 300, 'profile storage contract')
    require(view['heater_off_time'] == ({'num':1,'den':1} if warm else {'num':2,'den':5}), 'heater event time mismatch')
    last = None
    for row in rows:
        tick = heat.integer(row['tick'], 0, 256000)
        time = Fraction(tick, rate)
        require(type(row['time_num']) is int and type(row['time_den']) is int and row['time_den'] > 0
                and (row['time_num'], row['time_den']) == (time.numerator, time.denominator), 'exact observation time mismatch')
        if last is None:
            require(tick == 0 and row['stored_energy_j'] == initial and row['supplied_j'] == 0, 'initial observation mismatch')
        else:
            require(0 < tick-last['tick'] <= (40 if warm else 5), 'gap/non-increasing frozen history')
            if warm:require((tick-last['tick']) % 8 == 0, 'warm receiver microstep cadence mismatch')
            else:require(tick-last['tick'] == 5, 'shear cadence mismatch')
        require(len(row['stored_energy_j']) == 2 and all(type(e) in (int, float) and math.isfinite(e) and e >= 0 for e in row['stored_energy_j']), 'stored energy')
        heat.number(row['supplied_j'])
        expected = observation(tick, rate, row['stored_energy_j'], capacity, 300, initial, row['supplied_j'])
        for key in ('rise_above_reference_k', 'change_from_initial_k', 'absolute_k'):
            require(len(row[key]) == 2, 'cell coverage')
            for actual, wanted in zip(row[key], expected[key]):
                close(actual, wanted)
        close(row['balance_residual_j'], expected['balance_residual_j'], *initial, *row['stored_energy_j'], row['supplied_j'])
        close(expected['balance_residual_j'], 0.0, *initial, *row['stored_energy_j'], row['supplied_j'])
        if last:
            average = (row['supplied_j']-last['supplied_j']) / float(Fraction(tick-last['tick'], rate))
            close(row['interval_average_supplied_w'], average)
        else:require(row['interval_average_supplied_w'] is None, 'initial rate is undefined')
        if row['heater_source_j'] is not None:heat.number(row['heater_source_j'], True)
        last = row
    require(last['tick']<expected_end if partial else last['tick']==expected_end, 'incomplete frozen horizon')
    for key in ('manifest_sha256', 'identity_sha256', 'producer_source_sha256', 'fixture_sha256'):
        heat.digest(view['provenance'][key])
    return copy.deepcopy(view)


def prefix(view, through):
    return _prefix_validated(validate(view), through)


def _prefix_validated(view, through):
    heat.integer(through,1,len(view['observations'])-1)
    if through+1<len(view['observations']):
        warm=view['profile'].startswith('physics-warm')
        view['observations']=view['observations'][:through+1]
        view['coverage']=dict(status='partial',expected_observations=6501 if warm else 641,expected_end_tick=256000 if warm else 3200)
        return validate(view)
    return view


def _encoded(value):
    return (json.dumps(value, indent=2, allow_nan=False) + '\n').encode()


def _csv(view):
    stream = io.StringIO(newline=''); writer = csv.writer(stream)
    writer.writerow(['tick','time_num','time_den','supplied_j','stored_front_j','stored_back_j',
                     'rise_front_k','rise_back_k','change_front_k','change_back_k',
                     'absolute_front_k','absolute_back_k','balance_residual_j','interval_average_supplied_w','heater_source_j'])
    for r in view['observations']:
        writer.writerow([r['tick'],r['time_num'],r['time_den'],r['supplied_j'],*r['stored_energy_j'],
                         *r['rise_above_reference_k'],*r['change_from_initial_k'],*r['absolute_k'],
                         r['balance_residual_j'],r['interval_average_supplied_w'],r['heater_source_j']])
    return stream.getvalue().encode()


def _plot(view, title, series):
    rows = view['observations']; length = len(rows)
    selected = sorted(set([0, length-1] + list(range(0, length, max(1, length//800)))))
    values = [[getter(row) for row in rows] for label, getter in series]
    low = min(min(v) for v in values); high = max(max(v) for v in values)
    if low == high:low, high = (low-1, high+1)
    horizon = rows[-1]['time_num']/rows[-1]['time_den']
    paths = []
    colors = ['#59cbe8','#ffbc75','#b3a4ff']
    for color, (label, getter), v in zip(colors, series, values):
        points = ' '.join(f'{55+680*(rows[i]["time_num"]/rows[i]["time_den"])/horizon:.3f},{30+170*(high-v[i])/(high-low):.3f}' for i in selected)
        paths.append(f'<polyline fill="none" stroke="{color}" stroke-width="2" points="{points}"/>')
    off = view['heater_off_time']['num']/view['heater_off_time']['den']; x = 55+680*off/horizon
    legend = ' · '.join(f'<span style="color:{color}">{html.escape(label)}</span>' for color,(label,getter) in zip(colors,series))
    return f'''<section><h2>{html.escape(title)}</h2><p>{legend}</p><svg viewBox="0 0 780 235" role="img" aria-label="{html.escape(title,quote=True)}">
<path d="M55 20V200H740" fill="none" stroke="#a4acb5"/><line x1="{x}" y1="20" x2="{x}" y2="200" stroke="#95a891" stroke-dasharray="5 4"/>
{''.join(paths)}<text x="5" y="25">{high:.4g}</text><text x="5" y="200">{low:.4g}</text><text x="55" y="225">0 s</text><text x="680" y="225">{horizon:g} s</text></svg>
<p class="note">Dashed: producer heater off at {off:g} s. Plot is a display sample; CSV/JSON retain every reported window.</p></section>'''


def _html(view):
    rows = view['observations']; final = rows[-1]; off = Fraction(view['heater_off_time']['num'],view['heater_off_time']['den'])
    off_rows = [r for r in rows if Fraction(r['time_num'],r['time_den']) >= off]
    at_off = off_rows[0] if off_rows else None
    off_text=(f'Observed interface heat after heater-off: {final["supplied_j"]-at_off["supplied_j"]:.12g} J. Cumulative gas-heater source at off/end: {at_off["heater_source_j"]}/{final["heater_source_j"]} J.' if at_off else 'PARTIAL HISTORY: heater-off has not been observed. No post-off response is inferred.')
    coverage=view.get('coverage',{});coverage_text=f'PARTIAL HISTORY: {len(rows)} of {coverage["expected_observations"]} expected observations.' if coverage else 'Complete recorded profile.'
    energy = _plot(view, 'Supplied energy and cell energy change (J)', [('supplied interface J',lambda r:r['supplied_j']),('front change J',lambda r:r['stored_energy_j'][0]-view['initial_energy_j'][0]),('back change J',lambda r:r['stored_energy_j'][1]-view['initial_energy_j'][1])])
    rise = _plot(view, 'Front energy-derived rise above reference (K)', [('front E/C; independent vertical range',lambda r:r['rise_above_reference_k'][0])])
    rise += _plot(view, 'Back energy-derived rise above reference (K)', [('back E/C; independent vertical range',lambda r:r['rise_above_reference_k'][1])])
    change = _plot(view, 'Change from initial solid state (K)', [('front ΔE/C',lambda r:r['change_from_initial_k'][0]),('back ΔE/C',lambda r:r['change_from_initial_k'][1])])
    selected = sorted(set(list(range(0,len(rows),max(1,len(rows)//20)))+[len(rows)-1] + ([rows.index(at_off)] if at_off is not None else [])))
    table = ''.join('<tr>'+''.join(f'<td>{html.escape(str(value))}</td>' for value in [f'{r["time_num"]}/{r["time_den"]}',f'{r["supplied_j"]:.8g}',f'{r["stored_energy_j"][0]:.8g}',f'{r["stored_energy_j"][1]:.8g}',f'{r["rise_above_reference_k"][0]:.8g}',f'{r["rise_above_reference_k"][1]:.8g}',*r['absolute_k']])+'</tr>' for r in [rows[i] for i in selected])
    limits = ''.join(f'<li>{html.escape(x)}</li>' for x in view['limits'])
    return f'''<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>Thermal receiver history</title>
<style>body{{font:15px system-ui,sans-serif;background:#131b26;color:#e7edf4;max-width:1120px;margin:32px auto;padding:0 20px}}h1{{font-size:28px}}h2{{font-size:19px}}section{{padding:18px;background:#1d2939;margin:16px 0;border-radius:10px}}svg{{width:100%;max-height:290px}}svg text{{fill:#d8e1e9;font:12px system-ui}}p{{line-height:1.5}}.note{{color:#b0c1d2;font-size:13px}}code{{overflow-wrap:anywhere}}table{{width:100%;border-collapse:collapse;font-size:12px}}th,td{{padding:7px;text-align:right;border-bottom:1px solid #445164}}.scroll{{overflow:auto}}a{{color:#69d1f1}}</style>
<h1>Thermal receiver history</h1><p>{html.escape(view['profile'])} · {html.escape(view['case'])}</p>
<p>{coverage_text}</p><section><strong>External diagnostic receipt — accounting checked, not a native Thermal result.</strong>
<p>No solver was run. Source files are pinned by SHA256. These checks do not confer physical accuracy, restart compatibility or feedback admission.</p>
<p>Final supplied: <b>{final['supplied_j']:.12g} J</b> · Front rise: <b>{final['rise_above_reference_k'][0]:.12g} K</b> · Back rise: <b>{final['rise_above_reference_k'][1]:.12g} K</b></p>
<p>Initial cell enthalpies: {view['initial_energy_j']} J at a 300 K enthalpy reference. Full stored enthalpy, compensated rise and signed change remain separate columns in the tables and exports.</p>
<p>Absolute K is derived using reference 300 K and binary64 addition; it can round to 300 K while E/C is nonzero. Rise above reference and change from initial are distinct, particularly for reversal.</p>
<p><a href="history.csv">Full history CSV</a> · <a href="history.json">Full frozen JSON</a> · <a href="manifest.json">Report identity</a></p></section>
{energy}{rise}{change}<section><h2>Source-off readback</h2><p>Producer heater off: {off} s. {off_text} Heater-off and interface-off are distinct; stored gas heat may continue entering the solid.</p></section>
<section class="scroll"><h2>Exact-time samples</h2><table><tr><th>time s (exact)</th><th>supplied J</th><th>front J</th><th>back J</th><th>front E/C K</th><th>back E/C K</th><th>front absolute K</th><th>back absolute K</th></tr>{table}</table></section>
<section><h2>Identity and limits</h2><p>Producer source: <code>{view['provenance']['producer_source_sha256']}</code></p><p>Fixture: <code>{view['provenance']['fixture_sha256']}</code></p><p>Input manifest: <code>{view['provenance']['manifest_sha256']}</code></p><p>Checked packet records: {view['validation']['accepted_packet_records']}; maximum cumulative energy residual for this view: {view['validation']['max_native_energy_residual_j']:.8g} J. All-column maximum (when applicable): {view['validation'].get('max_all_columns_energy_residual_j','not applicable')} J.</p><ul>{limits}</ul></section></html>'''.encode()


def export(view, destination):
    return _export_validated(validate(view), destination)


def _export_validated(view, destination):
    destination = Path(destination).absolute()
    require(not destination.exists(), 'report destination already exists')
    require(all(not p.is_symlink() for p in (destination,*destination.parents)), 'symlink output path')
    # Validate and render entirely before the first output mutation.
    files = {'history.json':_encoded(view),'history.csv':_csv(view),'report.html':_html(view)}
    manifest = dict(schema='thermal-receiver-inspection-files-v1',
                    files={name:sha(raw) for name,raw in files.items()},
                    evidence_class=view['evidence_class'],native_verified_result=False)
    payload = _encoded(manifest)
    destination.mkdir()
    try:
        for name,raw in {**files,'manifest.json':payload}.items():
            with (destination/name).open('xb') as stream:stream.write(raw)
    except BaseException:
        # Only our newly created files; no broad cleanup or existing data.
        for name in (*files,'manifest.json'):
            p=destination/name
            if p.is_file():p.unlink()
        destination.rmdir()
        raise
    return dict(report=str(destination/'report.html'),manifest_sha256=sha(payload),
                observations=len(view['observations']),validation=view['validation'])


def replay(directory, expected_sha):
    directory=Path(directory)
    manifest=decode(pinned(member(directory,'manifest.json'),expected_sha))
    heat.keys(manifest,'schema files evidence_class native_verified_result')
    require(manifest['schema']=='thermal-receiver-inspection-files-v1' and manifest['native_verified_result'] is False
            and manifest['evidence_class']=='pinned_external_diagnostic_accounting_checked', 'frozen report identity')
    require(set(manifest['files'])=={'history.json','history.csv','report.html'},'frozen report files')
    payloads={name:pinned(member(directory,name),digest) for name,digest in manifest['files'].items()}
    return validate(decode(payloads['history.json']))


def export_prefix(directory, expected_sha, through, destination):
    selected = _prefix_validated(replay(directory, expected_sha), through)
    return _export_validated(selected, destination)
