#!/usr/bin/env python3
"""App-owned scenario authoring and matched A/B studies. No numerical equations."""
import copy
from fractions import Fraction
from functools import partial
import json
import os
from pathlib import Path
import signal
import sys
import tempfile
import heated_member as member
import electrical_heat as heat

ROOT = Path(__file__).resolve().parents[1]
require, read, decode, encoded, sha = heat.require, heat.read, heat.decode, heat.encoded, heat.sha
SCHEMA = 'thermal-heated-scenario-v1'
FIELDS = 'schema name assembly_id length_m area_m2 cells step_num step_den steps samples layer ends electrical material section stress_free_temperature_k expansion_per_k magnification mechanical_source'


def example(index):
    heat.integer(index, 0, 2)
    m = decode(read(ROOT/'examples/heated_member_heat.json'))
    t = decode(read(ROOT/'examples/heated_member_model.json'))
    spec = decode(read(ROOT/'examples/heated_member.json'))
    s = m['scenario']; layer = copy.deepcopy(s['layers'][0])
    for key in ('cells', 'thickness_m'): layer.pop(key)
    section = copy.deepcopy(t['sections'][0]); section.pop('area_m2')
    electrical = {k: copy.deepcopy(m[k]) for k in ('source_path','source_sha256','expected_plan_id','allocations')}
    electrical['source_path'] = str((ROOT/'examples'/m['source_path']).absolute())
    ends = copy.deepcopy(s['ends'])
    if index:
        for end in ends: end.update(kind=2, h_w_m2_k=10 if index == 1 else 40)
    return dict(schema=SCHEMA, name=('Insulated electrical heater','Ambient-cooled member','Stronger-cooling member')[index],
                assembly_id=s['assembly_id'], length_m=1.0, area_m2=s['area_m2'], cells=4,
                step_num=s['step_num'], step_den=s['step_den'], steps=s['steps'], samples=spec['samples'],
                layer=layer, ends=ends, electrical=electrical, material=t['materials'][0], section=section,
                stress_free_temperature_k=spec['stress_free_temperature_k'], expansion_per_k=spec['expansion_per_k'],
                magnification=spec['magnification'], mechanical_source='Illustrative elastic values; not calibrated steel')


def normalize(draft, base=None, allowed_root=None):
    heat.keys(draft, FIELDS); d = copy.deepcopy(draft)
    require(d['schema'] == SCHEMA, 'scenario schema')
    for key, limit in [('name',95),('mechanical_source',159)]:
        require(isinstance(d[key],str) and 0 < len(d[key]) <= limit and all(ord(c)>=32 for c in d[key]), key)
    for key in ('length_m','area_m2'): require(0 < heat.number(d[key]) <= 1e6, key)
    heat.number(d['stress_free_temperature_k'],True);heat.number(d['expansion_per_k']);require(0<heat.number(d['magnification'])<=1e6,'magnification bound')
    heat.integer(d['cells'],1,8); heat.integer(d['steps'],1,1000)
    heat.integer(d['step_num'],1,1000000); heat.integer(d['step_den'],1,1000000)
    heat.keys(d['electrical'],'source_path source_sha256 expected_plan_id allocations')
    p = Path(d['electrical']['source_path'])
    if not p.is_absolute():
        require(base is not None, 'relative ledger requires scenario file base')
        p = Path(base).absolute().parent/p
    if allowed_root: require(p.resolve().is_relative_to(Path(allowed_root).resolve()), 'ledger escapes root')
    d['electrical']['source_path'] = str(p.absolute())
    heat.digest(d['electrical']['source_sha256']); heat.digest(d['electrical']['expected_plan_id'])
    require(sha(read(p)) == d['electrical']['source_sha256'], 'accepted ledger changed')
    return d


