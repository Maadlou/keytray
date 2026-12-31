from copy import deepcopy
import json
import math
import struct
from io import BytesIO
from pathlib import Path
import numpy as np
from PIL import Image
from geometry import Mesh, square, Polygon, work, palette, colours

def read(path):
    raw=Path(path).read_bytes()
    length=struct.unpack_from('<I',raw,12)[0]
    return json.loads(raw[20:20+length]),bytearray(raw[28+length:])

def acc(asset,values,kind):
    doc,blob=asset
    array=np.asarray(values,dtype='<u2' if kind=='INDEX' else '<f4')
    view={'buffer':0,'byteOffset':len(blob),'byteLength':array.nbytes}
    blob.extend(array.tobytes());blob.extend(bytes(-len(blob)%4))
    accessor={'bufferView':len(doc['bufferViews']),'componentType':5123 if kind=='INDEX' else 5126,'count':len(array),'type':'SCALAR' if kind=='INDEX' else kind}
    if kind in ['VEC3','SCALAR']:
        for key,func in [('min',np.min),('max',np.max)]:accessor[key]=np.atleast_1d(func(array,axis=0)).tolist()
    doc['bufferViews'].append(view);doc['accessors'].append(accessor);return len(doc['accessors'])-1

def decode(asset,index):
    doc,blob=asset;accessor=doc['accessors'][index];view=doc['bufferViews'][accessor['bufferView']]
    width={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4}[accessor['type']]
    return np.frombuffer(blob,dtype={5123:'<u2',5125:'<u4',5126:'<f4'}[accessor['componentType']],count=accessor['count']*width,offset=view.get('byteOffset',0)+accessor.get('byteOffset',0)).reshape(-1,width)

def compact(asset):
    doc,blob=deepcopy(asset);dest=bytearray();views=[];accessors=[];cache={}
    def viewid(index):
        raw=doc['bufferViews'][index];start=raw.get('byteOffset',0);data=bytes(blob[start:start+raw['byteLength']]);key=(raw.get('target'),data)
        if key not in cache:
            cache[key]=len(views);views.append({**raw,'byteOffset':len(dest)});dest.extend(data);dest.extend(bytes(-len(dest)%4))
        return cache[key]
    def copyacc(index):
        old=doc['accessors'][index];item={**old,'bufferView':viewid(old['bufferView'])}
        if item not in accessors:accessors.append(item)
        return accessors.index(item)
    for mesh in doc['meshes']:
        for prim in mesh['primitives']:
            prim['indices']=copyacc(prim['indices']);prim['attributes']={name:copyacc(index) for name,index in prim['attributes'].items() if name!='TANGENT'}
    for image in doc.get('images',[]):image['bufferView']=viewid(image['bufferView'])
    for anim in doc.get('animations',[]):
        for sampler in anim['samplers']:
            for key in ['input','output']:sampler[key]=copyacc(sampler[key])
    doc.update(buffers=[dict(byteLength=len(dest))],bufferViews=views,accessors=accessors)
    return doc,dest

def write(name,asset):
    doc,blob=compact(asset);text=json.dumps(doc,separators=(',',':')).encode();text+=b' '*(-len(text)%4)
    raw=struct.pack('<4sIII4s',b'glTF',2,28+len(text)+len(blob),len(text),b'JSON')+text+struct.pack('<I4s',len(blob),b'BIN\0')+blob
    Path(name+'.glb').write_bytes(raw);print(name,len(raw),'bytes')

def tray_icon(asset,photo,mat,row,column):
    doc,blob=asset
    cx,cy=round(329+100.87*column),round(276.8+100.83*row)
    cut=np.array(photo.crop((cx-48,cy-48,cx+48,cy+48)),dtype=float)
    cut[:22,:]=0;cut[-22:,:]=0;cut[:,:22]=0;cut[:,-22:]=0
    alpha=np.clip((cut-44)/176,0,1)
    face=Image.fromarray((38+alpha*182).astype('uint8')).resize((192,192),Image.Resampling.LANCZOS)
    stream=BytesIO();face.convert('RGB').save(stream,format='PNG');data=stream.getvalue()
    doc.setdefault('images',[]).append(dict(name=mat['name']+'-ink',mimeType='image/png',bufferView=len(doc['bufferViews'])))
    doc['bufferViews'].append(dict(buffer=0,byteOffset=len(blob),byteLength=len(data)));blob.extend(data);blob.extend(bytes(-len(blob)%4))
    doc.setdefault('textures',[]).append(dict(source=len(doc['images'])-1))
    mat['pbrMetallicRoughness']['baseColorTexture']={'index':len(doc['textures'])-1}

