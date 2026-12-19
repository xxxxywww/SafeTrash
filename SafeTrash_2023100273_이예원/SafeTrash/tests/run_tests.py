#!/usr/bin/env python3
"""명세 TEST-01~23. 개인 파일과 분리된 임시 HOME만 사용한다."""
import os, pathlib, subprocess, tempfile, signal, time, re, json, shutil, sys, fcntl
BASE=pathlib.Path(__file__).resolve().parents[1]
BIN=BASE/'safetrash'; TEST=BASE/'safetrash-test'
results=[]
def run_case(n, fn):
    with tempfile.TemporaryDirectory(prefix='safetrash-test-') as td:
        h=pathlib.Path(td); env=dict(os.environ,HOME=td); env.pop('SAFETRASH_TEST_STOP',None);env.pop('SAFETRASH_TEST_IO',None)
        root=h/'.safetrash'; f=root/'files'; i=root/'info'
        def run(*args, data=None, ok=True, test=False, extra=None, **kw):
            p=subprocess.run([str(TEST if test else BIN),*map(str,args)],env={**env,**(extra or {})},input=data if data is not None else '',capture_output=True,text=True,timeout=10,**kw)
            assert (p.returncode==0)==ok, (args,p.returncode,p.stdout,p.stderr)
            return p.stdout
        def make(name='a.txt',data=b'hello\x00world\n'):
            p=h/name;p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(data);return p
        def delete(p,**kw):
            out=run('delete',p,**kw);return re.search(r'Deleted ID: ([0-9a-f]{32})',out)[1]
        def stop_at(point,*args):
            p=subprocess.Popen([str(TEST),*map(str,args)],env={**env,'SAFETRASH_TEST_STOP':point},stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
            try:
                deadline=time.monotonic()+5
                while time.monotonic()<deadline:
                    pid,status=os.waitpid(p.pid,os.WUNTRACED|os.WNOHANG)
                    if pid:
                        assert os.WIFSTOPPED(status),status
                        break
                    time.sleep(.01)
                else: raise AssertionError('test stop timeout')
                return p
            except BaseException:
                p.kill();p.communicate();raise
        def kill(p):
            p.kill();p.communicate(timeout=5);assert p.returncode==-signal.SIGKILL
        try:
            detail=fn(h,env,root,f,i,run,make,delete,stop_at,kill)
            status='PASS'
            if isinstance(detail,tuple):status,detail=detail
        except Exception as e:
            status='FAIL';detail=repr(e)
        results.append({'id':f'TEST-{n:02}','status':status,'detail':detail})
        print(f'TEST-{n:02} {status}: {detail}',flush=True)
def t1(h,e,r,f,i,run,make,delete,*_):
    p=make('공백 과\n개행.txt');data=p.read_bytes();a=delete(p);assert not p.exists() and (f/a).read_bytes()==data and (i/(a+'.meta')).is_file();assert '\\n' in run('list');return '원본 없음, 바이너리 내용 일치, 메타데이터 생성; 공백·개행 경로 표시 확인'
def t2(h,e,r,f,i,run,make,delete,*_):
    a=delete(make('a'));b=delete(make('b'));o=run('list');assert a in o and b in o and str(h/'a') in o and str(h/'b') in o and len(re.findall(r'\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}',o))==2;return '서로 다른 ID 2개, 원본 절대 경로와 UTC 삭제 시각 2개 출력'
def t3(h,e,r,f,i,run,make,delete,*_):
    p=make();data=p.read_bytes();a=delete(p);run('restore',a);assert p.read_bytes()==data and not (f/a).exists() and not (i/(a+'.meta')).exists();return '원본 내용 일치, 보관 파일과 메타데이터 제거'
def t4(h,e,r,f,i,run,make,delete,*_):
    p=make();data=p.read_bytes();a=delete(p);p.write_bytes(b'new');run('restore',a,ok=False);assert p.read_bytes()==b'new' and (f/a).read_bytes()==data and a in run('list');p.rename(h/'new');run('restore',a);assert p.read_bytes()==data;return '충돌 오류, 기존 파일·보관 파일 유지; 충돌 해소 후 복원 성공'
def t5(h,e,r,f,i,run,make,delete,*_):
    a=delete(make());run('purge',a,data='y\n');assert not (f/a).exists() and not (i/(a+'.meta')).exists();run('restore',a,ok=False);return 'y 입력 후 파일·기록 제거, 복원 거부'
def t6(h,e,r,f,i,run,make,delete,*_):
    a=delete(make());run('purge',a,data='n\n');run('purge',a,data='');assert (f/a).exists() and a in run('list');return 'n 및 EOF 입력 모두 취소; 파일·기록 유지'
def t7(h,e,r,f,i,run,make,delete,*_):
    p=make('a/test.txt',b'A');q=make('b/test.txt',b'B');ps=[subprocess.Popen([str(BIN),'delete',str(x)],env=e,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True) for x in (p,q)];ids=[]
    for proc in ps:
        o,err=proc.communicate(timeout=10);assert proc.returncode==0,err;ids.append(re.search(r'[0-9a-f]{32}',o)[0])
    assert len(set(ids))==2 and (f/ids[0]).read_bytes()==b'A' and (f/ids[1]).read_bytes()==b'B';return '두 프로세스 성공, 서로 다른 ID, A/B 내용 보존'
def t8(h,e,r,f,i,run,make,delete,stop,kill):
    p=make();data=p.read_bytes();proc=stop('delete-after-move','delete',p);kill(proc);a=next(f.iterdir()).name;assert not p.exists() and a in run('list');run('restore',a);assert p.read_bytes()==data;return 'rename 직후 SIGKILL; 재실행 목록 복구 및 원본 복원 성공'
def t9(h,e,r,f,i,run,make,delete,stop,kill):
    p=make();data=p.read_bytes();a=delete(p);proc=stop('restore-after-move','restore',a);kill(proc);assert a not in run('list') and p.read_bytes()==data and not (i/(a+'.meta')).exists();return '복원 이동 직후 SIGKILL; 원본 보존 및 기록 정리'
def t10(h,e,r,f,i,run,make,delete,*_):
    p=make();a=h/'link';a.symlink_to(p);run('delete',h/'missing',ok=False);run('delete',a,ok=False);run('delete',h,ok=False);run('restore','../../etc/passwd',ok=False);assert p.exists() and a.is_symlink() and not list(f.iterdir());return '없는 경로·심볼릭 링크·디렉터리·잘못된 ID 거부, 원본 유지'
def t11(h,e,r,f,i,run,make,delete,*_):
    p=make();data=p.read_bytes();kw=dict(test=True,extra={'SAFETRASH_TEST_IO':'1'});a=delete(p,**kw);assert a in run('list',**kw);run('restore',a,**kw);assert p.read_bytes()==data;return '3바이트 단위 읽기·쓰기 및 반복 EINTR 주입 후 삭제·목록·복원 성공'
def t12(h,e,r,f,i,run,make,delete,stop,kill):
    run('list');fd=os.open(r/'.lock',os.O_RDWR);fcntl.lockf(fd,fcntl.LOCK_EX)
    p=subprocess.Popen([str(BIN),'list'],env=e,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
    try:
        end=time.monotonic()+5
        while time.monotonic()<end:
            try:
                if any(str(r/'.lock')==os.readlink(x) for x in pathlib.Path(f'/proc/{p.pid}/fd').iterdir()):break
            except FileNotFoundError:pass
            time.sleep(.01)
        else: raise AssertionError('lock wait not observed')
        time.sleep(.05);p.terminate();p.communicate(timeout=5);assert p.returncode==143
    finally:
        if p.poll() is None:p.kill();p.communicate()
        os.close(fd)
    a=delete(make());assert a in run('list');p=subprocess.Popen([str(BIN),'purge',a],env=e,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
    try:
        time.sleep(.1);p.send_signal(signal.SIGINT);p.wait(timeout=5);assert p.returncode==130
    finally:
        if p.poll() is None:p.kill()
        p.communicate()
    assert a in run('list');return '잠금 대기 SIGTERM=143, 확인 대기 SIGINT=130; 이후 잠금·파일 정상'
def t13(h,e,r,f,i,run,make,delete,*_):
    run('list');alt=pathlib.Path('/dev/shm')
    if not alt.is_dir() or not os.access(alt,os.W_OK) or alt.stat().st_dev==f.stat().st_dev:return ('SKIP','접근 가능한 별도 파일시스템 없음')
    with tempfile.NamedTemporaryFile(dir=alt) as x:
        x.write(b'other');x.flush();run('delete',x.name,ok=False);assert pathlib.Path(x.name).read_bytes()==b'other'
    return '/dev/shm의 다른 장치 파일 거부, 원본 내용 유지'
def t14(h,e,r,f,i,run,make,delete,stop,kill):
    a=delete(make());p=subprocess.Popen([str(TEST),'purge',a],env={**e,'SAFETRASH_TEST_STOP':'purge-after-unlink'},stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE);p.stdin.write(b'y\n');p.stdin.flush()
    try:
        end=time.monotonic()+5
        while time.monotonic()<end:
            pid,status=os.waitpid(p.pid,os.WUNTRACED|os.WNOHANG)
            if pid:assert os.WIFSTOPPED(status);break
            time.sleep(.01)
        else:raise AssertionError('stop timeout')
        kill(p)
    finally:
        if p.poll() is None:p.kill();p.communicate()
    assert a not in run('list') and not (f/a).exists() and not (i/(a+'.meta')).exists();return 'unlink 직후 SIGKILL; 재실행 후 기록 제거 확인'
def t15(h,e,r,f,i,run,make,delete,stop,kill):
    # root에서는 nobody로 실행해서 실제 권한 오류가 나도록 한다.
    p=make('protected/a');data=p.read_bytes();d=p.parent;pre=None;binary=BIN
    if os.geteuid()==0:
        import pwd
        u=pwd.getpwnam('nobody');os.chown(h,u.pw_uid,u.pw_gid);os.chown(d,u.pw_uid,u.pw_gid);os.chown(p,u.pw_uid,u.pw_gid)
        def pre():os.setgroups([]);os.setgid(u.pw_gid);os.setuid(u.pw_uid)
        binary=h/'safetrash';shutil.copy2(BIN,binary);binary.chmod(0o755)
    d.chmod(0o500)
    trace=h/'trace.log';args=[str(binary),'delete',str(p)];tracer=shutil.which('strace')
    if tracer:args=[tracer,'-o',str(trace),'-e','trace=open,openat,close,fcntl,rename,renameat2,unlink',*args]
    try:
        x=subprocess.run(args,env=e,capture_output=True,text=True,preexec_fn=pre,timeout=10)
        trace_blocked=bool(tracer and 'ptrace' in x.stderr.lower() and 'Operation not permitted' in x.stderr)
        if trace_blocked:
            x=subprocess.run([str(binary),'delete',str(p)],env=e,capture_output=True,text=True,preexec_fn=pre,timeout=10)
        assert x.returncode!=0 and 'Permission denied' in x.stderr,x.stderr;assert p.read_bytes()==data
        y=subprocess.run([str(binary),'list'],env=e,capture_output=True,text=True,preexec_fn=pre,timeout=10);assert y.returncode==0,y.stderr
        if tracer and not trace_blocked:
            log=trace.read_text();assert re.search(r'close\(\d+\)\s+= 0',log) and 'F_UNLCK' in log;return '권한 오류, 원본 보존, strace close·F_UNLCK 및 재실행 확인'
        return ('PARTIAL','권한 오류·원본 보존·재실행 잠금 확인 성공; '+('실행 환경의 ptrace 제한' if trace_blocked else 'strace 미설치')+'으로 FD 추적 미검증')
    finally:d.chmod(0o700)
def t16(h,e,r,f,i,run,make,delete,*_):
    prefix=h/'local prefix';env={**e,'PREFIX':str(prefix)}
    for _attempt in range(2):
        p=subprocess.run(['bash',str(BASE/'install.sh')],env=env,capture_output=True,text=True,timeout=30)
        assert p.returncode==0,p.stderr
    b=prefix/'bin'/'safetrash';assert b.is_file() and os.access(b,os.X_OK)
    env['PATH']=str(b.parent)+':'+e['PATH']
    p=subprocess.run(['safetrash','--help'],env=env,capture_output=True,text=True,timeout=5)
    assert p.returncode==0 and 'capacity' in p.stderr
    assert not r.exists()
    b.unlink();target=make('target',b'preserve');b.symlink_to(target)
    p=subprocess.run(['bash',str(BASE/'install.sh')],env=env,capture_output=True,text=True,timeout=30)
    assert p.returncode!=0 and target.read_bytes()==b'preserve' and b.is_symlink()
    return '사용자 경로 설치·재설치, PATH 명령 실행, 심볼릭 링크 목적지 거부 및 휴지통 데이터 미변경'
def t17(h,e,r,f,i,run,make,delete,*_):
    assert 'Limit: off' in run('capacity')
    a=delete(make('a',b'a'*600000));b=delete(make('b',b'b'*600000))
    assert (f/a).exists() and (f/b).exists()
    run('capacity','1',ok=False);assert 'Limit: off' in run('capacity')
    run('capacity','2');assert 'Limit: 2097152 bytes' in run('capacity')
    for invalid in ('0','-1','1.5','abc','18446744073709551615','+1'):
        run('capacity',invalid,ok=False)
    assert 'Limit: 2097152 bytes' in run('capacity')
    run('capacity','off');assert 'Limit: off' in run('capacity')
    return '기본 무제한, 한도 영속 저장·비활성화, 사용량 미만 설정·잘못된 입력 거부'
def t18(h,e,r,f,i,run,make,delete,*_):
    run('capacity','1')
    ids=[delete(make(str(j),bytes([65+j])*450000)) for j in range(3)]
    assert not (f/ids[0]).exists() and not (i/(ids[0]+'.meta')).exists()
    assert (f/ids[1]).read_bytes()==b'B'*450000 and (f/ids[2]).read_bytes()==b'C'*450000
    assert 'Used: 900000 bytes' in run('capacity')
    run('restore',ids[0],ok=False);run('restore',ids[2]);assert (h/'2').read_bytes()==b'C'*450000
    return '1 MiB 초과 시 가장 먼저 삭제된 항목 1개 영구 삭제; 나머지 내용·복원 정상'
def t19(h,e,r,f,i,run,make,delete,*_):
    run('capacity','1');a=delete(make('keep',b'a'*100000));p=make('large',b'x'*1048577)
    run('delete',p,ok=False);assert p.read_bytes()==b'x'*1048577 and (f/a).read_bytes()==b'a'*100000
    assert 'Used: 100000 bytes' in run('capacity')
    return '한도 초과 단일 파일 거부; 원본 및 기존 보관 파일 모두 유지'
def t20(h,e,r,f,i,run,make,delete,*_):
    run('capacity','1')
    a=delete(make('a',b'a'*524288));b=delete(make('b',b'b'*524288))
    assert (f/a).exists() and (f/b).exists() and 'Used: 1048576 bytes' in run('capacity')
    c=delete(make('c',b'c'*1048576))
    assert not (f/a).exists() and not (f/b).exists() and (f/c).exists()
    run('capacity','off');d=delete(make('d',b'd'*1048577))
    assert (f/c).exists() and (f/d).exists()
    return '한도와 같은 사용량은 유지; 추가 파일로 초과 시 오래된 두 항목 정리; off 전환 후 자동 삭제 없음'
def t21(h,e,r,f,i,run,make,delete,*_):
    run('capacity','1');paths=[make(str(j),bytes([65+j])*700000) for j in range(2)]
    ps=[subprocess.Popen([str(BIN),'delete',str(p)],env=e,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True) for p in paths]
    ids=[]
    for proc in ps:
        out,err=proc.communicate(timeout=10);assert proc.returncode==0,err;ids.append(re.search(r'Deleted ID: ([0-9a-f]{32})',out)[1])
    kept=[a for a in ids if (f/a).exists()];assert len(kept)==1 and 'Used: 700000 bytes' in run('capacity')
    assert len(list(i.glob('*.meta')))==1 and not any(p.exists() for p in paths)
    return '동시 삭제 2건 직렬화, 최종 한도 이내, 파일과 메타데이터 일치'
def t22(h,e,r,f,i,run,make,delete,stop,kill):
    run('capacity','1');a=delete(make('old',b'a'*700000));p=make('new',b'b'*700000)
    proc=stop('purge-after-unlink','delete',p);kill(proc)
    o=run('list');assert a not in o and not (i/(a+'.meta')).exists()
    ids=re.findall(r'^[0-9a-f]{32}',o,re.M);assert len(ids)==1 and (f/ids[0]).read_bytes()==b'b'*700000
    assert 'Used: 700000 bytes' in run('capacity');run('restore',ids[0]);assert p.read_bytes()==b'b'*700000
    return '자동 정리 중 강제 종료, PURGE_PENDING 복구 및 신규 파일 원본 복원 성공'
def t23(h,e,r,f,i,run,make,delete,*_):
    run('capacity','1');a=delete(make('old',b'a'*600000))
    orphan=f/'orphan';orphan.write_bytes(b'unknown')
    p=make('new',b'b'*600000);run('delete',p,ok=False)
    assert p.exists() and (f/a).exists() and orphan.read_bytes()==b'unknown'
    orphan.unlink();(r/'capacity').write_text('broken\n')
    run('delete',p,ok=False);assert p.exists() and (f/a).exists()
    return '고아 파일·손상 설정 발견 시 자동 영구 삭제 차단 및 원본 보존'
for n,fn in enumerate([t1,t2,t3,t4,t5,t6,t7,t8,t9,t10,t11,t12,t13,t14,t15,t16,t17,t18,t19,t20,t21,t22,t23],1):run_case(n,fn)
(BASE/'tests'/'results.json').write_text(json.dumps(results,ensure_ascii=False,indent=2)+'\n')
print('SUMMARY', {s:sum(r['status']==s for r in results) for s in ['PASS','FAIL','PARTIAL','SKIP']})
sys.exit(1 if any(r['status']=='FAIL' for r in results) else 0)
