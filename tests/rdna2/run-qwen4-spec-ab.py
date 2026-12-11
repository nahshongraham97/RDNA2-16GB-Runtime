"""Qwen4-only component preparation; GPU execution requires explicit --execute.

No all-model sweep, MCP execution, archive/restart/compaction probes or import-time work.
"""
import argparse, copy, hashlib, json, os, socket, subprocess, sys, time
import urllib.parse, urllib.request, urllib.error
from pathlib import Path
import psutil
from qwen4_spec_support import RuntimeGuard, RESERVE, IO_WORKSPACE, dump, stream_request

ROOT = Path(__file__).resolve().parents[2]
EVIDENCE = Path(r'D:\Codex\work\RDNA2-16GB-Runtime\evidence\phase1-20261210')
MODEL = 'Qwen4-35B-A3B-10GB-REAP25-UD-Q4_K_XL.gguf'
DATASET_REVISION = '9a5e0b3efca111030a2c0fbaa05180d33f06d0d4'
R2_ENV = EVIDENCE/'release-v0.2.3-prepared-r2/RDNA2-16GB-Windows-HIP-gfx1030-v0.2.3/config/runtime-env.json'

def load(path): return json.loads(Path(path).read_bytes())
def digest(path):
    value=hashlib.sha256()
    with Path(path).open('rb') as stream:
        for block in iter(lambda:stream.read(64*1024),b''):value.update(block)
    return value.hexdigest()
def bytes_json(value): return json.dumps(value, ensure_ascii=False, separators=(',', ':')).encode()

def official_rows(out, download):
    target = out/'speed-bench-selected.private.json'
    if target.is_file():
        data = load(target)
        if data['revision'] != DATASET_REVISION: raise ValueError('Dataset revision differs')
        return data
    if not download: raise ValueError('Run --prepare-only --download-data once to obtain the small official samples')
    rows = []
    for offset in (0, 512, 1024):
        query = urllib.parse.urlencode(dict(dataset='nvidia/SPEED-Bench', config='throughput_1k', split='test', offset=offset, length=1))
        url = 'https://datasets-server.huggingface.co/rows?'+query
        with urllib.request.urlopen(url, timeout=30) as response:
            raw = response.read(2*1024*1024+1)
            if len(raw)>2*1024*1024: raise ValueError('Official sample response exceeds bounded size')
            if response.headers.get('x-revision') != DATASET_REVISION: raise ValueError('Official API revision changed; do not silently substitute data')
        value = json.loads(raw)
        row = value['rows'][0]
        rows.append(dict(row_index=row['row_idx'], row=row['row'], source_url=url, response_sha256=hashlib.sha256(raw).hexdigest()))
    data = dict(schema=1, dataset='nvidia/SPEED-Bench', revision=DATASET_REVISION, config='throughput_1k', split='test',
                scope='Three authentic official rows; focused component sample, not the complete SPEED-Bench benchmark.', rows=rows)
    dump(target, data)
    return data

