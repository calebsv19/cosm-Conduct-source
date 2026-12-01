#!/usr/bin/env python3
"""MCP stdio controls for native Thermal Sim assemblies; no numerical Python implementation."""
import argparse,json,math,os,socket,subprocess,sys
from pathlib import Path
MAX_BYTES=65536

def strict_object(pairs):
    result={}
    for k,v in pairs:
        if k in result:raise ValueError('Duplicate JSON key')
        result[k]=v
    return result

def parse(text):
    return json.loads(text,object_pairs_hook=strict_object,parse_constant=lambda _: (_ for _ in ()).throw(ValueError('Nonfinite JSON')))

def obj(properties,required=None):
    return {'type':'object','properties':properties,'required':list(properties) if required is None else required,'additionalProperties':False}

def num(low,high):return {'type':'number','minimum':low,'maximum':high}
def integer(low,high):return {'type':'integer','minimum':low,'maximum':high}
def string(n):return {'type':'string','minLength':1,'maxLength':n}
LAYER=obj({'id':string(47),'source':string(159),'cells':integer(1,16),'thickness_m':num(1e-6,100),'min_k':num(0,1e6),'max_k':num(0,1e6),'cv_min':num(1e-6,1e12),'cv_max':num(1e-6,1e12),'k_min':num(1e-9,1e6),'k_max':num(1e-9,1e6),'initial_k':num(0,1e6),'power_w':num(-1e9,1e9),'contact_left':num(0,1e10)})
END=obj({'kind':integer(0,2),'temperature_k':num(0,1e6),'h_w_m2_k':num(0,1e9),'contact_m2_k_w':num(0,1e10)})
SCENARIO=obj({'schema':{'const':'thermal-assembly-v1'},'name':string(95),'area_m2':num(1e-8,1e4),'step_num':integer(1,1000000),'step_den':integer(1,1000000),'steps':integer(1,1000),'layers':{'type':'array','minItems':1,'maxItems':4,'items':LAYER},'ends':{'type':'array','minItems':2,'maxItems':2,'items':END}})
V1_SCENARIO=SCENARIO
V2_SCENARIO=obj({**SCENARIO['properties'],'schema':{'const':'thermal-assembly-v2'},'assembly_id':string(47),'axis':{'enum':['along_member','through_thickness','unassigned']},'power_schedule':{'type':'array','minItems':1,'maxItems':8,'items':obj({'end_step':integer(1,1000),'power_w':{'type':'array','minItems':1,'maxItems':4,'items':num(-1e9,1e9)}})}})
SCENARIO={'anyOf':[V1_SCENARIO,V2_SCENARIO]}
REV={'expected_revision':integer(1,9007199254740991)}
SPECS={
 'inspect':(obj({'sample':integer(0,1000)},[]),True,'Inspect scenario, revision, accepted/copied state and source identity. Optional historical sample.'),
 'examples':(obj({'index':integer(0,5)}),True,'Get illustrative layered wall (0), insulated heater (1), or heater to ambient (2), ambient cycle (3), contact cycle (4), member export (5).'),
 'validate':(obj({'scenario':SCENARIO}),True,'Validate and normalize a complete assembly definition without mutation.'),
 'replace':(obj({**REV,'scenario':SCENARIO}),False,'Replace paused assembly with a validated new experiment. Stale revisions refuse.'),
 'step':(obj({**REV,'steps':integer(1,64)}),False,'Atomically advance 1..64 native steps of the paused assembly.'),
 'run':(obj(REV),False,'Start bounded native autoplay; inspect progress or pause. No per-step AI calls.'),
 'pause':(obj(REV),False,'Pause autoplay. Revision tracks commands; completed_steps tracks native progress.'),
 'reset':(obj(REV),False,'Reset paused native model to its initial state; replay cannot resume.'),
 'keep_reference':(obj(REV),False,'Retain this completed trace for scenario or numerical comparison.'),
 'compare':(obj({}),True,'Compare completed compatible traces at exact common physical times.'),
}
for op,description in {
 'scenario_save':'Save editable scenario JSON to a new file.',
 'scenario_open':'Open editable scenario JSON as a new paused experiment.',
 'checkpoint_save':'Save paused native checkpoint plus assembly and history to a NEW directory.',
 'checkpoint_open':'Restore compatible native checkpoint, model and history; refuse mismatches.',
 'result_export':'Export completed trace and compatible reference to a new observations-only JSON file.',
 'result_replay':'Open completed observations read-only; no native resume.'}.items():
    SPECS[op]=(obj({**REV,'path':string(4000)}),False,description)

