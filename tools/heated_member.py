#!/usr/bin/env python3
"""Durable one-way heated-member experiment; all physics stays in numerical owners."""
import argparse
import copy
from fractions import Fraction
import hashlib
import json
import math
import os
from pathlib import Path
import shutil
import signal
import sys
import tempfile
import electrical_heat as heat

ROOT = Path(__file__).resolve().parents[1]
STRUCT_TOOLS = os.environ.get('CONDUCT_STRUCT_TOOLS')
if STRUCT_TOOLS:
    sys.path.insert(0, str(Path(STRUCT_TOOLS).resolve(strict=True)))
    from ss4.contracts import Refusal
    from ss4.dispatch import Workbench
    from ss4.storage import Workspace
    from ss4.native import identity as structural_identity
    from ss4.engine import host_identity
    from ss9 import history
else:
    class Refusal(ValueError):
        pass


require = heat.require
read = heat.read
decode = heat.decode
encoded = heat.encoded
sha = heat.sha
write_new = heat.write_new
MAX_TOTAL = 16*1024*1024
CASES = ('free', 'restrained')


def contract():
    return sha(Path(__file__).read_bytes()+heat.contract_id().encode('ascii'))


def path_from(base, value):
    require(isinstance(value,str) and value and len(value)<=4000, 'input path')
    p=Path(value)
    return p.absolute() if p.is_absolute() else (Path(base).absolute().parent/p).absolute()


def inputs(spec_path, allowed_root=None):
    raw=read(spec_path); spec=decode(raw)
    heat.keys(spec, 'schema name electrical_manifest_path electrical_manifest_sha256 structural_template_path structural_template_sha256 stress_free_temperature_k expansion_per_k samples magnification')
    require(spec['schema']=='thermal-heated-member-v1', 'heated-member profile')
    require(isinstance(spec['name'],str) and 1<=len(spec['name'])<=95 and all(ord(x)>=32 for x in spec['name']), 'experiment name')
    paths=[path_from(spec_path,spec[k]) for k in ('electrical_manifest_path','structural_template_path')]
    if allowed_root is not None:
        require(all(p.resolve().is_relative_to(Path(allowed_root).resolve()) for p in paths), 'input escapes MCP root')
    external_raw=read(paths[0]); template_raw=read(paths[1])
    require(sha(external_raw)==spec['electrical_manifest_sha256'] and sha(template_raw)==spec['structural_template_sha256'], 'pinned input changed')
    manifest,source,source_path=heat.load_manifest(paths[0],allowed_root)
    prepared=heat.prepare(manifest,source,source_path); scenario=prepared['scenario']; template=decode(template_raw)
    # Existing Structural owner does all actual geometry, material and solve admission.
    require(scenario['axis']=='along_member' and len(scenario['layers'])==1 and 1<=scenario['layers'][0]['cells']<=8, 'one along-member layer,1..8cells required')
    require(template.get('schema')=='structural_sim_spatial_model_v1' and template.get('profile')=='frame_3d', 'spatial frame template required')
    require(len(template.get('nodes',[]))==2 and len(template.get('members',[]))==1 and len(template.get('materials',[]))==len(template.get('sections',[]))==1, 'one straight member/material/section required')
    require(template.get('gravity_m_s2')==[0,0,0] and all(template.get(k)==[] for k in ('panels','loads','connections')), 'initial profile has no mechanical loads,gravity,panels or joints')
    member=template['members'][0]; nodes={n['id']:n for n in template['nodes']}
    a=nodes[member['node_a']]['xyz_m']; b=nodes[member['node_b']]['xyz_m']
    require(a==[0,0,0] and len(b)==3 and b[0]>0 and b[1:]==[0,0], 'positive X member from origin required')
    require(template['supports']==[dict(id='anchor',node=member['node_a'],dof_mask=63)], 'explicit fixed left-end template required')
    require(member['material']==template['materials'][0]['id'] and member['section']==template['sections'][0]['id'], 'material/section binding')
    heat.number(spec['stress_free_temperature_k'],True); heat.number(spec['expansion_per_k'])
    require(0<heat.number(spec['magnification'])<=1000000, 'deformation magnification bound')
    samples=spec['samples']; require(isinstance(samples,list) and 2<=len(samples)<=16 and all(type(n) is int and 0<=n<=scenario['steps'] for n in samples), '2..16 exact stored samples required')
    require(samples==sorted(set(samples)) and samples[0]==0 and samples[-1]==scenario['steps'], 'ordered complete-horizon sample selection required')
    original={str(Path(spec_path).absolute()):sha(raw),str(paths[0]):sha(external_raw),str(paths[1]):sha(template_raw),str(source_path):sha(source)}
    return spec,prepared,template,original,raw,external_raw,template_raw