def compiled(draft, directory, native, allowed_root=None, *, structural=None):
    """Deterministically generate old owner inputs, then ask existing owners to admit them."""
    d = normalize(draft, allowed_root=allowed_root); directory = Path(directory)
    layer = copy.deepcopy(d['layer']); layer.update(cells=d['cells'], thickness_m=d['length_m'])
    scenario = dict(schema='thermal-assembly-v2',name=d['name'],assembly_id=d['assembly_id'],axis='along_member',
                    area_m2=d['area_m2'],step_num=d['step_num'],step_den=d['step_den'],steps=d['steps'],
                    layers=[layer],ends=d['ends'],power_schedule=[dict(end_step=d['steps'],power_w=[0])])
    manifest = dict(schema='thermal-electrical-import-v1', scenario=scenario, **d['electrical'])
    template = decode(read(ROOT/'examples/heated_member_model.json'))
    template['nodes'][1]['xyz_m'][0] = d['length_m']
    template['materials'] = [d['material']]; template['sections'] = [{**d['section'],'area_m2':d['area_m2']}]
    template['members'][0].update(material=d['material']['id'], section=d['section']['id'])
    spec = dict(schema='thermal-heated-member-v1',name=d['name'],electrical_manifest_path='heat.json',
                electrical_manifest_sha256=sha(encoded(manifest)),structural_template_path='model.json',
                structural_template_sha256=sha(encoded(template)),stress_free_temperature_k=d['stress_free_temperature_k'],
                expansion_per_k=d['expansion_per_k'],samples=d['samples'],magnification=d['magnification'])
    for name, value in [('scenario.json',d),('heat.json',manifest),('model.json',template),('request.json',spec)]:
        heat.write_new(directory/name,encoded(value))
    _, prepared, _, _, *_ = member.inputs(directory/'request.json',allowed_root)
    n = heat.Native(native)
    try: n.call('validate', {'scenario':prepared['scenario']})
    finally: n.close()
    if structural:
        require(member.STRUCT_TOOLS, 'Select Struct tools with CONDUCT_STRUCT_TOOLS for mechanical validation')
        from ss4.native import NativeSession
        with NativeSession(Path(structural).resolve(strict=True), directory) as owner:
            owner.call('spatial_validate', dict(path=str(directory/'model.json')))
    return d, prepared, spec


def validate(draft,native,allowed_root=None,*,structural=None):
    # Scratch admission is discarded; durable runs freeze their own generated inputs.
    with tempfile.TemporaryDirectory(prefix='thermal-study-validate-') as td:
        d, prepared, _ = compiled(draft,td,native,structural=structural)
    if allowed_root: normalize(d,allowed_root=allowed_root)
    return d, prepared


def run(draft,native,structural,output,until=None,stop_after='complete',allowed_root=None):
    require(member.STRUCT_TOOLS and structural, 'Select Struct tools and a Struct executable for paired studies')
    output=Path(output).absolute()
    require(not output.exists() and output.parent.is_dir(),'new experiment directory required')
    d=normalize(draft,allowed_root=allowed_root)
    # Keep generated originals beside results for restart, and freeze before launching owners.
    # An incomplete directory is never accepted. No retry/overwrite of an occupied destination.
    with tempfile.TemporaryDirectory(prefix='.study-admit-',dir=output.parent) as td:
        compiled(d,td,native,structural=structural)
    output.mkdir(mode=0o700)
    try:
        compiled(d,output,native,structural=structural)
        result=member.run(output/'request.json',native,structural,output/'experiment',until,stop_after,allowed_root=allowed_root,authored_scenario=d)
        return str(output/'experiment'),result
    except BaseException:
        # Retain bounded failed inputs for diagnosis; no complete marker is fabricated.
        raise


def authored(path):
    p=Path(path).absolute()/'scenario.json'
    return decode(read(p)) if p.is_file() else None


def changes(a,b,prefix=''):
    if isinstance(a,dict) and isinstance(b,dict) and set(a)==set(b):
        return sum((changes(a[k],b[k],prefix+'.'+k if prefix else k) for k in sorted(a)),[])
    if isinstance(a,list) and isinstance(b,list) and len(a)==len(b):
        return sum((changes(x,y,f'{prefix}[{i}]') for i,(x,y) in enumerate(zip(a,b))),[])
    return [] if a==b else [dict(field=prefix,baseline=a,candidate=b)]