def prepare(args):
    out = args.output_root.resolve()
    if out.drive.upper() != 'D:': raise ValueError('Working data must stay on D:')
    out.mkdir(parents=True, exist_ok=True)
    preset = next(x for x in load(args.preset_catalog)['models'] if x['model_id']==MODEL)
    flags = preset['ini']
    expected = {'c':'500000','n-gpu-layers':'99','np':'1','b':'512','ub':'64','threads':'8','threads-batch':'8',
                'cache-type-k':'q8_0','cache-type-v':'q8_0','lazy-mode':'on','load-mode':'dio','n-predict':'32768'}
    if any(flags.get(k)!=v for k,v in expected.items()): raise ValueError('Saved Qwen4 preset changed; review before testing')
    base = load(args.canonical_request)
    if len(base.get('tools',[]))!=134: raise ValueError('Expected the unchanged full134-tool setup')
    if len({x['function']['name'] for x in base['tools']})!=134: raise ValueError('Duplicate advertised function names')
    if not base.get('messages') or base['messages'][0]['role']!='system': raise ValueError('Missing canonical system/persona/skills')
    base.update(preset['request']);base['model']=MODEL;base['stream']=True;base['stream_options']={'include_usage':True};base['cache_prompt']=True
    if base['temperature']!=0.4 or base['max_tokens']!=32768 or base['top_k']!=20 or base['min_p']!=0: raise ValueError('Canonical samplers changed')
    data = official_rows(out, args.download_data)
    cases=[]
    for i, sample in enumerate(data['rows']):
        payload=copy.deepcopy(base)
        while payload['messages'] and payload['messages'][-1]['role']=='user':payload['messages'].pop()
        turns=sample['row']['turns']
        if not turns or not isinstance(turns[0],str):raise ValueError('Official row lacks an initial textual turn')
        payload['messages'].append({'role':'user','content':turns[0]})
        file=out/f'speed-case-{i+1:02d}.request.private.json';dump(file,payload)
        cases.append(dict(id=i+1, file=file.name, sha256=digest(file), source_question_id=sample['row']['question_id'], category=sample['row']['category'], scope='First official turn only; no synthetic workload or tool execution'))
    ready=copy.deepcopy(base)
    while ready['messages'] and ready['messages'][-1]['role']=='user':ready['messages'].pop()
    ready['messages'].append({'role':'user','content':'Reply with READY only.'})
    dump(out/'ready.request.private.json',ready)
    plan=dict(schema=1,model=MODEL,preset=flags,request_settings=preset['request'],tool_count=134,
              canonical_input_sha256=digest(args.canonical_request),static_system_tools_sha256=hashlib.sha256(bytes_json({'system':base['messages'][0],'tools':base['tools']})).hexdigest(),
              preset_catalog_sha256=digest(args.preset_catalog),runtime_env_sha256=digest(args.runtime_env),dataset_revision=DATASET_REVISION,cases=cases,
              scope='Focused Qwen4-only component comparison; no38-model reconstruction, MCP execution or feature lifecycle retests.',
              modes_order=['off','ngram-mod','draft-mtp'],maximum_output_tokens=32768,context_requested=500000,
              speculative_parameters={'ngram_match':args.ngram_match,'ngram_min':args.ngram_min,'ngram_max':args.ngram_max,'MTP_draft_max':args.draft_max,'draft_KV':'q8_0/q8_0'})
    dump(out/'plan.private.json',plan)
    return out,plan

def argv_for(args, plan, mode, arm):
    argv=['--host','127.0.0.1','--port',str(args.port),'--alias',MODEL,'--fit','off','--cache-ram','0','--slots','--metrics','--log-prompts-dir',str(arm/'prompt-logs')]
    for key,value in plan['preset'].items():
        value=str(value).replace('@MODEL_ROOT@',str(args.model_root))
        if key=='mmproj':continue
        if key=='jinja':argv.append('--jinja' if value.lower() in ('true','1','on') else '--no-jinja')
        else:argv+=['--'+{'c':'ctx-size','np':'parallel','b':'batch-size','ub':'ubatch-size'}.get(key,key),value]
    argv+=['--spec-type','none' if mode=='off' else mode]
    if mode=='ngram-mod':argv+=['--spec-ngram-mod-n-match',str(args.ngram_match),'--spec-ngram-mod-n-min',str(args.ngram_min),'--spec-ngram-mod-n-max',str(args.ngram_max)]
    if mode=='draft-mtp':
        if not args.draft_model.is_file():raise ValueError('Explicit official auxiliary MTP head is absent')
        argv+=['--spec-draft-model',str(args.draft_model),'--spec-draft-ngl',str(args.draft_ngl),'--spec-draft-n-max',str(args.draft_max),'--spec-draft-type-k','q8_0','--spec-draft-type-v','q8_0','--spec-draft-n-ubatch','0']
    return argv