SPECS['external_prepare']=(obj({'path':string(4000)}),True,'Validate a bounded ESP dissipation import manifest and return a native-admitted detached Thermal cycle plus provenance receipt. Does not replace the human draft or create a coupled experiment; use electrical_heat.py for source-bound execution/restart.')

SPECS['heated_inspect']=(obj({}),True,'Inspect the accepted linked heated-member experiment,selected exact time,cell,case and provenance.')
SPECS['heated_open']=(obj({**REV,'path':string(4000)}),False,'Open a sealed durable heated-member experiment through the native UI/CLI dispatcher. Pending human drafts refuse.')
SPECS['heated_select']=(obj({**REV,'case':{'enum':['free','restrained']},'sample':integer(0,1000),'cell':string(63),'show_provenance':{'type':'boolean'}},['expected_revision']),False,'Select an exact stored time,thermal cell and mechanical case in the linked native inspector. No interpolation or solve.')
for operation in ('heated_run','heated_resume'):
    SPECS[operation]=(obj({**REV,'path':string(4000),'output':string(4000),'until':integer(0,1000),'stop_after':{'enum':['thermal','free','complete']}},['expected_revision','path','output']),False,'Run or resume the bounded one-way experiment in a new directory,then request native linked inspection. Uses configured thermal/structural owners; preserves an accepted artifact if the final view revision is stale.')

# Heated studies share the actual native dispatcher with human controls.
STUDY_LAYER=obj({k:v for k,v in LAYER['properties'].items() if k not in ('cells','thickness_m')})
MATERIAL=obj({'id':string(63),**{k:num(0,1e15) for k in ('youngs_modulus_pa','shear_modulus_pa','poisson_ratio','density_kg_m3','allowable_tension_pa','allowable_compression_pa','allowable_shear_pa')}})
SECTION=obj({'id':string(63),**{k:num(0,1e12) for k in ('iy_m4','iz_m4','torsion_j_m4','extreme_y_m','extreme_z_m','shear_area_y_m2','shear_area_z_m2','torsion_modulus_m3')}})
STUDY=obj({'schema':{'const':'thermal-heated-scenario-v1'},'name':string(95),'assembly_id':string(47),'length_m':num(1e-6,100),'area_m2':num(1e-8,1e4),'cells':integer(1,8),'step_num':integer(1,1000000),'step_den':integer(1,1000000),'steps':integer(1,1000),'samples':{'type':'array','minItems':2,'maxItems':16,'items':integer(0,1000)},'layer':STUDY_LAYER,'ends':{'type':'array','minItems':2,'maxItems':2,'items':END},'electrical':obj({'source_path':string(4000),'source_sha256':string(64),'expected_plan_id':string(64),'allocations':{'type':'array','minItems':1,'maxItems':3,'items':obj({'component_id':string(127),'layer_id':string(47)})}}),'material':MATERIAL,'section':SECTION,'stress_free_temperature_k':num(0,1e6),'expansion_per_k':num(-1,1),'magnification':num(1e-9,1e6),'mechanical_source':string(159)})
SPECS['study_inspect']=(obj({}),True,'Inspect editable heated scenario, local job status, result paths, baseline and matched A/B comparison. Poll while busy; no solve in inspection.')
for op,properties,description in [
 ('example',{'index':integer(0,2)},'Select one of three illustrative heated-member examples: insulated, ambient, stronger cooling.'),
 ('replace',{'scenario':STUDY},'Validate and replace the editable heated scenario using existing numerical owners.'),
 ('clone',{'name':string(95)},'Duplicate the current scenario with an explicit variant name.'),
 ('validate',{},'Validate the current heated scenario and its pinned accepted ESP ledger.'),
 ('save',{'path':string(4000)},'Save the editable scenario to a new JSON path; owner-input hashes are generated.'),
 ('open',{'path':string(4000)},'Open an editable heated scenario, preserving accepted results.'),
 ('ledger',{'path':string(4000)},'Select a new accepted ESP ledger and generate its pinned identity. Does not synthesize electricity.'),
 ('result',{'path':string(4000)},'Select a sealed heated result for comparison.'),
 ('keep',{},'Keep the completed current result as baseline A.'),
 ('compare',{},'Compare compatible complete A/B runs at identical exact grid, geometry and sample times.'),
 ('export',{'path':string(4000)},'Save a new self-contained frozen two-run study with comparison and provenance.'),
 ('replay',{'path':string(4000)},'Validate and reopen a frozen two-run study without solving.'),
 ('cancel',{},'Cancel the active local study worker; inspect its same output before retrying.')]:
    SPECS['study_'+op]=(obj({**REV,**properties}),False,description)