def index(doc,name):return next(num for num,node in enumerate(doc['nodes']) if node['name']==name)
def clip(asset,name,tracks):
    doc=asset[0];anim=dict(name=name,samplers=[],channels=[])
    for number,(node,path,duration,target) in enumerate(tracks):
        address=index(doc,node);base=doc['nodes'][address].get(path,[0,0,0,1] if path=='rotation' else [0,0,0]);values=[base,target]
        anim['samplers'].append(dict(input=acc(asset,[0,duration],'SCALAR'),output=acc(asset,values,'VEC4' if path=='rotation' else 'VEC3'),interpolation='LINEAR'))
        anim['channels'].append(dict(sampler=number,target=dict(node=address,path=path)))
    doc.setdefault('animations',[]).append(anim)

def planar(asset):
    doc=asset[0];case=doc['meshes'][doc['nodes'][index(doc,'case')]['mesh']]
    for prim in case['primitives']:
        attrs=prim['attributes'];verts=decode(asset,attrs['POSITION']).copy()
        attrs['TEXCOORD_1']=attrs['TEXCOORD_0']
        attrs['TEXCOORD_0']=acc(asset,np.clip(verts[:,[0,2]]/10.96+.5,0,1),'VEC2')
    mat=next(mat for mat in doc['materials'] if mat['name']=='case');mat['pbrMetallicRoughness'].pop('baseColorTexture')
    mat['emissiveTexture']['texCoord']=1
    return mat

def edge_light(asset,mat):
    doc,blob=asset
    data=Path('edge-rgb.png').read_bytes()
    doc['images'].append(dict(name='edge-rgb',mimeType='image/png',bufferView=len(doc['bufferViews'])))
    doc['bufferViews'].append(dict(buffer=0,byteOffset=len(blob),byteLength=len(data)))
    blob.extend(data);blob.extend(bytes(-len(blob)%4))
    doc['textures'].append(dict(source=len(doc['images'])-1))
    mat.update(emissiveTexture={'index':len(doc['textures'])-1},emissiveFactor=[.31]*3)

def pad_variants():
    asset=read('parts/base.glb');doc=asset[0];spread=[]
    for mat in doc['materials']:
        mat.pop('doubleSided',None)
        if mat['name']=='case':edge_light(asset,mat)
        if mat['name'].startswith('cap-'):mat['pbrMetallicRoughness']['baseColorFactor']=[*palette[mat['name']][0],1]
        if mat['name']=='led-lit':mat['emissiveFactor']=[.97,.97,.97]
        if mat['name']=='usb-tab':mat['emissiveFactor']=[.42,.42,.42]
    for number in range(1,13):
        name=f'cap-{number}';stem='stem' if number==1 else f'stem-{number}'
        xx,yy,zz=doc['nodes'][index(doc,name)]['translation']
        clip(asset,f'lift-{number}',[(name,'translation',.5,[xx,yy+2.6,zz]),(name,'rotation',.5,[math.sin(.165),0,0,math.cos(.165)])])
        clip(asset,f'press-{number}',[(name,'translation',.12,[xx,yy-.28,zz]),(stem,'translation',.12,[xx,-.28,zz])])
        spread.append((name,'translation',.8,[xx*1.3,yy+3.6+(number%4)*.45,zz*1.3]))
    clip(asset,'all-off',spread)
    for name,angle,axis in [('knob',-125,1),('roller',63,0)]:
        half=math.radians(angle)/2;quat=[0,0,0,math.cos(half)];quat[axis]=math.sin(half)
        clip(asset,name+'-turn',[(name,'rotation',.8 if axis else .4,quat)])
    write('creator-micro',asset)
    off=deepcopy(asset);unplug=off[0];cable=index(unplug,'cable');mesh=unplug['nodes'].pop(cable)['mesh'];unplug['meshes'].pop(mesh)
    for node in unplug['nodes']+unplug['scenes']:
        for key in ['children','nodes']:
            if key in node:node[key]=[num-int(num>cable) for num in node[key] if num!=cable]
        if node.get('mesh',-1)>mesh:node['mesh']-=1
    for anim in unplug['animations']:
        for channel in anim['channels']:
            if channel['target']['node']>cable:channel['target']['node']-=1
    for number in reversed(range(len(unplug['materials']))):
        if unplug['materials'][number]['name'] not in ['cable','cord']:continue
        unplug['materials'].pop(number)
        for group in unplug['meshes']:
            for prim in group['primitives']:prim['material']-=int(prim['material']>number)
    write('creator-micro-unplugged',off)
    for option in ['lit','translucent','transmission']:
        version=deepcopy(asset);model=version[0];case=planar(version);pbr=case['pbrMetallicRoughness'];pbr.update(metallicFactor=0,roughnessFactor=.49,baseColorFactor=[.746,.739,.723,1])
        if option=='lit':
            pbr.update(baseColorFactor=[.19,.187,.184,1],roughnessFactor=.59)
            for prim in model['meshes'][model['nodes'][index(model,'case')]['mesh']]['primitives']:
                attrs=prim['attributes'];points=decode(version,attrs['POSITION']).copy()*10
                upward=decode(version,attrs['NORMAL'])[:,1].copy()
                distance=np.linalg.norm(np.maximum(abs(points[:,[0,2]])-40,0),axis=1)
                shade=np.select([points[:,1]<-8.5,upward<.3,distance<6.99,upward<.96],[.78,.54,.53,1.0],default=.82)
                attrs['COLOR_0']=acc(version,np.repeat(shade[:,None],3,axis=1),'VEC3')
            for mat in model['materials']:
                value=.62 if mat['name'].startswith('cap-') else {'leds':.5,'case':.58}.get(mat['name'])
                if value:mat['emissiveFactor']=[value]*3
        elif option=='translucent':
            case['alphaMode']='BLEND';pbr['baseColorFactor']=[.385,.381,.374,.71];case['doubleSided']=True
        else:
            case['extensions']={'KHR_materials_transmission':{'transmissionFactor':.69},'KHR_materials_volume':{'thicknessFactor':.93,'attenuationDistance':3.9,'attenuationColor':[.83,.88,.94]}}
            shell=next(mat for mat in model['materials'] if mat['name']=='switch-top')
            shell['extensions']={'KHR_materials_transmission':{'transmissionFactor':.42}}
            shell['pbrMetallicRoughness'].update(metallicFactor=0,baseColorFactor=[.55,.54,.56,1])
            shell['pbrMetallicRoughness'].pop('baseColorTexture')
            model['extensionsUsed']=list(case['extensions'])
        write('creator-micro-'+option,version)