def execution_environment(args,arm):
    env={k:os.environ[k] for k in ['SystemRoot','WINDIR','SystemDrive','ComSpec','PATHEXT','PROCESSOR_ARCHITECTURE','NUMBER_OF_PROCESSORS'] if k in os.environ}
    if not args.runtime_bin or not args.runtime_bin.is_dir():raise ValueError('Explicit --runtime-bin must point to the matching existing TheRock dependency bin')
    env['PATH']=str(args.server.parent)+';'+str(args.runtime_bin)+';'+os.environ['SystemRoot']+'\\System32;'+os.environ['SystemRoot']
    values=load(args.runtime_env)['environment']
    if values.get('GGML_CUDA_DISABLE_GRAPHS')=='1':raise ValueError('Frozen baseline execution requires graphs active')
    if values.get('ROCBLAS_USE_HIPBLASLT')!='0':raise ValueError('Use the frozen baseline Lt0 environment; tuning profiles must be separate')
    env.update({str(k):str(v) for k,v in values.items()})
    for key,name in [('TEMP','tmp'),('TMP','tmp'),('TMPDIR','tmp'),('APPDATA','AppData'),('LOCALAPPDATA','LocalAppData'),('LLAMA_MEMORY_ARCHIVE_DIR','archive'),('LLAMA_CACHE','llama-cache'),('AMD_COMGR_CACHE_DIR','comgr-cache'),('HIP_CACHE_DIR','hip-cache')]:env[key]=str(arm/name)
    env['PYTHONDONTWRITEBYTECODE']='1'
    return env

def wait_ready(child,guard,url,timeout):
    deadline=time.monotonic()+timeout
    while True:
        if child.poll() is not None or guard.violation:raise RuntimeError('Owned server load/guard stop')
        try:
            with urllib.request.urlopen(url+'/health',timeout=2) as h:
                if h.status==200:return
        except (urllib.error.URLError,TimeoutError):pass
        if time.monotonic()>deadline:raise TimeoutError('Server readiness deadline')
        time.sleep(1)

def stop_owned(child,guard):
    if child and child.poll() is None:
        child.terminate()
        try:child.wait(timeout=20)
        except subprocess.TimeoutExpired:child.kill();child.wait(timeout=10)
    if guard:guard.close()

def capture_modules(child,args,target):
    expected=[args.server.parent.resolve(),args.runtime_bin.resolve()];windows=Path(os.environ['SystemRoot']).resolve();files=[];unexpected=[]
    for mapping in psutil.Process(child.pid).memory_maps():
        file=Path(mapping.path)
        if file.suffix.lower() not in ('.exe','.dll'):continue
        file=file.resolve()
        if file.is_relative_to(windows):continue
        if not any(file.is_relative_to(root) for root in expected):unexpected.append(str(file));continue
        files.append({'path':str(file),'name':file.name,'sha256':digest(file),'bytes':file.stat().st_size})
    dump(target,{'native_and_runtime_modules':files,'unexpected_non_windows_modules':unexpected,'runtime_bin':str(args.runtime_bin)})
    if unexpected:raise RuntimeError('Unexpected non-Windows module lookup outside explicit native/runtime bins')
    return files

def capture_storage_status(url,target,require_restore=False):
    # Read the real endpoint; log strings cannot substitute for its counters.
    deadline=time.monotonic()+5
    while True:
        with urllib.request.urlopen(url+'/props',timeout=10) as response:
            raw=response.read(2*1024*1024+1)
        if len(raw)>2*1024*1024:raise ValueError('Storage status response exceeds bound')
        native=json.loads(raw).get('native_storage')
        if not isinstance(native,dict):raise ValueError('Missing native storage status')
        workspace=native.get('workspace',{})
        if workspace.get('limit_bytes')!=IO_WORKSPACE or not 0<=workspace.get('reserved_bytes',-1)<=IO_WORKSPACE:
            raise ValueError('Actual shared storage workspace differs from required budget')
        transfers=native.get('recent_transfers',[])
        wanted='restore' if require_restore else 'save'
        observed=any(x.get('direction')==wanted and x.get('succeeded') is True for x in transfers)
        dump(target,{'native_storage':native,'required_direction':wanted,'observed_successful_transfer':observed})
        if observed and native.get('enabled') is True:return {'passed':True,'direction':wanted,'workspace':workspace}
        if time.monotonic()>=deadline:raise RuntimeError('Storage endpoint did not report the completed native transfer')
        time.sleep(.1)