SPECS['study_run']=(obj({**REV,'path':string(4000),'until':integer(0,1000),'stop_after':{'enum':['thermal','free','complete']}},['expected_revision','path']),False,'Start one bounded local heated run in a NEW folder. Poll study_inspect; human and MCP use the same worker.')
SPECS['study_resume']=(obj({**REV,'path':string(4000),'output':string(4000),'until':integer(0,1000),'stop_after':{'enum':['thermal','free','complete']}},['expected_revision','path','output']),False,'Start recovery from a sealed checkpoint into a NEW directory; poll study_inspect.')

SPECS['study_import_esp']=(obj({**REV,'path':string(4000),'source_sha256':string(64)},['expected_revision','path']),False,'Stage unchanged ESP export for human or agent review. Retains prior draft/results; no save or solve.')
SPECS['study_import_select']=(obj({**REV,'component_ids':{'type':'array','minItems':1,'maxItems':3,'uniqueItems':True,'items':string(127)}}),False,'Select supported dissipative components for pending review; supply energy is never deposited.')
for op in ('accept','cancel','restore'):
    SPECS['study_import_'+op]=(obj(REV),False,'Explicit import '+op+'; preserves accepted results and uses native guards.')

REPORT_REV={'expected_report_revision':integer(1,900719925)}
SPECS['report_inspect']=(obj({}),True,'Inspect copied external report selection/provenance/exact times,including explicit partial coverage. Never inspects as a native verified result.')
SPECS['report_open']=(obj({**REPORT_REV,'path':string(4000),'manifest_sha256':string(64)}),False,'Attach a pinned frozen external report. Changes only report view;preserves simulation revision,time,result and draft.')
SPECS['report_example']=(obj({**REPORT_REV,'index':integer(0,3)}),False,'Attach retained report example:ordinary/source-off,tiny,reversal,exchange-off. View-only revision guard.')
SPECS['report_select']=(obj({**REPORT_REV,'sample':integer(0,6500),'cell':integer(0,1),'visible':{'type':'boolean'}},['expected_report_revision']),False,'Select an exact recorded report sample/cell or visibility. No interpolation or simulation mutation.')
SPECS['report_export']=(obj({**REPORT_REV,'path':string(4000),'through_sample':integer(1,6500)},['expected_report_revision','path']),False,'Create a new external report from the selected prefix. Partial coverage remains labeled;no native admission or model mutation.')