def files(path):
    out={};total=0
    for p in sorted(Path(path).rglob('*')):
        require(not p.is_symlink(), 'symlink experiment artifact')
        if p.is_file() and p!=Path(path)/'complete.json':
            data=read(p);total+=len(data);out[str(p.relative_to(path))]=sha(data)
    require(1<=len(out)<=160 and total<=MAX_TOTAL, 'experiment resource bound')
    return out


def frozen(path):
    path=Path(path).absolute(); require(path.is_dir() and not path.is_symlink(),'experiment directory required')
    raw=read(path/'complete.json'); seal=decode(raw)
    heat.keys(seal,'schema phase contract originals structural_native structural_host files')
    require(seal['schema']=='thermal-heated-experiment-v1' and seal['phase'] in ('thermal','free','complete'), 'sealed heated experiment required')
    require(isinstance(seal['files'],dict) and files(path)==seal['files'], 'sealed artifact changed or incomplete')
    spec=decode(read(path/'request.json'))
    manifest,prepared,_=heat.bundle(path/'thermal')
    require(decode(read(path/'external-manifest.json'))==manifest, 'external manifest differs from thermal source')
    require(spec['electrical_manifest_sha256']==sha(read(path/'external-manifest.json')) and spec['structural_template_sha256']==sha(read(path/'template.json')), 'request source join')
    if seal['phase']!='thermal':require((path/'thermal/result.json').is_file(),'mechanics require complete thermal history')
    results={}
    for case in CASES:
        case_path=path/case
        if case_path.exists():
            require(STRUCT_TOOLS, 'Select Struct tools with CONDUCT_STRUCT_TOOLS to inspect this mechanical case')
            require(case=='free' or seal['phase']=='complete','unexpected mechanical stage')
            result=history.read(Workspace(case_path),case)
            require(read(case_path/'temperature-history.json')==read(path/'thermal/result.json'), 'mechanical thermal source join')
            template=decode(read(path/'template.json')); expected=copy.deepcopy(template)
            if case=='restrained':expected['supports'].append(dict(id='axial-restraint',node=template['members'][0]['node_b'],dof_mask=1))
            require(decode(read(case_path/'template.json'))==expected,'case support/template binding')
            require(result['receipt']['native']==seal['structural_native'] and result['receipt']['host_sha256']==seal['structural_host'],'structural identity join')
            request=decode(read(case_path/'mapping.json'))
            require(request['samples']==spec['samples'] and request['load_factor']==1, 'mechanical sample/load binding')
            require(request['layers']==[dict(layer_id=prepared['scenario']['layers'][0]['id'],material=template['materials'][0]['id'],section=template['sections'][0]['id'],stress_free_temperature_k=spec['stress_free_temperature_k'],expansion_per_k=spec['expansion_per_k'])], 'mechanical law/reference binding')
            require(read(case_path/'mapping.json')==read(case_path/'thermal_runs'/case/'request.json'),'case mapping request join')
            results[case]=result
    require(set(results)==(set(CASES) if seal['phase']=='complete' else {'free'} if seal['phase']=='free' else set()),'case coverage differs from phase')
    return seal,spec,prepared,results,sha(raw)


def validate_restart(path,binary,structural):
    seal,spec,prepared,results,digest=frozen(path)
    require(seal['contract']==contract(), 'experiment adapter changed; restart refused')
    require(structural_identity(structural)==seal['structural_native'] and host_identity()==seal['structural_host'],'structural source/engine changed; restart refused')
    for p,h in seal['originals'].items():require(sha(read(p))==h,'original input changed/unavailable; restart refused')
    n=heat.Native(binary)
    try:heat.bundle(Path(path)/'thermal',n,True)
    finally:n.close()
    return seal,spec,prepared,results,digest


def mechanical(stage,case,spec,template,binary,structural):
    target=stage/case;target.mkdir()
    model=copy.deepcopy(template)
    if case=='restrained':model['supports'].append(dict(id='axial-restraint',node=model['members'][0]['node_b'],dof_mask=1))
    write_new(target/'template.json',encoded(model));raw=read(stage/'thermal/result.json');write_new(target/'temperature-history.json',raw)
    trace=decode(raw)['payload']['trace']
    mapping=dict(schema='structural_sim_ts9_member_history_v1',request_id=case,model_path='template.json',model_sha256=sha(encoded(model)),result_path='temperature-history.json',result_sha256=sha(raw),engine=trace['engine'],scenario_digest_fnv1a64=trace['scenario_digest_fnv1a64'],assembly_id=trace['spatial']['assembly_id'],axis='along_member',cells=trace['spatial']['cells'],layers=[dict(layer_id=trace['scenario']['layers'][0]['id'],material=model['materials'][0]['id'],section=model['sections'][0]['id'],stress_free_temperature_k=spec['stress_free_temperature_k'],expansion_per_k=spec['expansion_per_k'])],samples=spec['samples'],load_factor=1)
    write_new(target/'mapping.json',encoded(mapping))
    app=Workbench(target,structural,binary)
    return app.execute('run_thermal_history',{'path':'mapping.json'})


