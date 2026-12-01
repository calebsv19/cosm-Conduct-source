#!/usr/bin/env python3
"""Real guided ESP admission, explicit acceptance and source-bound Thermal-only recovery."""
import argparse,copy,json,os,subprocess,sys,time
from fractions import Fraction
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import heated_study as study
import heated_member as member
import electrical_heat as heat
import esp_import
checks=0

def check(value,reason):
    global checks
    if not value: raise AssertionError(reason)
    checks+=1

def refuses(fn):
    try: fn()
    except (ValueError,OSError,KeyError,member.Refusal): check(True,'refused');return
    raise AssertionError('expected refusal')

def main():
    p=argparse.ArgumentParser();p.add_argument('--native',required=True);p.add_argument('--structural',required=True);p.add_argument('--output',required=True);a=p.parse_args()
    out=Path(a.output).absolute();out.mkdir();source=ROOT/'tests/fixtures/esp-native-default.json';raw=heat.read(source)
    original=study.example(0);review=esp_import.review(source,original,a.native,study.validate)
    d=review['candidate'];check(Fraction(d['step_num']*d['steps'],d['step_den'])==Fraction(10000003,1000000),'exact horizon')
    check((d['steps'],d['step_num'],d['step_den'])==(13,769231,1000000),'deterministic nearest exact grid')
    check(d['layer']==original['layer'] and d['ends']==original['ends'] and d['material']==original['material'],'explicit inherited properties')
    check(review['receipt']['source_sha256']==heat.sha(raw),'unaltered source')
    ids=[c['id'] for c in review['components']];load=[c['id'] for c in review['components'] if c['kind']=='load_resistor']
    one=esp_import.review(source,original,a.native,study.validate,selected=load)
    check(one['receipt']['allocated_energy_j']<review['receipt']['allocated_energy_j'],'allocation has physical effect')
    heat.close(review['receipt']['allocated_energy_j']+review['receipt']['unallocated_dissipation_j'],review['receipt']['total_dissipation_j']);check(True,'budget')
    check(review['receipt']['source_supply_energy_j']>review['receipt']['allocated_energy_j'],'supply not deposited')
    for bad in ([],[ids[0],ids[0]],['rail.source.ideal_source'],['rail.source.source_resistance']):
        refuses(lambda:esp_import.review(source,original,a.native,study.validate,selected=bad))
    refuses(lambda:esp_import.review(source,original,a.native,study.validate,'0'*64))
    refuses(lambda:esp_import.grid(1000003,original))
    check(esp_import.grid(10000000,original)==(100,Fraction(1,10)),'matching grid preserved')
    # Source corruption remains a strict producer-identity refusal; no repair/re-hashing.
    broken=heat.decode(raw);broken['ledger']['plan_id']='0'*64;heat.write_new(out/'bad.json',heat.encoded(broken))
    refuses(lambda:esp_import.review(out/'bad.json',original,a.native,study.validate))
    n=heat.Native(a.native)
    try:
        n.call('study_example',{'index':0});before=n.call('study_inspect')['study']['draft']
        n.call('study_import_esp',{'path':str(source),'source_sha256':heat.sha(raw)})
        state=n.call('study_inspect')['study'];check(state['draft']==before,'review preserves current draft')
        refuses(lambda:n.call('study_example',{'index':1}))
        refuses(lambda:n.call('study_import_select',{'component_ids':[ids[0],ids[0]]}))
        n.call('study_import_select',{'component_ids':load});check(n.call('study_inspect')['study']['import_review']['receipt']['allocations']==one['receipt']['allocations'],'native selection parity')
        n.call('study_import_cancel');check(n.call('study_inspect')['study']['draft']==before,'cancel preserves draft')
        n.call('study_import_esp',{'path':str(source)});n.call('study_import_accept');state=n.call('study_inspect')['study'];check(state['draft']==d,'explicit acceptance')
        n.call('study_save',{'path':str(out/'scenario.json')});refuses(lambda:n.call('study_save',{'path':str(out/'scenario.json')}))
        n.call('study_import_restore');check(n.call('study_inspect')['study']['draft']==before,'prior scenario restored')
        n.call('study_open',{'path':str(out/'scenario.json')});check(n.call('study_inspect')['study']['draft']==d,'saved import reopens')
        n.call('study_run',{'path':str(out/'thermal'),'stop_after':'thermal'})
        deadline=time.monotonic()+60
        while True:
            state=n.call('study_inspect')['study']
            if not state['busy']:break
            check(time.monotonic()<deadline,'worker deadline');time.sleep(.03)
        check('result' in state,state['message']);result=member.inspect(state['result']);check(result['phase']=='thermal','thermal-only boundary')
        n.call('heated_open',{'path':state['result']});check(n.call('heated_inspect')['heated']['document']['samples']==result['samples'],'frozen thermal-stage inspector preserves exact binary64 samples')
        for row in result['samples']:
            heat.close(row['stored_change_j'],row['source_j']+sum(row['boundary_into_j']));check(True,'energy conservation')
        part,_=study.run(d,a.native,a.structural,out/'partial',until=4,stop_after='thermal')
        recovered=member.run(part,a.native,a.structural,out/'recovered',resume=part,stop_after='thermal')
        check(recovered['samples']==result['samples'],'bit-exact split recovery')
    finally:n.close()
    # Actual launcher uses guarded socket, never a second solve/session.
    sock=out/'test.sock';proc=subprocess.Popen([a.native,'--listen',str(sock)],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    try:
        deadline=time.monotonic()+3
        while not sock.exists():check(time.monotonic()<deadline,'socket deadline');time.sleep(.02)
        cmd=[sys.executable,str(ROOT/'tools/open_esp_export.py'),'--export',str(source),'--source-sha256',heat.sha(raw),'--socket',str(sock),'--no-launch']
        t=time.monotonic();v=json.loads(subprocess.check_output(cmd));check(v['status']=='review_ready' and time.monotonic()-t<7.5,'bounded launcher review')
        check(v['grid']['steps']==13 and v['budget']['allocated_energy_j']==review['receipt']['allocated_energy_j'],'launcher readback')
        refused=subprocess.run(cmd,capture_output=True);check(refused.returncode!=0 and json.loads(refused.stdout)['status']=='refused','no repeated import mutation')
    finally:proc.terminate();proc.wait()
    # Actual JSON-RPC tool discovery and root-constrained mutation.
    proc=subprocess.Popen([sys.executable,str(ROOT/'tools/thermal_mcp.py'),'--native',a.native,'--root',str(ROOT),'--structural',a.structural],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
    serial=0
    def rpc(method,params):
        nonlocal serial
        serial+=1;proc.stdin.write(json.dumps(dict(jsonrpc='2.0',id=serial,method=method,params=params))+'\n');proc.stdin.flush();return json.loads(proc.stdout.readline())['result']
    try:
        rpc('initialize',dict(protocolVersion='2024-11-05',clientInfo=dict(name='guided-test',version='1'),capabilities={}))
        proc.stdin.write(json.dumps(dict(jsonrpc='2.0',method='notifications/initialized',params={}))+'\n');proc.stdin.flush()
        names=[v['name'] for v in rpc('tools/list',{})['tools']];check(all('thermal_study_import_'+op in names for op in ('esp','select','accept','cancel','restore')),'actual MCP discovery')
        def tool(name,args):
            reply=rpc('tools/call',dict(name='thermal_'+name,arguments=args));return json.loads(reply['content'][0]['text'])
        state=tool('inspect',{});rev=state['revision'];v=tool('study_import_esp',dict(expected_revision=rev,path=str(source)));check(v['ok'],'actual MCP review')
        stale=tool('study_import_accept',dict(expected_revision=rev));check(not stale['ok'],'stale revision refusal')
        state=tool('inspect',{});v=tool('study_import_accept',dict(expected_revision=state['revision']));check(v['ok'],'actual MCP explicit acceptance')
    finally:proc.stdin.close();proc.wait(timeout=5)
    check(heat.read(source)==raw,'raw producer bytes preserved')
    report=dict(status='pass',checks=checks,exact_horizon_us=10000003,grid={k:d[k] for k in ('steps','step_num','step_den')},budget={k:review['receipt'][k] for k in ('allocated_energy_j','unallocated_dissipation_j','source_supply_energy_j','total_dissipation_j')},stop='before feedback')
    (out/'qualification.json').write_bytes(heat.encoded(report));print(json.dumps(report))
if __name__=='__main__':main()