def control_target(args):
    marker=Path(__file__).with_name('control_profile.json')
    default=json.loads(marker.read_text())['profile'] if marker.is_file() else 'source'
    profile=getattr(args,'profile',None) or default
    if profile not in ('release','source'):raise ValueError('Invalid control profile')
    runtime=getattr(args,'runtime_root',None) or os.environ.get('THERMAL_CONTROL_RUNTIME_ROOT')
    root=Path(runtime) if runtime else Path('/private/tmp')
    if runtime:
        import stat
        st=root.lstat()
        if not root.is_absolute() or not stat.S_ISDIR(st.st_mode) or st.st_uid!=os.getuid() or st.st_mode&0o077:raise ValueError('Private owned control runtime root required')
    path=str(Path(args.socket).expanduser()) if args.socket else str(root/f'thermal-sim-{profile}-{os.getuid()}.sock') if args.desktop else None
    return profile,path

class Backend:
    def __init__(self,args):
        self.profile,self.path=control_target(args)
        self.root=Path(args.root).expanduser().resolve(strict=True)
        if not self.root.is_dir():raise ValueError('Root must be an existing directory')
        self.proc=None
        self.native_path=str(Path(args.thermal_native or args.native or Path(__file__).resolve().parents[1]/'build/local/bin/thermal_assembly_agent').resolve())
        self.structural_path=str(Path(args.structural or Path(__file__).resolve().parents[1]/'build/optional/bin/structural_sim').resolve())
        if args.native:self.proc=subprocess.Popen([str(Path(args.native).resolve(strict=True))],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True,encoding='utf-8')
        self.instance=None
        response=self.exchange({'op':'inspect','args':{}})
        if not response.get('ok'):raise ValueError('Native inspection refused')
        self.instance=response['instance']
    def exchange(self,request):
        if self.path:request={**request,'control_profile':self.profile}
        encoded=json.dumps(request,allow_nan=False,separators=(',',':')).encode()+b'\n'
        if len(encoded)>MAX_BYTES:raise ValueError('Native request bound')
        if self.path:
            import stat
            st=Path(self.path).lstat()
            if not stat.S_ISSOCK(st.st_mode) or st.st_uid!=os.getuid() or st.st_mode&0o077:raise ValueError('Unowned/unsafe control endpoint')
            with socket.socket(socket.AF_UNIX,socket.SOCK_STREAM) as connection:
                connection.settimeout(5);connection.connect(self.path);connection.sendall(encoded);data=b''
                while b'\n' not in data:
                    chunk=connection.recv(16384)
                    if not chunk:raise ValueError('Disconnected: inspect before retrying an uncertain mutation')
                    data+=chunk
                    if len(data)>MAX_BYTES:raise ValueError('Native response bound')
                response=parse(data.decode('utf-8'))
            if response.get('control_profile')!=self.profile:raise ValueError('Control profile mismatch; refused wrong target')
        else:
            self.proc.stdin.write(encoded.decode());self.proc.stdin.flush();line=self.proc.stdout.readline(MAX_BYTES+1)
            if not line or len(line.encode())>MAX_BYTES:raise ValueError('Native response unavailable/bound; inspect before retrying')
            response=parse(line)
        if self.instance and response.get('instance')!=self.instance:raise ValueError('Session instance changed; reconnect deliberately')
        return response
    def tool(self,name,arguments):
        if not isinstance(name,str) or not name.startswith('thermal_') or name[8:] not in SPECS:raise ValueError('Unknown tool')
        op=name[8:];schema,readonly,_=SPECS[op]
        if not isinstance(arguments,dict) or set(arguments)-set(schema['properties']) or set(schema['required'])-set(arguments):raise ValueError('Invalid arguments')
        arguments=dict(arguments);revision=arguments.pop('expected_revision',None)
        if not readonly and not op.startswith('report_') and (type(revision) is not int or revision<1 or revision>9007199254740991):raise ValueError('expected_revision required')
        if op.startswith('report_') and op!='report_inspect':
            rr=arguments.get('expected_report_revision')
            if type(rr) is not int or not 1<=rr<=900719925:raise ValueError('expected_report_revision required')
        if op=='report_example':
            import receiver_report_attachment as report_bridge
            index=arguments['index']
            if type(index) is not int or not 0<=index<=3:raise ValueError('report example index')
            entry=report_bridge.examples()[index]
            p=(Path(__file__).resolve().parents[1]/'examples'/entry['path']).resolve()
            if not p.is_relative_to(self.root):raise ValueError('Report example escapes configured root')
        if 'path' in arguments:
            path=Path(arguments['path']).expanduser()
            if not path.is_absolute():path=self.root/path
            path=path.resolve()
            if not path.is_relative_to(self.root):raise ValueError('Path escapes configured root')
            arguments['path']=str(path)
        if op.startswith('study_') and op!='study_inspect':
            import heated_study
            current=self.exchange({'op':'study_inspect','args':{}})
            state=current.get('study',{})
            def contained(value):
                p=Path(value).expanduser()
                if not p.is_absolute():p=self.root/p
                p=p.resolve()
                if not p.is_relative_to(self.root):raise ValueError('Study path escapes configured root')
                return str(p)
            if 'output' in arguments:arguments['output']=contained(arguments['output'])
            if op=='study_replace':
                d=dict(arguments['scenario']);d['electrical']=dict(d['electrical']);d['electrical']['source_path']=contained(d['electrical']['source_path'])
                heated_study.normalize(d,allowed_root=self.root);arguments['scenario']=d
            elif op=='study_open':heated_study.normalize(heated_study.decode(heated_study.read(arguments['path'])),arguments['path'],self.root)
            elif op=='study_example':heated_study.normalize(heated_study.example(arguments['index']),allowed_root=self.root)
            elif op in ('study_import_select','study_import_accept'):
                heated_study.normalize(state['import_review']['candidate'],allowed_root=self.root)
            elif op=='study_import_restore' and state.get('previous_draft'):
                heated_study.normalize(state['previous_draft'],allowed_root=self.root)
            elif op=='study_resume':
                seal=heated_study.decode(heated_study.read(Path(arguments['path'])/'complete.json'))
                for source in seal['originals']:contained(source)
            elif op in ('study_run','study_save','study_validate','study_clone','study_ledger'):
                if 'draft' in state:heated_study.normalize(state['draft'],allowed_root=self.root)
            for key in ('baseline','result'):
                if key in state and op in ('study_keep','study_compare','study_export'):contained(state[key])
        if op in ('heated_run','heated_resume'):
            current=self.exchange({'op':'inspect','args':{}})
            if current['revision']!=revision or current['state']['human_draft_pending']:return {'ok':False,'error':'stale_revision_or_human_draft_pending'}
            output=Path(arguments['output']).expanduser()
            if not output.is_absolute():output=self.root/output
            output=output.resolve()
            if not output.is_relative_to(self.root):raise ValueError('Output escapes configured root')
            import heated_member
            try:heated_member.run(arguments['path'],self.native_path,self.structural_path,output,arguments.get('until'),arguments.get('stop_after','complete'),arguments['path'] if op=='heated_resume' else None,self.root)
            except heated_member.Refusal as exc:raise ValueError(str(exc)) from exc
            response=self.exchange({'op':'heated_open','args':{'path':str(output)},'instance':self.instance,'revision':revision})
            response['experiment']=str(output);response['sealed_experiment_created']=True
            return response
        if op=='external_prepare':
            from electrical_heat import load_manifest, prepare
            manifest,source,source_path=load_manifest(arguments['path'], self.root)
            if not source_path.resolve().is_relative_to(self.root):raise ValueError('Source escapes configured root')
            value=prepare(manifest,source,source_path)
            require_response=self.exchange({'op':'validate','args':{'scenario':value['scenario']}})
            if not require_response.get('ok'):return require_response
            return {'ok':True,**value}
        request={'op':op,'args':arguments,'instance':self.instance}
        if revision is not None:request['revision']=revision
        if op=='compare':request['revision']=self.exchange({'op':'inspect','args':{}})['revision']
        return self.exchange(request)
    def close(self):
        if self.proc:
            self.proc.stdin.close()
            try:self.proc.wait(timeout=3)
            except subprocess.TimeoutExpired:self.proc.terminate();self.proc.wait(timeout=3)