def publish(stage,destination,seal):
    seal['files']=files(stage)
    require(not Path(destination).exists(), 'destination occupied')
    Path(destination).mkdir(mode=0o700)
    # A final marker separates accepted stages from interrupted publication.
    for p in sorted(stage.rglob('*')):
        relative=p.relative_to(stage);out=Path(destination)/relative
        if p.is_dir():out.mkdir(mode=0o700)
        else:write_new(out,read(p))
    write_new(Path(destination)/'complete.json',encoded(seal));Workspace.sync(destination)


def run(spec_path,binary,structural,destination,until=None,stop_after='complete',resume=None,allowed_root=None,authored_scenario=None):
    require(STRUCT_TOOLS and structural, 'Select Struct tools and a Struct executable for heated-member runs')
    destination=Path(destination).absolute();require(not destination.exists() and destination.parent.is_dir(),'new destination under existing parent required')
    require(stop_after in ('thermal','free','complete'),'checkpoint boundary')
    if resume:
        if allowed_root is not None:
            candidate=decode(read(Path(resume)/'complete.json'))
            require(all(Path(p).resolve().is_relative_to(Path(allowed_root).resolve()) for p in candidate['originals']), 'original input escapes MCP root')
        old,spec,prepared,results,_=validate_restart(resume,binary,structural)
        template=decode(read(Path(resume)/'template.json'));originals=old['originals'];raw=read(Path(resume)/'request.json');external=read(Path(resume)/'external-manifest.json');template_raw=read(Path(resume)/'template.json')
        native_id=old['structural_native'];host=old['structural_host']
    else:
        spec,prepared,template,originals,raw,external,template_raw=inputs(spec_path,allowed_root)
        native_id=structural_identity(structural);host=host_identity();results={}
    with tempfile.TemporaryDirectory(prefix='.heated-member-',dir=destination.parent) as td:
        stage=Path(td)
        if resume and (Path(resume)/'scenario.json').is_file():
            write_new(stage/'scenario.json',read(Path(resume)/'scenario.json'))
        elif authored_scenario is not None:
            write_new(stage/'scenario.json',encoded(authored_scenario))
        for name,data in [('request.json',raw),('external-manifest.json',external),('template.json',template_raw)]:write_new(stage/name,data)
        if resume:
            completed=decode(read(Path(resume)/'thermal/complete.json'))['completed_steps']
            if completed==prepared['scenario']['steps']:
                require(until is None or until==completed,'cannot rewind accepted thermal state');shutil.copytree(Path(resume)/'thermal',stage/'thermal')
            else:heat.execute(None,binary,stage/'thermal',until,resume=Path(resume)/'thermal')
            for case in results:shutil.copytree(Path(resume)/case,stage/case)
        else:
            # Resolve original relative paths without changing the frozen external manifest.
            external_path=next(p for p,h in originals.items() if h==spec['electrical_manifest_sha256'])
            heat.execute(external_path,binary,stage/'thermal',until)
        completed=decode(read(stage/'thermal/complete.json'))['completed_steps'];phase='thermal'
        if completed==prepared['scenario']['steps'] and stop_after!='thermal':
            for case in CASES:
                if case not in results:results[case]=mechanical(stage,case,spec,template,binary,structural)
                phase='free' if case=='free' else 'complete'
                if stop_after=='free':break
        if results:
            phase='complete' if set(results)==set(CASES) else 'free'
        require(structural_identity(structural)==native_id and host_identity()==host,'structural source changed during experiment')
        for p,h in originals.items():require(sha(read(p))==h,'original input changed during experiment')
        seal=dict(schema='thermal-heated-experiment-v1',phase=phase,contract=contract(),originals=originals,structural_native=native_id,structural_host=host,files={})
        publish(stage,destination,seal)
    return inspect(destination)