def comparison(a_path,b_path):
    a,b=member.inspect(a_path),member.inspect(b_path)
    require(a['phase']==b['phase']=='complete','both cases must be complete')
    seals=[member.frozen(p) for p in (a_path,b_path)]
    sa,sb=[x[2]['scenario'] for x in seals]
    require(a['geometry']==b['geometry'] and a['area_m2']==b['area_m2'],'geometry/cell mapping mismatch')
    require(all(sa[k]==sb[k] for k in ('step_num','step_den','steps','assembly_id','axis')),'exact grid mismatch')
    require([(x['sample'],x['time_num'],x['time_den']) for x in a['samples']]==[(x['sample'],x['time_num'],x['time_den']) for x in b['samples']],'stored time mismatch; no interpolation')
    pa,pb=a['provenance'],b['provenance']
    require(all(pa[k]==pb[k] for k in ('thermal_engine','structural_binary_sha256','structural_host_sha256')),'numerical owner mismatch')
    rows=[]
    def subtract(x,y):
        if isinstance(x,list): return [subtract(i,j) for i,j in zip(x,y)]
        return y-x
    fields=('temperature_k','source_j','stored_change_j','boundary_into_j','residual_j')
    mechanical=('displacement_m','axial_force_n','tension_pa','compression_pa','left_reaction_n','right_reaction_n','strain_energy_j')
    for x,y in zip(a['samples'],b['samples']):
        row={k:x[k] for k in ('sample','time_num','time_den')}
        row.update({k:subtract(x[k],y[k]) for k in fields})
        def summary(v):
            return dict(maximum_temperature_k=max(v['temperature_k']),source_j=v['source_j'],stored_change_j=v['stored_change_j'],boundary_into_j=sum(v['boundary_into_j']),free_tip_m=v['cases']['free']['displacement_m'][-1][0],restrained_reaction_n=v['cases']['restrained']['right_reaction_n'][0],compression_pa=max(v['cases']['restrained']['compression_pa']))
        row['baseline_summary']=summary(x);row['candidate_summary']=summary(y)
        row['cases']={case:{k:subtract(x['cases'][case][k],y['cases'][case][k]) for k in mechanical} for case in member.CASES}
        rows.append(row)
    da={k:decode(read(Path(a_path)/k)) for k in ('request.json','external-manifest.json','template.json')}
    db={k:decode(read(Path(b_path)/k)) for k in ('request.json','external-manifest.json','template.json')}
    # Exclude generated path/hash fields; actual frozen physical inputs are compared.
    for value in (da,db):
        for key in ('electrical_manifest_path','electrical_manifest_sha256','structural_template_path','structural_template_sha256'):value['request.json'].pop(key)
    if authored(a_path) is not None and authored(b_path) is not None:da,db=authored(a_path),authored(b_path)
    temps=[t for doc in (a,b) for row in doc['samples'] for t in row['temperature_k']]
    value=dict(schema='thermal-heated-comparison-v1',sign='candidate-minus-baseline',
               baseline_sha256=a['experiment_sha256'],candidate_sha256=b['experiment_sha256'],
               changes=changes(da,db),geometry=a['geometry'],area_m2=a['area_m2'],
               temperature_scale_k=[min(temps),max(temps)],magnification=a['magnification'],
               baseline_provenance=pa,candidate_provenance=pb,samples=rows)
    require(len(encoded(value))<44000,'comparison bound')
    return value


def export_pair(a,b,path):
    value=comparison(a,b)
    # Self-contained frozen experiment copies: no dependency on original study paths.
    path=Path(path).absolute(); require(not path.exists() and path.parent.is_dir(),'new study destination')
    with tempfile.TemporaryDirectory(prefix='.heated-study-',dir=path.parent) as td:
        stage=Path(td)
        import shutil
        for label,source in [('baseline',a),('candidate',b)]:
            shutil.copytree(source,stage/label)
            # Full accepted experiments include sealed editable scenarios when authored here.
        require(comparison(stage/'baseline',stage/'candidate')==value,'source changed during study export')
        heat.write_new(stage/'comparison.json',encoded(value))
        inventory={str(p.relative_to(stage)):sha(read(p)) for p in stage.rglob('*') if p.is_file()}
        require(sum(p.stat().st_size for p in stage.rglob('*') if p.is_file())<=2*member.MAX_TOTAL,'study resource bound')
        path.mkdir(mode=0o700)
        for p in sorted(stage.rglob('*')):
            out=path/p.relative_to(stage)
            if p.is_dir():out.mkdir(mode=0o700)
            else:heat.write_new(out,read(p))
        heat.write_new(path/'study.json',encoded(dict(schema='thermal-heated-study-v1',files=inventory)))
        member.Workspace.sync(path)
    return value


def replay(path):
    path=Path(path);require(path.is_dir() and not path.is_symlink(),'study directory required');seal=decode(read(path/'study.json'));heat.keys(seal,'schema files')
    require(seal['schema']=='thermal-heated-study-v1','study schema')
    require(not any(p.is_symlink() for p in path.rglob('*')),'study symlink')
    entries=[p for p in path.rglob('*') if p.is_file() and p!=path/'study.json'];require(len(entries)<=323 and sum(p.stat().st_size for p in entries)<=2*member.MAX_TOTAL,'study resource bound')
    inventory={str(p.relative_to(path)):sha(read(p)) for p in entries}
    require(inventory==seal['files'],'study changed/incomplete')
    value=comparison(path/'baseline',path/'candidate')
    # Compare sealed authored documents when present, otherwise frozen physical inputs.
    stored=decode(read(path/'comparison.json'))
    require(value==stored,'comparison differs from frozen owner observations')
    return value


