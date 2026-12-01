#!/usr/bin/env python3
"""Bounded bridge to the existing validated frozen report reader; no session/solver IO."""
import json,sys
from pathlib import Path
import electrical_heat as heat
from receiver_history import report
ROOT=Path(__file__).resolve().parents[1]

def examples():
    catalog=ROOT/'examples/receiver_report_attachment.json'
    heat.require(catalog.is_file(), 'Receiver report examples are unavailable in this source snapshot')
    value=heat.decode(heat.read(catalog))
    heat.require(isinstance(value,list) and len(value)==4,'example catalog')
    return value

def document(path,digest):
    path=Path(path).absolute()
    if path.name=='manifest.json':path=path.parent
    if digest=='human-selected':digest=heat.sha(heat.read(path/'manifest.json'))
    value=report.replay(path,digest)
    rows=value['observations'];coverage=value.get('coverage')
    return dict(schema='thermal-native-report-view-v1',evidence_class='external',native_verified_result=False,
      path=str(path),manifest_sha256=digest,profile=value['profile'],case=value['case'],
      reference_k=value['reference_k'],capacity_j_k=value['capacity_j_k'],initial_energy_j=value['initial_energy_j'],
      provenance=value['provenance'],coverage=coverage or dict(status='complete',expected_observations=len(rows),expected_end_tick=rows[-1]['tick']),
      heater_off_time=value['heater_off_time'],
      rows=[[r['tick'],r['time_num'],r['time_den'],r['supplied_j'],*r['stored_energy_j'],*r['rise_above_reference_k'],*r['change_from_initial_k'],*r['absolute_k'],r['heater_source_j']] for r in rows])

def main():
    op=sys.argv[1]
    if op=='example':
        index=int(sys.argv[2]);heat.integer(index,0,3);entry=examples()[index]
        return document(ROOT/'examples'/entry['path'],entry['sha256'])
    if op=='open':return document(sys.argv[2],sys.argv[3])
    if op=='export':
        return report.export_prefix(sys.argv[2],sys.argv[3],int(sys.argv[5]),sys.argv[4])
    raise ValueError('unsupported report operation')

if __name__=='__main__':
    try:print(json.dumps(main(),allow_nan=False,separators=(',',':')))
    except (ValueError,KeyError,OSError,TypeError,IndexError,EOFError,OverflowError):sys.exit(2)
