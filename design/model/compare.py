from pathlib import Path
import base64
import json
import shutil
import subprocess
import sys
import numpy as np
from PIL import Image, ImageChops
from calibrate import views, observations, centres, project
from package import read, decode

dest=Path('compare');dest.mkdir(exist_ok=True)
source=Path('parts')
details={'roller':('quarter',(546,98,711,207)), 'knob':('quarter',(866,126,1066,402)), 'switch':('side',(418,419,593,494)), 'dish':('corner',(273,85,599,316)), 'case-corner':('corner',(463,290,869,709)), 'usb':('top',(864,230,1053,389)), 'foot':('underside',(389,62,972,613)), 'leds':('corner',(535,275,795,470)), 'encoder':('side',(172,282,391,452))}
details.update({'rim':('top',(552,768,852,1068)),'insert':('underside',(176,174,348,363))})

def pair(left,right):
    result=Image.new('RGB',(left.width+right.width,left.height));result.paste(left);result.paste(right,(left.width,0));return result

def reference(name):return Image.open('../reference/'+views[name]+'.png').convert('RGB')

def comparisons():
    for name in views:
        ref=reference(name);render=Image.open(source/(name+'.png')).convert('RGB');assert ref.size==render.size
        pair(ref,render).save(dest/(name+'-pair.png'));Image.blend(ref,render,.5).save(dest/(name+'-overlay.png'))
        ImageChops.difference(ref,render).save(dest/(name+'-difference.png'))
        if name=='top':
            lettering=Image.new('RGB',(1380,560))
            for number,(bounds,turn) in enumerate([((652,465,693,810),Image.Transpose.ROTATE_270),((1230,465,1271,810),Image.Transpose.ROTATE_90)]):
                for pos,image in enumerate([ref,render]):lettering.paste(image.crop(bounds).transpose(turn).resize((1380,140),Image.Resampling.LANCZOS),(0,(number*2+pos)*140))
            lettering.save(dest/'detail-print.png')
        for label,(view,bounds) in details.items():
            if view==name:
                crop=pair(ref.crop(bounds),render.crop(bounds));scale=max(1,min(4,round(1200/crop.width)))
                crop.resize((crop.width*scale,crop.height*scale),Image.Resampling.LANCZOS).save(dest/('detail-'+label+'.png'))
    if (source/'beauty.png').exists():shutil.copyfile(source/'beauty.png',dest/'beauty.png')
    if (source/'plug.png').exists():
        real=Image.open('../reference/owner-photo-top.png').convert('RGB').crop((464,0,696,239))
        model=Image.open(source/'plug.png').convert('RGB').crop((380,0,820,453))
        pair(real.resize(model.size,Image.Resampling.LANCZOS),model).save(dest/'detail-plug.png')

def ink_lit():
    model=base64.b64encode(Path('creator-micro-lit.glb').read_bytes()).decode()
    script=source/'gradient.js'
    script.write_text('''
const hues=['#FF6A5E','#FFB347','#FFEE58','#6BFF8F','#5CEBFF','#6E93FF','#C46BFF','#FF6BC8','#FF6A5E'];
Insert(ink.page,{kind:'rectangle',id:'art-glow',name:'Swirl',x:-700,y:0,width:512,height:512,appearance:{fills:[{source:{type:'gradient',shape:'angular',from:{x:.5,y:.5},to:{x:.5,y:0},side:{x:1,y:.5},stops:hues.map((color,index)=>({offset:index/8,color}))}}]}});
Insert(ink.page,{kind:'frame',id:'preview',name:'Lights',x:0,y:0,width:900,height:800,fill:'#19191D'});
Command({op:'put_asset',id:'pad',asset:{mime:'model/gltf-binary',data:'MODEL'}});
Insert('preview',{kind:'rectangle',name:'Lit case',x:0,y:0,width:900,height:800,appearance:{fills:[{source:{type:'model',model:{asset:'pad',camera:{yaw:-12,pitch:60,lens:85,distance:40,target:[0,0,-.6]},light:{yaw:-38,pitch:58,strength:.22,fill:.16,shadow:.3},artwork:[{material:'case',layer:'art-glow'}]}}}]}});
'''.replace('MODEL',model))
    try:
        subprocess.run(['/Applications/Ink.app/Contents/MacOS/ink-cli',str((source/'gradient.ink').resolve()),'-c','.run '+str(script.resolve()),'-c','.export '+str((dest/'ink-lit.png').resolve())+' preview --force'],check=True,timeout=100)
    finally:script.unlink()

