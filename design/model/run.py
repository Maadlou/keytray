from pathlib import Path
import subprocess
import sys
import json

root=Path(__file__).resolve().parent
ba=[str(Path.home()/'.local/bin/ba'),'--session','creator-micro-v2']
def command(*args):
    result=subprocess.run([*ba,*args],cwd=root,stdout=subprocess.PIPE,text=True)
    if result.returncode:
        print(result.stdout[-1800:]);result.check_returncode()
    data=json.loads(result.stdout);print(data.get('result',data if 'object_count' in data else 'OK'))

def script(name):command('script.run','--root',str(root),'--path',str(root/name),'--timeout_ms','900000')

def studio(views,percent,samples,save=False,load=True,variant=''):
    for view in views:(root/'parts'/(view+variant+'.png')).unlink(missing_ok=True)
    (root/'parts/job.json').write_text(json.dumps({'views':views,'percent':percent,'samples':samples,'save':save,'import':load,'variant':variant}))
    if load:command('session.reset')
    script('studio.js')
    if save:(root/'parts/final.blend').replace(root/'creator-micro.blend')

if __name__=='__main__':
    mode=sys.argv[1]
    if mode=='build':
        for file in ['artwork.py','geometry.py','calibrate.py']:subprocess.run([sys.executable,file],cwd=root,check=True)
        for file in ['base.glb','assembly.blend']:(root/'parts'/file).unlink(missing_ok=True)
        command('session.reset');script('build.js');subprocess.run([sys.executable,'package.py'],cwd=root,check=True)
    if mode=='preview':studio(sys.argv[2:] or ['quarter'],55,4)
    if mode=='frost':
        for variant in ['-translucent','-transmission']:
            studio(['quarter'],75,12,variant=variant)
            (root/'parts'/('quarter'+variant+'.png')).replace(root/'compare'/('quarter'+variant+'.png'))
    if mode=='render':studio(sys.argv[2:] or ['top','quarter','side','corner','underside','beauty','plug'],100,16,True)
    if mode=='stop':command('session.shutdown')
