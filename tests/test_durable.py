"""Independent checkpoint parsing, split recovery and refusal/no-write proof."""
from pathlib import Path
import fcntl,json,os,subprocess,sys,tempfile
binary=str(Path(sys.argv[1]).resolve());fault_binary=str(Path(sys.argv[2]).resolve());checks=0

def call(args,ok=True,exe=binary):
    global checks
    p=subprocess.run([exe,*map(str,args)],capture_output=True,text=True,timeout=30);checks+=1
    assert (p.returncode==0)==ok,(args,p.returncode,p.stdout,p.stderr)
    if not ok:assert not p.stdout,(args,p.stdout)
    return p

def inspect(run):
    return dict(line.split('=',1) for line in call(['--experiment-inspect',run]).stdout.splitlines())

def fingerprint(path):return path.read_bytes()
def rechecksum(data):
    body=data.rsplit(b'checksum ',1)[0];h=14695981039346656037
    for x in body:h=((h^x)*1099511628211)&((1<<64)-1)
    return body+f'checksum {h:016x}\n'.encode()

def equivalent(a,b):
    # Different independent-run domains deliberately distinguish identities.
    assert {k:v for k,v in a.items() if k!='domain'}=={k:v for k,v in b.items() if k!='domain'}

with tempfile.TemporaryDirectory(prefix='thermal-ts4-qualified-',dir='/private/tmp') as raw:
    root=Path(raw);model=root/'model.rod'
    fixture=Path('tests/fixtures/material_contact.rod').read_text().replace('2 1 1 100','2 1 0.1 20')
    model.write_text(fixture)
    whole=root/'whole';split=root/'split'
    call(['--experiment-create',model,whole,101,1,10]);call(['--experiment-create',model,split,102,1,10])
    call(['--experiment-run',whole,20]);call(['--experiment-run',split,7])
    before=fingerprint(split/'checkpoint.txt');i=inspect(split)
    assert i['completed_steps']=='7' and i['ticks']=='7' and i['ticks_per_second']=='10' and i['time_seconds']=='7/10'
    assert before==fingerprint(split/'checkpoint.txt')
    model.write_text('original input is no longer needed')
    call(['--experiment-run',split,20]);equivalent(inspect(whole),inspect(split))
    final=fingerprint(split/'checkpoint.txt');call(['--experiment-run',split,20]);assert final==fingerprint(split/'checkpoint.txt')
    call(['--experiment-run',split,19],False);call(['--experiment-run',split,21],False);assert final==fingerprint(split/'checkpoint.txt')
    # Crashes before publication keep prior state; after publication restores next step.
    model.write_text(fixture)
    for mode in (1,2):
        run=root/f'crash-{mode}';call(['--experiment-create',model,run,200+mode,1,10])
        p=call([run,20,mode],False,exe=fault_binary);assert p.returncode==75
        snap=inspect(run);assert int(snap['completed_steps'])==(0 if mode==1 else 1)
        call(['--experiment-run',run,20]);equivalent(inspect(whole),inspect(run))
    # A third-second clock cannot accumulate decimal time drift.
    thirds=root/'thirds';model.write_text(fixture.replace('0.1 20','0.3333333333333333 3'))
    call(['--experiment-create',model,thirds,301,1,3]);call(['--experiment-run',thirds,3])
    snap=inspect(thirds);assert snap['ticks']=='3' and snap['ticks_per_second']=='3' and snap['time_seconds']=='1/1'
    # Unsupported profiles/cadences refuse before creating directories.
    model.write_text(Path('tests/fixtures/layered_wall.rod').read_text())
    invalid=root/'unsupported';call(['--experiment-create',model,invalid,1,1,10],False);assert not invalid.exists()
    model.write_text(fixture)
    for domain,num,den in ((0,1,10),(1,0,1),(1,1,0),(1,1,11),(1,1,1000000001),(1,18446744073709551615,1)):
        path=root/f'invalid-{checks}';call(['--experiment-create',model,path,domain,num,den],False);assert not path.exists()
    destination_before=fingerprint(whole/'checkpoint.txt')
    call(['--experiment-create',model,whole,9,1,10],False);assert fingerprint(whole/'checkpoint.txt')==destination_before
    # Readers/writers cannot enter a currently exclusively locked experiment.
    with (whole/'.lock').open('r+') as locked:
        fcntl.flock(locked,fcntl.LOCK_EX|fcntl.LOCK_NB)
        original=fingerprint(whole/'checkpoint.txt')
        call(['--experiment-inspect',whole],False);call(['--experiment-run',whole,20],False)
        assert fingerprint(whole/'checkpoint.txt')==original
    # Corruption, unsupported wire profiles, wrong engine/domain/budget refuse without repair.
    target=whole/'checkpoint.txt';good=target.read_bytes()
    variants=[good[:-1],good+b'extra\n',good.replace(b'cell-energy-j-v1',b'cell-energy-w-v1'),
              rechecksum(good.replace(b'material-rod-v1',b'unknown-rod-v1')),
              rechecksum(good.replace(b'clock 101 ',b'clock 999 ')),
              rechecksum(good.replace(b'budget 0x0p+0',b'budget 0x1p+0'))]
    engine=inspect(whole)['engine'].encode();variants.append(rechecksum(good.replace(engine,b'0'*64)))
    for data in variants:
        target.write_bytes(data);call(['--experiment-inspect',whole],False);call(['--experiment-run',whole,20],False);assert target.read_bytes()==data
    target.write_bytes(good)
    frozen=whole/'model.rod';original=frozen.read_bytes();frozen.write_bytes(original.replace(b'350',b'351'))
    call(['--experiment-run',whole,20],False);assert target.read_bytes()==good;frozen.write_bytes(original)
    # Symlinked checkpoint never gets followed or replaced.
    target.unlink();target.symlink_to(split/'checkpoint.txt');saved=fingerprint(split/'checkpoint.txt')
    call(['--experiment-run',whole,20],False);assert target.is_symlink() and fingerprint(split/'checkpoint.txt')==saved
    target.unlink();target.write_bytes(good)
    # A numerically invalid step leaves the accepted checkpoint at time zero.
    bad_model=root/'bad-step.rod';bad_model.write_text('thermal-material-rod-v1 1 1 1 1 insulated 0 insulated 0\n1 250 450 2 6 1 3 300 -1000000000000 0\nright_contact 0\n')
    bad_run=root/'bad-run';call(['--experiment-create',bad_model,bad_run,401,1,1]);saved=fingerprint(bad_run/'checkpoint.txt')
    call(['--experiment-run',bad_run,1],False);assert fingerprint(bad_run/'checkpoint.txt')==saved
    engine=inspect(split)['engine']
    report={'cli_checks':checks,'split_at_step':7,'final_steps':20,'exact_final_time':'2/1',
            'before_publish_restored_steps':0,'after_publish_restored_steps':1,'state_budget_comparison':'bit-identical hex strings',
            'third_second_terminal_time':'1/1','engine':engine}
    if os.environ.get('THERMAL_DURABLE_REPORT'):Path(os.environ['THERMAL_DURABLE_REPORT']).write_text(json.dumps(report,indent=2)+'\n')
    print('PASS durable '+json.dumps(report))