def dispatch(request):
    heat.keys(request,'op args state native structural')
    op,args=request['op'],request['args'];state=copy.deepcopy(request['state'] or {})
    native,structural=request['native'],request['structural']
    validate_draft=partial(validate,structural=structural)
    def arguments(names):heat.keys(args,names)
    if op.startswith('import_'):
        import esp_import
        state=esp_import.dispatch(op,args,state,native,validate_draft,example)
        return dict(ok=True,state=state)
    require('import_review' not in state, 'accept or cancel pending import review first')
    if op=='example':
        arguments('index');state['draft']=example(args['index'])
    elif op=='replace':
        arguments('scenario');state['draft'],_=validate_draft(args['scenario'],native)
    elif op=='clone':
        arguments('name');draft=copy.deepcopy(state['draft']);draft['name']=args['name'];state['draft'],_=validate_draft(draft,native)
    elif op=='validate':
        arguments('');state['draft'],_=validate_draft(state['draft'],native)
    elif op=='save':
        arguments('path');d,_=validate_draft(state['draft'],native);heat.write_new(args['path'],encoded(d))
    elif op=='open':
        arguments('path');draft=normalize(decode(read(args['path'])),args['path']);state['draft'],prepared=validate_draft(draft,native)
        import esp_import
        state['import_info']=esp_import.describe(state['draft'],prepared,read(state['draft']['electrical']['source_path']))
    elif op=='ledger':
        arguments('path');raw=read(args['path']);ledger=heat.ledger(raw);draft=copy.deepcopy(state['draft'])
        draft['electrical'].update(source_path=str(Path(args['path']).absolute()),source_sha256=sha(raw),expected_plan_id=ledger['plan_id'])
        state['draft'],_=validate_draft(draft,native)
    elif op=='run':
        require(set(args)<= {'path','until','stop_after'} and 'path' in args,'run arguments')
        path,_=run(state['draft'],native,structural,args['path'],args.get('until'),args.get('stop_after','complete'))
        state['result']=path;state.pop('comparison',None)
    elif op=='resume':
        require(set(args)<= {'path','output','until','stop_after'} and {'path','output'}<=set(args),'resume arguments')
        member.run(args['path'],native,structural,args['output'],args.get('until'),args.get('stop_after','complete'),resume=args['path'])
        state['result']=str(Path(args['output']).absolute());state.pop('comparison',None)
    elif op=='result':
        arguments('path');member.inspect(args['path']);state['result']=str(Path(args['path']).absolute());state.pop('comparison',None)
    elif op=='keep':
        arguments('');require(member.inspect(state['result'])['phase']=='complete','complete result required');state['baseline']=state['result'];state.pop('comparison',None)
    elif op=='compare':
        arguments('');state['comparison']=comparison(state['baseline'],state['result'])
    elif op=='export':
        arguments('path');state['comparison']=export_pair(state['baseline'],state['result'],args['path'])
    elif op=='replay':
        arguments('path');state['comparison']=replay(args['path']);state['baseline']=str(Path(args['path']).absolute()/'baseline');state['result']=str(Path(args['path']).absolute()/'candidate')
        restored=authored(state['result'])
        if restored is not None:state['draft']=restored
        else:state.pop('draft',None)
    else:raise ValueError('unknown study operation')
    if op in ('example','replace','clone','ledger','replay'):state.pop('import_info',None)
    return dict(ok=True,state=state)


def main():
    # Fixed native bridge: request is a private regular temporary file, never shell text.
    request=decode(read(sys.argv[1]));value=dispatch(request)
    require(len(encoded(value))<62000,'study response bound')
    sys.stdout.buffer.write(encoded(value))

if __name__=='__main__':
    signal.signal(signal.SIGTERM,lambda *_:sys.exit(130))
    try:main()
    except (ValueError,OSError,KeyError,TypeError,OverflowError,RecursionError,member.Refusal) as exc:
        print(json.dumps(dict(ok=False,error=str(exc)),allow_nan=False));sys.exit(1)