def colours():
    data={}
    for name,path,points in [('reference',Path('../reference/top-official-colours.png'),[(894,442),(1026,442),(1026,575),(1159,575),(1159,707)]),('ink',dest/'ink-design.png',[(414,430),(485,430),(485,494),(555,494),(558,557)])]:
        pixels=np.array(Image.open(path).convert('RGB'))
        samples=[np.median(pixels[yy-10:yy+10,xx-10:xx+10],(0,1)).astype(int).tolist() for xx,yy in points]
        data[name]=dict(file=str(path),points=points,medianRGB=samples)
    data['worstChannel']=int(abs(np.subtract(data['reference']['medianRGB'],data['ink']['medianRGB'])).max())
    (dest/'colours.json').write_text(json.dumps(data,indent=2))
    print(data)

def ink():
    ink_lit()
    for name,setting in [('top','0,89,400'),('quarter','45,32,300'),('side','-42,5.1,340'),('design','0,58,85'),('low','-25,10,85'),('tray','0,71,120')]:
        path=(dest/('ink-'+name+'.png')).resolve();model='tray' if name=='tray' else 'creator-micro' if name in ['design','low'] else 'creator-micro-unplugged'
        subprocess.run(['../ink-view.sh',str(path),setting,model+'.glb'],check=True)
        if name not in views:continue
        ref=reference(name);render=Image.open(path).convert('RGB');box={'top':(568,241,1353,1042),'side':(0,148,1280,678),'quarter':(27,71,1257,782)}[name]
        ref=ref.crop(box);ref.thumbnail((860,760),Image.Resampling.LANCZOS);panel=Image.new('RGB',render.size,ref.getpixel((0,0)));panel.paste(ref,((900-ref.width)//2,(800-ref.height)//2));pair(panel,render).save(dest/('ink-'+name+'-pair.png'))
    colours()

def metrics():
    asset=read('creator-micro.glb');doc=asset[0]
    cameras=json.loads(Path('cameras.json').read_text());residuals={};meshes={}
    for node in doc['nodes']:
        if 'mesh' not in node:continue
        points=np.vstack([decode(asset,primitive['attributes']['POSITION']) for primitive in doc['meshes'][node['mesh']]['primitives']])+node.get('translation',[0,0,0])
        meshes[node['name']]=points[:,[0,2,1]]*[10,-10,10]
    for name in views:
        params=cameras[name]['params'];matches=[]
        for label,pred,target in observations(name,params,[10.28,3.2,24.55,-.36,-9.85,9.31,.079,7.38]):
            part,_,direction=label.partition(' ')
            if part in ['case','plate','roller','disc','foot','knob'] and direction in ['left','top','right','bottom']:
                points=meshes[{'disc':'foot-disc'}.get(part,part)]
                if part=='foot':points=np.vstack([points,meshes['foot-ring']])
                if part=='plate':points=points[abs(points[:,2])<.01]
                if part=='knob':points=points[points[:,2]>21.38]
                coords=project(params,points);pred=np.array([dict(zip(['left','top','right','bottom'],[*coords.min(0),*coords.max(0)]))[direction]])
            error=float(np.linalg.norm(pred-target));matches.append(dict(feature=label,reference=target.tolist(),projected=pred.round(3).tolist(),error=round(error,3)))
        errors=[item['error'] for item in matches];rms=round(float(np.mean(np.square(errors))**.5),3)
        residuals[name]=dict(rms=rms,worst=max(errors),observations=matches)
        print(name,rms,max(errors),max(matches,key=lambda item:item['error'])['feature'])
    params=cameras['top']['params'];edges=[]
    for number,(cx,cy) in enumerate(centres,1):
        vertices=project(params,meshes['cap-'+str(number)])
        centre=np.array([[762.3,894.6,1027,1159.2][round(cx/19.05+1.5)],[840,707.6,575.3,443.1][round(cy/19.05+1.5)]])
        edges.extend((np.r_[vertices.min(0)-centre,vertices.max(0)-centre]-[-62.5,-62.5,62.5,62.5]).tolist())
    residuals['top']['maxCapEdgePixels']=float(max(abs(np.array(edges))))
    print('Top maximum key bounding-box error',residuals['top']['maxCapEdgePixels'])
    (dest/'landmarks.json').write_text(json.dumps(residuals,indent=2))

if __name__=='__main__':
    if 'ink' in sys.argv:ink()
    elif 'lit' in sys.argv:ink_lit()
    else:comparisons();metrics()