def inspect(path):
    seal,spec,prepared,results,ident=frozen(path);path=Path(path).absolute();thermal=decode(read(path/'thermal/checkpoint/assembly.json'))['payload']['trace']
    scenario=thermal['scenario'];cells=thermal['spatial']['cells'];count=len(cells)
    geometry=[dict(cell_id=c['cell_id'],member='pending',begin_m=c['begin_m'],end_m=c['end_m']) for c in cells]
    if results:
        geometry=[{k:m[k] for k in ('cell_id','member','begin_m','end_m')} for m in next(iter(results.values()))['mapping']]
        require([{k:m[k] for k in ('cell_id','begin_m','end_m')} for m in geometry]==[{k:c[k] for k in ('cell_id','begin_m','end_m')} for c in cells], 'owner mapping differs from physical thermal cells')
    for result in results.values():
        require([dict(cell_id=m['cell_id'],member=m['member'],begin_m=m['begin_m'],end_m=m['end_m']) for m in result['mapping']]==geometry, 'linked member/cell map differs')
    rows=[]
    for sample in spec['samples']:
        if sample>=len(thermal['samples']):continue
        values=[float.fromhex(x) for x in thermal['samples'][sample]];initial=[float.fromhex(x) for x in thermal['samples'][0]]
        change=math.fsum(values[count:2*count])-math.fsum(initial[count:2*count]);left=values[2*count];right=-values[3*count];source=values[-2];sink=values[-1]
        time=Fraction(sample*scenario['step_num'],scenario['step_den'])
        row=dict(sample=sample,time_num=time.numerator,time_den=time.denominator,temperature_k=values[:count],source_j=source,stored_change_j=change,boundary_into_j=[left,right],residual_j=change-source+sink-left-right,cases={})
        for case,result in results.items():
            snapshot=next(s for s in result['snapshots'] if s['sample']==sample)
            require((snapshot['time_num'],snapshot['time_den'])==(time.numerator,time.denominator),'linked exact time differs')
            native=snapshot['result'];members={m['id']:m for m in native['members']};nodes={n['id']:n for n in native['nodes']};mapping=result['mapping']
            row['cases'][case]=dict(displacement_m=[nodes[m['node_b']]['displacement'][:3] for m in mapping],axial_force_n=[members[m['member']]['end_forces'][6] for m in mapping],tension_pa=[members[m['member']]['maximum_tension_pa'] for m in mapping],compression_pa=[members[m['member']]['maximum_compression_pa'] for m in mapping],left_reaction_n=nodes[mapping[0]['node_a']]['reaction'][:3],right_reaction_n=nodes[mapping[-1]['node_b']]['reaction'][:3],strain_energy_j=native['strain_energy_j'])
        rows.append(row)
    source=prepared['receipt']
    provenance=dict(electrical_sha256=source['source_sha256'],electrical_plan=source['plan_id'],thermal_result_sha256=sha(read(path/'thermal/result.json')) if (path/'thermal/result.json').exists() else None,thermal_engine=thermal['engine'],structural_binary_sha256=seal['structural_native']['binary_sha256'],structural_host_sha256=seal['structural_host'],request_sha256=sha(read(path/'request.json')),allocation_sha256=sha(read(path/'thermal/receipt.json')),allocated_energy_j=source['allocated_energy_j'],unallocated_energy_j=source['unallocated_dissipation_j'])
    if (path/'scenario.json').is_file():provenance['authored_scenario_sha256']=sha(read(path/'scenario.json'))
    value=dict(schema='thermal-heated-inspection-v1',name=spec['name'],phase=seal['phase'],experiment_sha256=ident,geometry=geometry,area_m2=scenario['area_m2'],magnification=spec['magnification'],stress_free_temperature_k=spec['stress_free_temperature_k'],expansion_per_k=spec['expansion_per_k'],provenance=provenance,samples=rows)
    if (path/'scenario.json').is_file():
        authored=decode(read(path/'scenario.json'));value['authored_sources']=dict(thermal=authored['layer']['source'],mechanical=authored['mechanical_source'])
    require(len(encoded(value))<=60000,'linked inspection exceeds native response bound')
    require(files(path)==seal['files'] and sha(read(path/'complete.json'))==ident, 'experiment changed during inspection')
    return value


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('command',choices=['run','resume','inspect']);p.add_argument('input');p.add_argument('--native');p.add_argument('--structural');p.add_argument('--output');p.add_argument('--until',type=int);p.add_argument('--stop-after',choices=['thermal','free','complete'],default='complete');a=p.parse_args()
    if a.command=='inspect':value=inspect(a.input)
    else:
        require(a.native and a.structural and a.output,'--native,--structural,--output required')
        value=run(a.input,a.native,a.structural,a.output,a.until,a.stop_after,a.input if a.command=='resume' else None)
    print(json.dumps({'ok':True,'inspection':value},allow_nan=False,separators=(',',':')))

if __name__=='__main__':
    def cancelled(signum,frame):raise KeyboardInterrupt('experiment cancelled')
    signal.signal(signal.SIGTERM,cancelled)
    try:main()
    except (ValueError,OSError,KeyError,TypeError,OverflowError,RecursionError,Refusal,KeyboardInterrupt) as exc:
        print(json.dumps({'ok':False,'error':str(exc)},separators=(',',':')));sys.exit(1)