def accessories():
    asset=read('parts/base.glb');doc=asset[0];mesh=doc['meshes'][doc['nodes'][index(doc,'cap-1')]['mesh']];primitive=mesh['primitives'][0];blank=doc['materials'][primitive['material']]
    blank.update(name='cap');blank['pbrMetallicRoughness']['baseColorFactor']=[1,1,1,1];primitive['material']=0;mesh['name']='cap'
    blank['pbrMetallicRoughness'].pop('baseColorTexture',None)
    for key in ['images','textures','samplers']:doc.pop(key,None)
    doc.update(nodes=[dict(name='cap',mesh=0)],materials=[blank],meshes=[mesh],scenes=[dict(nodes=[0])]);write('keycap',asset)
    foam=Mesh('foam');outline=Polygon(square(200.8,116,5,8));holes=[]
    for row in range(5):
        for column in range(9):holes.append(square(18.9,18.9,4.35,5)+[(column-4)*21.2,(2-row)*21.2])
    foam.solid(Polygon(outline.exterior,holes),-5.3,1.2);foam.solid(outline,-16,-5.3);foam.save()
    source=json.loads((work/'foam.json').read_text());verts=np.array(source['vertices']);faces=np.array(source['faces']);normals=np.array(source['normals'])
    attrs={'POSITION':acc(asset,verts[faces].reshape(-1,3)[:,[0,2,1]]*[1,1,-1],'VEC3'),'NORMAL':acc(asset,normals[:,[0,2,1]]*[1,1,-1],'VEC3'),'TEXCOORD_0':acc(asset,source['uv'],'VEC2')}
    assert len(normals)<65536
    doc.update(materials=[dict(name='foam',pbrMetallicRoughness=dict(baseColorFactor=[.018,.018,.021,1],roughnessFactor=.96,metallicFactor=0))],nodes=[dict(name='foam',mesh=0)],meshes=[dict(name='foam',primitives=[dict(material=0,attributes=attrs,indices=acc(asset,np.arange(len(normals)),'INDEX'))])])
    photo=Image.open('../reference/keyset-user.png').convert('L')
    for number in range(1,46):
        row,column=divmod(number-1,9);name=f'slot-{number}';xx,zz=(column-4)*2.12,(row-2)*2.12
        mat=deepcopy(blank);mat['name']=name
        if column<3:
            colour=[(0,1,3),(0,2,3),(0,2,4),(1,2,4),(1,3,4)][row][column]
            rgb=np.array(list(bytes.fromhex(colours[colour])))/255;mat['pbrMetallicRoughness']['baseColorFactor']=[*(((rgb+.055)/1.055)**2.4).tolist(),1]
        else:tray_icon(asset,photo,mat,row,column)
        doc['materials'].append(mat);doc['meshes'].append(dict(name=name,primitives=[{**primitive,'material':number}]))
        doc['nodes'].append(dict(name=name,mesh=number,translation=[xx,0,zz]));doc['scenes'][0]['nodes'].append(number)
        for action,height in [('take',-1.2),('raise',1.1)]:clip(asset,f'{action}-{number}',[(name,'translation',.3,[xx,height,zz])])
    write('tray',asset)

if __name__=='__main__':pad_variants();accessories()