def execute(args,out,plan):
    if not args.server or not args.server.is_file():raise ValueError('--server must name the accepted new build executable')
    if not args.runtime_bin or not args.runtime_bin.is_dir():raise ValueError('Explicit matching --runtime-bin is required')
    modes=args.modes.split(',')
    if any(x not in ('off','ngram-mod','draft-mtp') for x in modes):raise ValueError('Unsupported mode')
    if modes!=sorted(modes,key=['off','ngram-mod','draft-mtp'].index):raise ValueError('Run baseline then ngRAM before MTP')
    for p in psutil.process_iter(['name']):
        if (p.info['name'] or '').lower()=='llama-server.exe':raise RuntimeError('Another native server is running; no process was stopped')
    run=out/('run-'+time.strftime('%Y%m%dT%H%M%SZ',time.gmtime()))
    run.mkdir(exist_ok=False);results=[]
    for mode in modes:
        if psutil.virtual_memory().available<RESERVE+IO_WORKSPACE:raise RuntimeError('Prelaunch RAM reserve refused')
        with socket.socket() as s:
            if s.connect_ex(('127.0.0.1',args.port))==0:raise RuntimeError('Port occupied; no process was stopped')
        arm=run/mode;arm.mkdir()
        for name in ['tmp','AppData','LocalAppData','archive','llama-cache','comgr-cache','hip-cache','prompt-logs']:(arm/name).mkdir()
        argv=argv_for(args,plan,mode,arm);env=execution_environment(args,arm);child=None;guard=None;record={'mode':mode,'completed':False,'model':MODEL,'scope':'Component measurements only; no quality/pass promotion or full SPEED-Bench claim','requests':[]}
        dump(arm/'launch.private.json',{'executable':str(args.server),'argv':argv,'environment':env,'server_sha256':digest(args.server),'runtime_env_sha256':digest(args.runtime_env),'source_head':subprocess.check_output(['git','rev-parse','HEAD'],cwd=ROOT,text=True).strip()})
        try:
            with (arm/'server.stdout.log').open('wb') as stdout,(arm/'server.stderr.log').open('wb') as stderr:
                child=subprocess.Popen([str(args.server),*argv],cwd=args.server.parent,env=env,stdout=stdout,stderr=stderr,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0));guard=RuntimeGuard(child,arm);guard.start();dump(arm/'server-process.private.json',{'pid':child.pid,'created':psutil.Process(child.pid).create_time(),'executable':str(args.server)})
                url='http://127.0.0.1:'+str(args.port);wait_ready(child,guard,url,args.ready_timeout)
                with urllib.request.urlopen(url+'/slots',timeout=10) as f:slots=json.load(f)
                dump(arm/'slots.private.json',slots)
                if len(slots)!=1 or slots[0].get('n_ctx',0)<500000:raise ValueError('Actual context/parallel split differs from saved preset')
                record['loaded_modules_before']=capture_modules(child,args,arm/'loaded-modules-before.private.json')
                selected=[{'file':'ready.request.private.json','id':0}] if args.ready_only else plan['cases'][:args.case_count]
                for i,case in enumerate(selected,1):
                    payload=load(out/case['file']);headers={'Content-Type':'application/json','X-Llama-Conversation-Id':run.name+'-'+mode+'-'+str(case['id']),'X-Llama-Branch-Id':'main'}
                    metrics=stream_request(url+'/v1/chat/completions',headers,payload,arm,i);record['requests'].append(metrics)
                    if args.storage_status_check:record.setdefault('storage_status',[]).append(capture_storage_status(url,arm/f'storage-status-{i:02d}.private.json'))
                    if guard.violation:raise RuntimeError('Owned runtime memory guard stopped server')
                record['loaded_modules_after']=capture_modules(child,args,arm/'loaded-modules-after.private.json')
                if args.prefix_restore_check:
                    # Exactly one focused repeat after restarting this OWNED process.
                    # Keep the same namespace/flags; no archive/compaction/all-model probes.
                    stop_owned(child,guard);child=None;guard=None
                    restored=arm/'focused-prefix-restart';restored.mkdir()
                    with (restored/'server.stdout.log').open('wb') as rout,(restored/'server.stderr.log').open('wb') as rerr:
                        child=subprocess.Popen([str(args.server),*argv],cwd=args.server.parent,env=env,stdout=rout,stderr=rerr,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0));guard=RuntimeGuard(child,restored);guard.start()
                        dump(restored/'server-process.private.json',{'pid':child.pid,'created':psutil.Process(child.pid).create_time(),'executable':str(args.server)})
                        wait_ready(child,guard,url,args.ready_timeout)
                        capture_modules(child,args,restored/'loaded-modules.private.json')
                        payload=load(out/selected[0]['file'])
                        headers={'Content-Type':'application/json','X-Llama-Conversation-Id':run.name+'-'+mode+'-'+str(selected[0]['id']),'X-Llama-Branch-Id':'main'}
                        metrics=stream_request(url+'/v1/chat/completions',headers,payload,restored,1)
                        if args.storage_status_check:record['restart_storage_status']=capture_storage_status(url,restored/'storage-status.private.json',True)
                        log=(restored/'server.stderr.log').read_bytes().decode('utf8','replace')
                        proof={'scope':'One focused prefix reuse after owned process restart; no archive/compaction probe','request':metrics,'ssd_restore_log_observed':'auto_ssd restored:' in log,'cached_tokens_positive':(metrics.get('cached_prompt_tokens') or 0)>0,'server_sha256':digest(args.server),'MTP_pending_state_path_required_by_native_mode':mode=='draft-mtp'}
                        proof['passed']=proof['ssd_restore_log_observed'] and proof['cached_tokens_positive'] and not guard.violation
                        record['focused_prefix_restart']=proof;dump(restored/'focused-proof.private.json',proof)
                        if not proof['passed']:raise RuntimeError('Focused prefix restart did not demonstrate native SSD restore')
                record['completed']=True
        except Exception as error:
            record['error_type']=type(error).__name__;record['error']=str(error);record['resource_guard']=guard.violation if guard else None
        finally:
            stop_owned(child,guard)
            record['server_exit_code']=child.returncode if child else None;dump(arm/'component-result.private.json',record);results.append(record)
        if not record['completed']:break
    dump(run/'aggregate.private.json',{'schema':1,'model':MODEL,'scope':'Focused new-source component data only; original baseline38 and447 workflow requests unchanged','modes':results,'default_promotion_qualified':False})
    return all(x['completed'] for x in results) and len(results)==len(modes)

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--prepare-only',action='store_true');p.add_argument('--execute',action='store_true');p.add_argument('--download-data',action='store_true');p.add_argument('--output-root',type=Path,default=EVIDENCE/'qwen4-spec-qualification');p.add_argument('--canonical-request',type=Path,default=EVIDENCE/'packaged-runtime-smoke/canonical-request.private.json');p.add_argument('--preset-catalog',type=Path,default=ROOT/'packaging/windows/presets/models.json');p.add_argument('--runtime-env',type=Path,default=R2_ENV);p.add_argument('--model-root',type=Path,default=Path(r'D:\models'));p.add_argument('--server',type=Path);p.add_argument('--runtime-bin',type=Path);p.add_argument('--draft-model',type=Path,default=Path(r'D:\models\mtp-Qwen4-35B-A3B-Q8_0.gguf_file'));p.add_argument('--modes',default='off,ngram-mod,draft-mtp');p.add_argument('--port',type=int,default=11565);p.add_argument('--draft-max',type=int,default=3);p.add_argument('--ngram-max',type=int,default=64);p.add_argument('--ngram-match',type=int,default=24);p.add_argument('--ngram-min',type=int,default=48);p.add_argument('--draft-ngl',default='99');p.add_argument('--case-count',type=int,choices=[1,2,3],default=3);p.add_argument('--ready-only',action='store_true');p.add_argument('--prefix-restore-check',action='store_true');p.add_argument('--ready-timeout',type=int,default=600);p.add_argument('--storage-status-check',action='store_true');args=p.parse_args()
    if args.execute and args.prepare_only:raise ValueError('Choose preparation or explicit execution')
    if not 1<=args.draft_max<=64 or not 0<=args.ngram_min<=args.ngram_max<=64 or args.ngram_match<16:raise ValueError('Invalid documented speculative parameters')
    out,plan=prepare(args)
    print(json.dumps({'prepared':True,'GPU_execution_requested':args.execute,'model':MODEL,'tool_count':134,'context':500000,'modes':args.modes,'plan':str(out/'plan.private.json')}),flush=True)
    return 0 if not args.execute or execute(args,out,plan) else 1

if __name__=='__main__':sys.exit(main())
