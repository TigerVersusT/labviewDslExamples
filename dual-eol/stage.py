"""Create a synthetic two-station sequence. No input files or network."""
from pathlib import Path
import argparse, json, shutil

def num(x):
    return x.to_bytes(4, 'big')

def field(x):
    b = x.encode('ascii') if isinstance(x,str) else x
    return num(len(b)) + b

def matrix(rows, width):
    data = num(len(rows)) + num(width)
    for row in rows:
        if len(row)>width:
            raise ValueError('too many columns')
        data += b''.join(map(field,row+['']*(width-len(row))))
    return data

def recipe():
    env = num(1)+b'\x00\x1b'+field('SN')+field('demo')+b'\x00'
    head = field('Demo')+field('1')+field('')+field(env)
    args = matrix([['','serial','','String','SN']],16).hex(' ')
    result = matrix([['','$return','','String','Display','','','','last']],16).hex(' ')
    action = ['1','Loopback','VI','Echo.vi',r'TestFunctions\Demo\Echo.vi','',args,result]
    return head+b''.join(matrix([action] if i in (3,6) else [],12) for i in range(26))

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('destination',type=Path)
    parser.add_argument('--sample-only',action='store_true')
    args=parser.parse_args()
    out=args.destination.resolve()
    parts={}
    if not args.sample_only:
        for project in ('Mocks','DeviceC','RunnerC','PairC'):
            state=Path(__file__).resolve().parent/project/'.labx/state.json'
            status=json.loads(state.read_text('utf-8-sig'))
            if not status['ok'] or status['code'] not in ('BUILT','VERIFIED'):
                raise SystemExit(f'Check {state} before staging.')
            folder=Path(status['output']).resolve(strict=True)
            files=list(folder.glob('*.vi'))
            if not files or not all(p.name in status['vi_hashes'] for p in files):
                raise SystemExit(f'Check generated VI files in {folder}')
            import hashlib
            if len(files)!=len(status['vi_hashes']) or any(hashlib.sha256(p.read_bytes()).hexdigest()!=status['vi_hashes'][p.name] for p in files):
                raise SystemExit(f'Changed or missing VI in {folder}')
            parts[project]=files
    (out/'samples').mkdir(parents=True,exist_ok=False)
    (out/'samples/normal.mseq').write_bytes(recipe())
    for name,files in parts.items():
        target=out/'vi'/name
        target.mkdir(parents=True,exist_ok=False)
        for p in files:
            shutil.copyfile(p,target/p.name)
    print(out)
