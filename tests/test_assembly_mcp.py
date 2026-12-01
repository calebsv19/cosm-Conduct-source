"""Real MCP stdio protocol and local-socket owner parity, using task-owned sessions."""
import json,os,socket,subprocess,sys,tempfile,time
from pathlib import Path
native=sys.argv[1];root=Path(__file__).resolve().parents[1];checks=0
class MCP:
 def __init__(self,mode,workspace):
  self.process=subprocess.Popen([sys.executable,str(root/'tools/thermal_mcp.py'),*mode,'--root',str(workspace)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
  self.sequence=0
 def request(self,method,params=None,notification=False):
  global checks
  self.sequence+=1;j={'jsonrpc':'2.0','method':method}
  if not notification:j['id']=self.sequence
  if params is not None:j['params']=params
  self.process.stdin.write(json.dumps(j)+'\n');self.process.stdin.flush()
  if notification:return None
  line=self.process.stdout.readline();assert line,(method,self.process.poll());r=json.loads(line);assert r['id']==self.sequence;checks+=1;return r
 def initialize(self):
  assert self.request('tools/list')['error']['code']==-32002
  r=self.request('initialize',{'protocolVersion':'2025-03-26','capabilities':{},'clientInfo':{'name':'thermal_ts8_test','version':'1'}})
  assert r['result']['protocolVersion']=='2025-03-26';self.request('notifications/initialized',notification=True)
 def tool(self,name,args=None,ok=True):
  r=self.request('tools/call',{'name':'thermal_'+name,'arguments':args or {}})['result'];assert r.get('isError',False)==(not ok),r
  text=r['content'][0]['text']
  try:return json.loads(text)
  except json.JSONDecodeError:return text
 def close(self):self.process.stdin.close();assert self.process.wait(timeout=4)==0
with tempfile.TemporaryDirectory(prefix='thermal-ts8-mcp-') as temp:
 workspace=Path(temp)
 for mode in ('headless','socket'):
  server=None;path=workspace/'agent.sock'
  if mode=='socket':
   server=subprocess.Popen([native,'--listen',str(path)],stdout=subprocess.DEVNULL,stderr=subprocess.PIPE,text=True)
   for _ in range(200):
    if path.exists():break
    assert server.poll() is None;time.sleep(.01)
   options=['--socket',str(path)]
  else:options=['--native',native]
  m=MCP(options,workspace);m.initialize();tools=m.request('tools/list')['result']['tools'];assert len(tools)==48 and all(t['inputSchema']['additionalProperties'] is False for t in tools)
  # Read-only external preparation uses this same native validation owner.
  fixture=root/'tests/fixtures/electrical-ledger.json';(workspace/'losses.json').write_bytes(fixture.read_bytes())
  manifest=json.loads((root/'examples/external_heat.json').read_text());manifest['source_path']='losses.json'
  (workspace/'import.json').write_text(json.dumps(manifest));before=m.tool('inspect')
  external=m.tool('external_prepare',{'path':'import.json'});assert external['receipt']['allocated_energy_j']>0
  assert m.tool('inspect')['revision']==before['revision']
  (workspace/'malformed.json').write_text('{}');m.tool('external_prepare',{'path':'malformed.json'},False)
  manifest['source_path']=str(fixture);(workspace/'escape.json').write_text(json.dumps(manifest));m.tool('external_prepare',{'path':'escape.json'},False)
  assert m.request('ping')['result']=={}
  state=m.tool('inspect')['state'];instance=state['instance'];revision=state['revision'];scenario=m.tool('examples',{'index':1})['scenario'];scenario['name']='Agent authored preset';scenario['steps']=20
  assert m.tool('validate',{'scenario':scenario})['scenario']==scenario
  response=m.tool('replace',{'expected_revision':revision,'scenario':scenario});revision=response['revision']
  # Missing/stale metadata and unknown fields refuse without changing accepted model.
  m.tool('replace',{'scenario':scenario},False);m.tool('reset',{'expected_revision':revision-1},False)
  assert m.tool('inspect')['state']['scenario']['name']=='Agent authored preset'
  response=m.tool('scenario_save',{'expected_revision':revision,'path':f'{mode}.json'});revision=response['revision'];assert json.loads((workspace/f'{mode}.json').read_text())==scenario
  m.tool('scenario_save',{'expected_revision':revision,'path':'../outside-ts8.json'},False)
  response=m.tool('step',{'expected_revision':revision,'steps':3});revision=response['revision'];state=m.tool('inspect')['state'];assert state['completed_steps']==3
  response=m.tool('checkpoint_save',{'expected_revision':revision,'path':f'{mode}-checkpoint'});revision=response['revision']
  response=m.tool('run',{'expected_revision':revision});revision=response['revision'];time.sleep(.04);assert m.tool('inspect')['state']['completed_steps']>3
  response=m.tool('pause',{'expected_revision':revision});revision=response['revision'];state=m.tool('inspect')['state']
  if state['completed_steps']<20:response=m.tool('step',{'expected_revision':revision,'steps':20-state['completed_steps']});revision=response['revision']
  response=m.tool('keep_reference',{'expected_revision':revision});revision=response['revision'];assert m.tool('compare')['comparison']['layer_max_delta_k']==[0]
  response=m.tool('result_export',{'expected_revision':revision,'path':f'{mode}-result.json'});revision=response['revision']
  response=m.tool('result_replay',{'expected_revision':revision,'path':f'{mode}-result.json'});revision=response['revision'];assert m.tool('inspect')['state']['replay']
  m.tool('run',{'expected_revision':revision},False)
  # Tool notifications are ignored and cannot mutate state.
  m.request('tools/call',{'name':'thermal_checkpoint_open','arguments':{'expected_revision':revision,'path':f'{mode}-checkpoint'}},True);assert m.tool('inspect')['state']['replay']
  response=m.tool('checkpoint_open',{'expected_revision':revision,'path':f'{mode}-checkpoint'});revision=response['revision'];assert m.tool('inspect')['state']['completed_steps']==3
  # Duplicate keys and malformed JSON refuse; ordinary messages still work.
  m.process.stdin.write('{"jsonrpc":"2.0","id":900,"method":"ping","method":"tools/list"}\n');m.process.stdin.flush();assert json.loads(m.process.stdout.readline())['error']['code']==-32700
  assert m.request('ping')['result']=={}
  m.close()
  if server:
   # Live owner remains independent of the MCP client lifecycle.
   with socket.socket(socket.AF_UNIX,socket.SOCK_STREAM) as client:
    client.connect(str(path));client.sendall(b'{"op":"inspect","args":{},"control_profile":"source"}\n');reply=json.loads(client.recv(65536));assert reply['ok'] and reply['instance']==instance and reply['control_profile']=='source'
   server.terminate();server.wait(timeout=3);assert not path.exists()
print('PASS TS8 MCP:',checks,'protocol/discovery/authoring/revision/root/run/persistence/replay calls across headless and live socket owners')