def serve(backend):
    started=ready=False
    def error(ident,code,message):return {'jsonrpc':'2.0','id':ident,'error':{'code':code,'message':message}}
    def handle(message):
        nonlocal started,ready
        if not isinstance(message,dict) or set(message)-{'jsonrpc','id','method','params'} or message.get('jsonrpc')!='2.0' or not isinstance(message.get('method'),str):return error(None,-32600,'Invalid request')
        ident=message.get('id');method=message['method'];params=message.get('params',{})
        if 'id' not in message:
            if method=='notifications/initialized' and started and params=={}:ready=True
            return None
        if type(ident) not in (str,int):return error(None,-32600,'Invalid request id')
        if method=='initialize':
            if started or not isinstance(params,dict) or set(params)!={'protocolVersion','clientInfo','capabilities'} or not isinstance(params['protocolVersion'],str) or not isinstance(params['clientInfo'],dict) or not isinstance(params['capabilities'],dict):return error(ident,-32602,'Invalid initialize')
            started=True;result={'protocolVersion':'2025-03-26','capabilities':{'tools':{'listChanged':False}},'serverInfo':{'name':'thermal_sim_assembly','version':'0.1.0'}}
        elif method=='ping':result={}
        elif not ready:return error(ident,-32002,'Initialize and initialized notification required')
        elif method=='tools/list':
            if params!={}:return error(ident,-32602,'Invalid tools/list params')
            result={'tools':[{'name':'thermal_'+op,'description':description,'inputSchema':schema,'annotations':{'readOnlyHint':readonly,'destructiveHint':False,'openWorldHint':False}} for op,(schema,readonly,description) in SPECS.items()]}
        elif method=='tools/call':
            if not isinstance(params,dict) or set(params)-{'name','arguments'} or 'name' not in params:return error(ident,-32602,'Invalid tool call')
            try:
                value=backend.tool(params['name'],params.get('arguments',{}));result={'content':[{'type':'text','text':json.dumps(value,allow_nan=False)}],'isError':not value.get('ok',False)}
            except (ValueError,TypeError,OSError,KeyError,OverflowError,RecursionError) as exc:result={'content':[{'type':'text','text':str(exc)}],'isError':True}
        else:return error(ident,-32601,'Method not found')
        return {'jsonrpc':'2.0','id':ident,'result':result}
    while True:
        line=sys.stdin.buffer.readline(MAX_BYTES+1)
        if not line:break
        try:
            if len(line)>MAX_BYTES or not line.endswith(b'\n'):
                while line and not line.endswith(b'\n'):line=sys.stdin.buffer.readline(MAX_BYTES+1)
                raise ValueError('Request bound')
            message=parse(line.decode('utf-8'))
            response=[value for item in message if (value:=handle(item)) is not None] if isinstance(message,list) and message else handle(message)
        except (ValueError,UnicodeError,RecursionError):response=error(None,-32700,'Parse error or input bound')
        if response is not None and response!=[]:print(json.dumps(response,allow_nan=False,separators=(',',':')),flush=True)

def main():
    parser=argparse.ArgumentParser(description=__doc__);target=parser.add_mutually_exclusive_group(required=True);target.add_argument('--native');target.add_argument('--socket');target.add_argument('--desktop',action='store_true');parser.add_argument('--profile',choices=['release','source']);parser.add_argument('--runtime-root');parser.add_argument('--thermal-native');parser.add_argument('--structural');parser.add_argument('--root',required=True);args=parser.parse_args()
    backend=Backend(args)
    try:serve(backend)
    finally:backend.close()
if __name__=='__main__':main()
