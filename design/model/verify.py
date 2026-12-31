import json
import subprocess
import sys
from pathlib import Path
import numpy as np
import trimesh
from package import read,decode
from run import ba,command,root

def inspect(file):
    asset=read(file);doc,blob=asset
    assert doc['asset']['version']=='2.0' and len(doc['buffers'])==1 and 'uri' not in doc['buffers'][0]
    assert not any('uri' in image for image in doc.get('images',[]))
    assert not set(doc.get('extensionsUsed',[]))&{'KHR_draco_mesh_compression','EXT_meshopt_compression'}
    nodes={node['name']:node for node in doc['nodes']};mats={mat['name']:mat for mat in doc['materials']}
    assert len(nodes)==len(doc['nodes']) and len(mats)==len(doc['materials'])
    clips={anim['name'] for anim in doc.get('animations',[])}
    if file.stem=='tray':
        required={'foam',*(f'slot-{number}' for number in range(1,46))}
        assert clips=={f'{action}-{number}' for action in ['take','raise'] for number in range(1,46)}
    elif file.stem=='keycap':
        required={'cap'};assert not clips and 'translation' not in nodes['cap']
    else:
        required={'case','plate','foot','knob','roller','leds','hardware',*(f'cap-{number}' for number in range(1,13))}
        if 'unplugged' not in file.name:required.add('cable')
        else:assert 'cable' not in nodes and 'cable' not in mats
        assert clips=={'all-off','knob-turn','roller-turn',*(f'{action}-{number}' for action in ['lift','press'] for number in range(1,13))}
        emitter=mats['case']['emissiveTexture']
        image=doc['images'][doc['textures'][emitter['index']]['source']]
        assert image['name']=='edge-rgb' and image['mimeType']=='image/png'
        assert emitter.get('texCoord',0)==int(file.stem.endswith(('-lit','-translucent','-transmission')))
        if not file.stem.endswith('-lit'):assert mats['case']['emissiveFactor']==[.31]*3
        if file.stem.endswith('-lit'):
            for name,value in [('case',.58),('leds',.5)]+[(f'cap-{num}',.62) for num in range(1,13)]:assert mats[name]['emissiveFactor']==[value]*3
        if file.stem.endswith('-transmission'):assert set(mats['case']['extensions'])=={'KHR_materials_volume','KHR_materials_transmission'}
        if file.stem.endswith('-translucent'):assert mats['case']['alphaMode']=='BLEND' and not doc.get('extensionsUsed')
    assert required<=set(nodes)&set(mats)
    for anim in doc.get('animations',[]):
        for channel in anim['channels']:
            target=channel['target'];node=doc['nodes'][target['node']];path=target['path'];sampler=anim['samplers'][channel['sampler']]
            times=decode(asset,sampler['input']).ravel();values=decode(asset,sampler['output'])
            assert times[0]==0 and np.all(np.diff(times)>0)
            assert np.allclose(values[0],node.get(path,[0,0,0] if path=='translation' else [0,0,0,1]))
            if path=='translation' and anim['name'].startswith(('press-','lift-')):assert np.isclose(values[-1,1]-values[0,1],-.28 if anim['name'].startswith('press-') else 2.6)
    triangles=0;checked=set();uv_error=0
    for name,node in nodes.items():
        if 'mesh' not in node:continue
        prims=doc['meshes'][node['mesh']]['primitives']
        if name in required:assert name in [doc['materials'][prim['material']]['name'] for prim in prims]
        for prim in prims:
            tris=decode(asset,prim['indices']).reshape(-1,3);triangles+=len(tris)
            attrs=prim['attributes'];points=decode(asset,attrs['POSITION']);normal=decode(asset,attrs['NORMAL']);uv=decode(asset,attrs['TEXCOORD_0'])
            assert np.allclose(np.linalg.norm(normal,axis=1),1,atol=.0002)
            assert np.isfinite(uv).all() and np.isfinite(points).all()
            vertices=points[tris];orth=np.cross(vertices[:,1]-vertices[:,0],vertices[:,2]-vertices[:,0])
            assert np.all((orth*normal[tris].mean(1)).sum(1)>0),name
            mat=doc['materials'][prim['material']]['name']
            if mat=='case':
                light_uv=decode(asset,attrs['TEXCOORD_'+str(emitter.get('texCoord',0))])
                assert light_uv.shape==uv.shape and 0<=light_uv.min()<light_uv.max()<=1
            if mat.startswith(('cap-','slot-')) or mat=='cap':span,mask=1.8,points[:,1]>.14
            elif mat=='plate':span,mask=9.184,np.ones(len(points),bool)
            elif mat=='case' and file.stem.endswith(('-lit','-translucent','-transmission')):span,mask=10.96,np.ones(len(points),bool)
            else:continue
            error=float(abs(points[mask][:,[0,2]]/span+.5-uv[mask]).max());uv_error=max(error,uv_error)
            assert error<.00001 and abs(uv.min(0)).max()<.00001 and abs(uv.max(0)-1).max()<.00001,(file,mat,error)
            checked.add(mat)
    assert triangles<250000 and file.stat().st_size<5000000
    return dict(bytes=file.stat().st_size,triangles=triangles,nodes=len(nodes),materials=len(mats),clips=len(clips),planarMaps=len(checked),worstUV=uv_error)

def reimport(file):
    command('session.reset')
    code='''bpy.ops.import_scene.gltf({filepath:fs.stat(FILE).path});C.scene.frame_set(0);C.view_layer.update();
    const overlaps=await ba.scene.overlaps({exact:true,frame:0});
    return {nodes:Array.from(D.objects).map(obj=>obj.name),actions:Array.from(D.actions).map(action=>action.name),contacts:overlaps.pairs.map(pair=>[pair.a,pair.b])};'''.replace('FILE',json.dumps(file.name))
    raw=subprocess.check_output([*ba,'script.run','--root',str(root),'--code',code],text=True)
    report=json.loads(raw)['result'];doc=read(file)[0]
    assert set(report['nodes'])=={node['name'] for node in doc['nodes']}
    assert set(report['actions'])=={anim['name'] for anim in doc.get('animations',[])}
    for first,second in report['contacts']:
        assert not any(name.startswith(('cap-','slot-')) for name in [first,second]),(file,first,second)
    return report['contacts']

def main():
    result={}
    for file in sorted(Path('.').glob('*.glb')):
        result[file.name]=inspect(file);print(file,result[file.name])
        if '--import' in sys.argv:result[file.name]['contactPairs']=reimport(file)
    assert len(result)==7
    for file in Path('parts').glob('*.json'):
        source=json.loads(file.read_text())
        if 'vertices' not in source:continue
        mesh=trimesh.Trimesh(source['vertices'],source['faces'],process=False)
        assert mesh.is_watertight and mesh.is_winding_consistent and all(part.volume>0 for part in mesh.split(only_watertight=False)),file
    Path('compare/validation.json').write_text(json.dumps(result,indent=2))

if __name__=='__main__':main()
