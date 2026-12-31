import json
import math
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation
import mapbox_earcut
from shapely import Point, Polygon, box as rect, orient_polygons
from shapely.affinity import scale as scale_shape
from artwork import mark
from calibrate import centres

work=Path('parts')
work.mkdir(exist_ok=True)
palette={}
objects=[]
def material(name,colour,rough=.5,metal=0,texture=None):
    rgb=np.array(list(bytes.fromhex(colour)))/255
    palette[name]=[np.where(rgb<=.04045,rgb/12.92,((rgb+.055)/1.055)**2.4).round(6).tolist(),rough,metal,texture]

material('case','ffffff',.62,0,'frost.png')
material('plate','ffffff',.49,.37,'silkscreen.png')
material('plate-edge','725135',.47)
material('plate-back','d8d6ce',.58)
material('touch','b4b4b4',.63)
material('hardware','121214',.145,.94)
material('socket','080809',.39,.7)
material('polished','7a7979',.18,.93)
material('sleeve','b8b4ac',.37,.68)
material('fastener','767775',.46,.47)
material('steel','c8c9ca',.32,.76)
material('insert','b69d68',.38,.73)
material('usb','818182',.24,.85)
material('usb-tab','fafaf8',.29,.27)
material('cable','c6c7c7',.55)
material('cord','cbcbca',.6)
material('leds','c5c89a',.32,.08)
material('led-lit','ffffff',.23)
material('ceramic','e2dfd6',.5)
material('foot','27272a',.32,.68)
material('chamfer','6c6c70',.19,.91)
material('foot-ring','ffffff',.8,.48,'grain.png')
material('foot-disc','ffffff',.52,.15,'legend.png')
material('recess','070709',.47,.55)
material('knob','1b1b1c',.55,.26)
material('knob-step','0a0a0c',.53,.56)
material('roller','b8b8b9',.53,.58)
material('roller-bracket','dad9d7',.32,.68)
material('encoder','1b1b1e',.46)
material('switch-housing','121214',.44,.16)
material('switch-top','ffffff',.31,.49,'smoke.png')
material('switch-latch','777779',.24,.56)
material('bearing','cbbb85',.37,.64)
material('stem','d4d3d0',.46)
colours=['a41a1b','ae4059','6b329f','2999aa','31a078']
for num,index in enumerate([0,1,0,1,2,3,1,2,3,4,3,4],1):material('cap-'+str(num),colours[index],.68,0,'matte.png')

def circle(radius,count=64,phase=0):
    angles=np.arange(count)*2*np.pi/count+phase
    return radius*np.stack([np.cos(angles),np.sin(angles)],axis=1)

def square(width,depth,radius,steps=8,flat=0):
    radius=min(radius,width/2-.0001,depth/2-.0001)
    points=[]
    for index,(sx,sy) in enumerate([(1,1),(-1,1),(-1,-1),(1,-1)]):
        angles=np.linspace(index*np.pi/2,(index+1)*np.pi/2,steps+1)
        corner=np.stack([np.cos(angles),np.sin(angles)],axis=1)*radius+[sx*(width/2-radius),sy*(depth/2-radius)]
        points.extend(corner)
        for extra in range(1,flat+1):
            point=corner[-1].copy();point[index%2]*=1-2*extra/(flat+1);points.append(point)
    return np.array(points)

def level(points,height):return np.column_stack([points,np.broadcast_to(height,len(points))])
def rotation(axis,degrees):return Rotation.from_euler(axis,degrees,degrees=True).as_matrix()
def transform(points,loc,rot):return (points if rot is None else points@rot.T)+loc
def tri(flat,ends):return mapbox_earcut.triangulate_float64(np.ascontiguousarray(flat[:,:2]),np.array(ends,dtype=np.uint32)).reshape(-1,3).astype(int)
def normalized(vectors):return vectors/np.maximum(np.linalg.norm(vectors,axis=-1,keepdims=True),1e-10)

class Mesh:
    def __init__(self,name,default=None,uv='plain'):
        self.name=name;self.default=default or name;self.uv=uv
        self.vertices=[];self.triangles=[];self.materials=[];self.chart=[]

    def faces(self,indices,mat=None,chart='top'):
        self.triangles.extend(indices);self.materials.extend([mat or self.default]*len(indices));self.chart.extend([chart]*len(indices))

    def loft(self,rings,loc=(0,0,0),mat=None,rot=None,closed=False,ends=True,labels=None,charts=None):
        start=len(self.vertices);size=len(rings[0]);indices=np.arange(size);after=np.roll(indices,-1)
        for ring in rings:self.vertices.extend(transform(ring,loc,rot))
        for idx in range(len(rings)-1+int(closed)):
            lower=start+idx*size;upper=start+((idx+1)%len(rings))*size
            faces=np.vstack([np.stack([lower+indices,lower+after,upper+after],axis=1),np.stack([lower+indices,upper+after,upper+indices],axis=1)])
            self.faces(faces,(labels or {}).get(idx,mat),(charts or {}).get(idx,'top'))
        if not closed and ends:
            self.faces(tri(rings[0],[size])[:,::-1]+start,(labels or {}).get('low',mat),(charts or {}).get('low','top'))
            self.faces(tri(rings[-1],[size])+start+(len(rings)-1)*size,(labels or {}).get('high',mat),(charts or {}).get('high','top'))

    def lathe(self,profile,loc=(0,0,0),mat=None,count=64,**kwargs):
        self.loft([level(circle(radius,count),height) for radius,height in profile],loc,mat,**kwargs)

    def block(self,loc,size,radius=.15,bevel=0,mat=None,steps=3,rot=None):
        width,depth,height=size;half=height/2
        bevel=min(bevel,half*.96,radius*.92)
        shape=[(0,-half),(0,half)] if not bevel else [(bevel,-half),(.23*bevel,-half+bevel*.29),(0,-half+bevel),(0,half-bevel),(.23*bevel,half-bevel*.29),(bevel,half)]
        self.loft([level(square(width-2*shift,depth-2*shift,radius-shift,steps),height) for shift,height in shape],loc,mat,rot)

    def solid(self,shape,z0,z1,mat=None,loc=(0,0,0),rot=None,top=None):
        shape=orient_polygons(shape)
        loops=[np.array(ring.coords[:-1]) for ring in [shape.exterior,*shape.interiors]]
        ends=np.cumsum([len(loop) for loop in loops]);flat=np.vstack(loops);size=len(flat);start=len(self.vertices)
        self.vertices.extend(transform(np.vstack([level(flat,z0),level(flat,z1)]),loc,rot))
        faces=tri(flat,ends)+start
        self.faces(faces[:,::-1],mat);self.faces(faces+size,top or mat)
        for loop in loops:
            indices=start+np.arange(len(loop));after=np.roll(indices,-1)
            self.faces(np.vstack([np.stack([indices,after,after+size],axis=1),np.stack([indices,after+size,indices+size],axis=1)]),mat);start+=len(loop)

    def save(self,loc=(0,0,0),slope=0):
        coords=np.array(self.vertices,dtype=float);idx=np.array(self.triangles);chart=np.array(self.chart)
        if slope:coords[:,2]-=coords[:,1]*slope
        coords=coords.round(5)
        corners=coords[idx];normals=np.cross(corners[:,1]-corners[:,0],corners[:,2]-corners[:,0]);normals=normalized(normals)
        if np.any(np.linalg.norm(normals,axis=1)<.5):raise ValueError(self.name+' degenerate')
        angles=np.arccos(np.clip((normalized(np.roll(corners,1,axis=1)-corners)*normalized(np.roll(corners,-1,axis=1)-corners)).sum(2),-1,1))
        weights=angles.reshape(-1);indices=idx.reshape(-1);face_ids=np.arange(len(indices))//3
        order=indices.argsort();counts=np.bincount(indices,minlength=len(coords));offsets=counts.cumsum()-counts
        smooth=np.zeros((len(indices),3))
        crease=.947 if self.name in ['case','plate','foot','switch-housing','hardware'] else .69
        for num in range(counts.max()):
            valid=counts[indices]>num
            neighbours=order[offsets[indices[valid]]+num];other=normals[neighbours//3]
            smooth[valid]+=other*(weights[neighbours]*((other*normals[face_ids[valid]]).sum(1)>crease))[:,None]
        smooth=normalized(smooth)
        xy=corners[:,:,:2];uv=xy/110+.5
        if self.uv=='plate':uv=xy/91.84+.5
        if self.uv=='switch':
            vertical=np.where((np.abs(normals[:,0])>np.abs(normals[:,1]))[:,None],xy[:,:,1],xy[:,:,0]);uv=np.stack([vertical/15.25+.5,np.clip((corners[:,:,2]-2.88)/2.54,.02,.98)],axis=2)
        if self.uv=='cap':
            uv=xy/18+.5
            down=corners[:,:,2]<1.4
            uv[down]=.5+xy[down]/np.maximum(abs(xy[down]).max(1,keepdims=True)*2,1e-6)
        if self.uv=='foot':uv=xy*[-1,1]/64.4+.5
        if self.uv=='leather':uv=xy/22+.5
        if self.uv=='case':
            uv=(xy/112+.5)*[.5,.8]+[0,.2];uv[chart=='back',:,0]+=.5
            sides=chart=='side';pts=corners[sides];phase=(np.arctan2(pts[:,:,1],pts[:,:,0])/(2*np.pi)+.375)%1
            seam=np.ptp(phase,axis=1)>.5
            phase[seam]=np.where(phase[seam]<.5,phase[seam]+1,phase[seam])
            uv[sides]=np.stack([np.clip(phase,.001,.999),(pts[:,:,2]+11)/60],axis=2)
        mats=list(dict.fromkeys(self.materials));data=dict(vertices=(coords/10).tolist(),faces=idx.tolist(),normals=smooth.round(5).tolist(),uv=uv.reshape(-1,2).round(6).tolist(),materials=mats,slots=[mats.index(value) for value in self.materials])
        (work/(self.name+'.json')).write_text(json.dumps(data,separators=(',',':')))
        objects.append(dict(name=self.name,loc=(np.array(loc)/10).tolist(),file=self.name))

def caps():
    cap=Mesh('cap-1',uv='cap')
    steps=9;flat=4
    def shape(inset,height):return level(square(18-2*inset,18-2*inset,4-inset,steps,flat),height)
    profile=[(1.38,1.11),(1.12,1.05),(.98,.84),(.98,-2.18),(.91,-2.31),(.78,-2.36),(.17,-2.36),(.055,-2.315),(0,-2.19),(0,2.06),(.024,2.175),(.091,2.279),(.19,2.346),(.31,2.37),(.55,2.37)]
    rings=[shape(shift,height) for shift,height in profile]
    pos=rings[-1][:,:2];unit=normalized(pos)
    for radius,zpos in [(7.44,2.37),(7.17,2.369),(7,2.357),(6.79,2.315),(6.45,2.229),(5.9,2.101),(5,1.915),(4,1.745),(3,1.615),(2,1.523),(1,1.467),(.42,1.452)]:rings.append(level(unit*radius,zpos))
    cap.loft(rings)
    for sign in [-1,1]:
        cap.block((sign*2.85,0,.955),(1.57,3.3,.31),.25,.095,steps=3)
        cap.block((sign*2.85,0,-.76),(1.15,2.93,3.15),.14,.105,steps=3)
    cap.save([*centres[0],7.91]);
    for number,pos in enumerate(centres[1:],2):objects.append(dict(name='cap-'+str(number),loc=[pos[0]/10,pos[1]/10,.791],file='cap-1'))

def switches():
    body=Mesh('switch-housing',uv='switch')
    body.loft([level(square(width,depth,radius,3),height) for width,depth,radius,height in [(12.55,13.3,.68,.02),(13.05,13.68,.74,.3),(13.54,14.13,.84,2.1),(14.85,14.95,.93,2.3),(15.03,15.13,.98,2.46),(15.03,15.13,.98,2.92),(14.7,14.8,.9,3.05)]])
    body.loft([level(square(width,depth,radius,5),height) for width,depth,radius,height in [(14.45,14.44,1.18,3.05),(14.45,14.44,1.18,3.19),(14.36,14.35,1.17,3.29),(13.64,13.4,1.2,4.82),(13.18,12.97,1.12,5.04),(12.73,12.5,1.05,5.14)]],mat='switch-top')
    for sign in [-1,1]:
        for key in [-1,1]:
            body.block((sign*6.97,key*3.25,1.64),(.38,2.84,2.75),.12,.075,'switch-top',2)
            body.block((sign*7.19,key*3.25,.42),(.29,2.89,.29),.06,0,'switch-latch',2)
            body.block((sign*7.42,key*3.25,2.54),(.2,1.25,1.17),.06,0,'socket',2)
            body.block((sign*7.38,key*3.25,2.99),(.17,1.53,.09),.04,0,'switch-latch',1)
            body.block((key*4.41,sign*7.148,3.33),(1.41,.145,.28),.055,.04,'switch-latch',2)
            body.block((key*4.41,sign*7.118,3.58),(1.25,.12,.23),.045,.04,'switch-housing',2)
            body.block((key*4,sign*6.94,1.25),(.32,.14,.74),.05,0,'socket',1)
        body.block((sign*6.98,0,1.38),(.65,3.25,2.62),.15,.06,steps=2)
        if sign<0:body.block((-6.98,0,4.17),(.67,3.16,1.78),.18,.08,'stem',2)
        body.block((0,sign*7.02,1.39),(4.06,.48,1.7),.14,0,steps=2)
        body.block((0,sign*7.05,.27),(.85,.26,.31),.08,0,'chamfer',1)
    body.lathe([(5.12,5.13),(5.12,5.36),(4.91,5.53)],mat='switch-top',count=32)
    body.save([*centres[0],0])
    stem=Mesh('stem')
    shape=Polygon(square(8.32,5.87,1.04,5))
    for sign in [-1,1]:shape=shape.difference(Polygon(square(1.27,3.08,.17,3)+[sign*2.85,0]))
    stem.solid(shape,5.53,8.71);stem.save([*centres[0],0])
    for number,pos in enumerate(centres[1:],2):
        for name in ['switch-housing','stem']:objects.append(dict(name=name+'-'+str(number),loc=[pos[0]/10,pos[1]/10,0],file=name))

def enclosure():
    case=Mesh('case',uv='case')
    def contour(outer,inner,notch,height):
        def edge(size,rad,cut):
            points=square(size*2,size*2,rad,20)
            return np.vstack([[-cut,size],points[21:],points[:21],[cut,size]])
        outside=edge(outer,outer-41,notch+.7)
        inside=edge(inner,inner-39.9,notch+.4)[::-1]
        left=[[-notch-.14,outer-.14],[-notch,outer-.43],[-notch,outer-1.21],[-notch+.11,outer-1.39],[-notch+.47,outer-1.48],[-notch+.57,outer-1.62],[-notch+.57,inner+.64],[-notch+.45,inner+.29],[-notch,inner+.13]]
        return level(np.vstack([outside,np.array(left)*[-1,1],inside,np.array(left)[::-1]]),height)
    base=[(50.65,-9.85),(50.75,-9.82),(51.06,-9.51),(51.16,-9.49),(53.87,-9.49),(53.97,-9.45),(54.69,-8.73),(54.73,-8.63),(54.73,-7.16)]
    case.loft([level(square(2*size,2*size,size-41,20),height) for size,height in base],charts={'low':'back',**{num:'back' if num<6 else 'side' for num in range(8)}})
    rim=[(54.73,46.05,6.53,-7.16),(54.73,46.05,6.53,-1.47),(54.8,46.05,6.53,-1.37),(54.78,46.05,6.53,-1.29),(54.17,46.05,6.53,-.68),(54.08,46.16,6.61,-.59),(54.05,46.97,6.64,-.56),(53.89,47.13,6.8,-.4),(53.79,47.23,6.9,-.36)]
    rings=[contour(*row) for row in rim]
    case.loft(rings,charts={0:'side',1:'side'})
    shelf=Polygon(square(92.1,92.1,6.15,20),[square(88.2,88.2,4.2,20)]).difference(rect(-6.63,42,6.63,48))
    case.solid(shelf,-7.16,-1.46)
    case.save()
    plate=Mesh('plate',uv='plate')
    plate.loft([level(square(width,width,width/2-39.92,18),height) for width,height in [(91.71,-1.46),(91.84,-1.395),(91.84,-.055),(91.73,0)]],mat='plate-edge',labels={'high':'plate','low':'plate-back',2:'plate'})
    for cx,cy in [(-28.45,-28.65),(28.5,-31.73)]:
        plate.lathe([(6,.002),(5.96,.044),(5.88,.062),(5.8,.009),(5.8,.002)],(cx,cy,0),'touch',72,closed=True)
    for xx in [-4.24,4.24]:
        for yy in [44.52,40.92]:
            plate.block((xx,yy,.025),(1.25,2.26,.045),.59,0,'insert',6)
            plate.block((xx,yy,.058),(.62,1.34,.024),.3,0,'socket',6)
        plate.lathe([(.42,.003),(.42,.018)],(xx*.69,40.95,0),'socket',24)
    plate.save()
    screws=Mesh('hardware')
    for xx in [-39.3,39.3]:
        for yy in [-39.3,39.3]:
            loc=(xx,yy,0)
            rings=[level(circle(radius,48),height) for radius,height in [(2.31,.006),(2.47,.12),(2.5,.19),(2.5,2.96),(2.47,3.04),(2.35,3.16),(2.28,3.2),(1.82,3.2)]]
            phase=math.radians(12+xx*.4+yy*.64)
            for radius,height in [(1.59,3.2),(1.46,3.07),(1.46,1.36),(1.36,1.29)]:
                hexagon=circle(radius,6,phase);rings.append(level(np.vstack([np.linspace(point,hexagon[(index+1)%6],8,endpoint=False) for index,point in enumerate(hexagon)]),height))
            screws.loft(rings,loc,labels={4:'polished',5:'polished',9:'socket',10:'socket','high':'socket'})
            screws.lathe([(2.43,-7.14),(2.43,-6.69),(2.14,-6.62),(2.14,-1.46)],loc,'insert',32)
            screws.lathe([(1.38,-7.16),(1.38,-7.14)],loc,'steel',24)
            screws.lathe([(2.08,-9.87),(2.45,-9.855),(2.45,-9.85),(1.18,-9.85),(1.18,-9.87),(1.39,-9.94),(1.97,-9.94)],loc,'sleeve',48,closed=True,labels={4:'steel',6:'steel'})
            screws.lathe([(1.18,-9.87),(1.18,-9.85)],loc,'fastener',40)
    screws.save()
    leds=Mesh('leds')
    for index in range(3):
        rot=rotation('z',31);loc=np.array([25.15+index*3.35,-22.32,0])
        leds.block(loc+[0,0,.28],(1.29,2.52,.54),.07,.045,'ceramic',2,rot)
        for sign in [-1,1]:leds.block(loc+rot@[0,sign*1.02,.31],(1.33,.58,.58),.065,.045,'steel',2,rot)
        leds.block(loc+[0,0,.751],(1.22,1.36,.43),.1,.049,'leds' if index else 'led-lit',3,rot)
    leds.save()

def turners():
    knob=Mesh('knob')
    def half(radius,high):
        angle=np.linspace(-np.pi/2,np.pi/2,61)+(np.pi if high else 0)
        return radius*np.stack([np.cos(angle),np.sin(angle)],axis=1)
    for high in [True,False]:
        height=18.53 if high else 15.53
        knob.loft([level(half(radius,high),value) for radius,value in [(8.83,0),(9,.09),(9.06,.23),(9.06,height-.12),(9.025,height-.037),(8.94,height)]],labels={'high':'knob' if high else 'knob-step'})
    knob.save((28.68,28.68,6.02))
    encoder=Mesh('encoder');loc=np.array([28.68,28.68,0])
    encoder.block(loc+[0,0,2.16],(13.55,13.55,4.3),1.15,.15,steps=5)
    encoder.block(loc+[0,0,4.47],(13.58,13.58,.34),1.15,.07,'steel',5)
    encoder.lathe([(5.64,4.64),(5.64,5.08),(5.14,5.48),(4.45,5.48),(4.45,6.02)],loc,'hardware',48)
    for angle in [0,180]:
        rot=rotation('z',angle)
        encoder.block(loc+rot@[6.87,0,2.84],(.31,10.6,3.59),.12,.055,'steel',2,rot)
        for yy in [-4.34,0,4.34]:encoder.block(loc+rot@[6.87,yy,.56],(.31,1.76 if yy else 2.11,1.02),.09,.035,'steel',2,rot)
    encoder.save()
    roller=Mesh('roller');axis=rotation('y',90)
    channel_count=44
    angles=((np.arange(channel_count)[:,None]+np.array([0,.075,.148,.225,.775,.852,.925]))*2*np.pi/channel_count).ravel()
    unit=np.stack([np.cos(angles),np.sin(angles)],axis=1)
    depths=np.tile([.137,.13,.044,0,0,.044,.13],channel_count)[:,None]
    profile=[(4.9,-6.23,0),(5.78,-6.23,0),(5.91,-6.155,0),(5.96,-6.07,0),(5.96,-4.93,0),(5.96,-4.81,1),(5.96,4.81,1),(5.96,4.93,0),(5.96,6.07,0),(5.91,6.155,0),(5.78,6.23,0),(5.05,6.23,0),(4.91,6.11,0),(4.91,4.88,0),(4.9,4.84,0)]
    roller.loft([level(unit*(radius-depths*knurl),xx) for radius,xx,knurl in profile],rot=axis,closed=True,labels={12:'hardware',13:'encoder',14:'encoder'})
    roller.lathe([(4.91,-5.03),(4.91,5.03)],mat='encoder',rot=axis)
    for sign in [-1,1]:
        roller.lathe([(3.34,-.42),(3.34,.42)],(sign*5.44,0,0),'hardware',48,rot=axis)
        for angle in [0,120,240]:
            rot=rotation('x',angle);roller.block(rot@[sign*5.25,0,4.06],(.47,.35,1.78),.071,.03,'chamfer',2,rot)
    roller.lathe([(4.94,-6.21),(4.94,-6.05),(4.13,-6.05),(4.13,-6.21)],mat='bearing',count=64,rot=axis,closed=True)
    roller_loc=np.array([-28.37,27.36,7.29]);roller.save(roller_loc)
    bracket=Mesh('roller-bracket');base=np.array([-28.52,28.36,0])
    bracket.block(base+[0,0,.627],(16.56,13.76,1.23),.32,.1,'encoder',4)
    bracket.block(base+[0,5.97,4.22],(13.46,1.8,6),.53,.095,'encoder',4)
    bracket.block(base+[0,5.69,7.74],(15.1,1.1,.64),.16,.065,steps=3)
    bracket.block(base+[-5.81,6.23,7.74],(3.25,1.12,.64),.07,.036,steps=2)
    for sign in [-1,1]:
        cheek=rect(-6.8,1.23,6.64,7.41).union(Point(-1,7.39).buffer(3.12,quad_segs=16))
        bracket.solid(cheek,-.37,.37,loc=base+[sign*7.1,0,0],rot=np.array([[0,0,1],[1,0,0],[0,1,0]]))
        bracket.lathe([(2.39,-.53),(2.39,.53)],base+[sign*6.32,-1,7.29],'steel',48,rot=axis)
        end=rect(-5,1.05,5,4.25).buffer(.94,quad_segs=5)
        bracket.solid(end,-.43,.43,'encoder',base+[sign*7.88,0,0],np.array([[0,0,1],[1,0,0],[0,1,0]]))
        for yy in [-4.15,4.15]:bracket.lathe([(.51,-.035),(.51,.035)],base+[sign*8.323,yy,3.57],'socket',20,rot=axis)
    bracket.save()

def connector():
    socket=Mesh('usb');rot=rotation('x',-90)
    centre=(0,46.95,-3.33)
    socket.loft([level(square(width,depth,radius,8),offset) for width,depth,radius,offset in [(8.47,3.31,1.37,-5.37),(8.47,3.31,1.37,-.09),(8.32,3.16,1.32,0),(7.74,2.58,1.11,0),(7.64,2.48,1.1,-.09),(7.64,2.48,1.1,-5.37)]],centre,rot=rot,closed=True)
    socket.block((0,41.49,-3.33),(8.99,.21,3.48),.09,.04,'socket')
    socket.block((0,43.98,-3.33),(6.57,4.89,.72),.27,.08,'encoder')
    for sign in [-1,1]:
        socket.block((sign*3.72,46.38,-1.84),(.72,1.13,.56),.105,.053,'usb-tab',4)
    for xx in np.linspace(-2.66,2.66,12):
        for sign in [-1,1]:socket.block((xx,44.85,-3.33+sign*.37),(.23,2.66,.025),.035,0,'insert',1)
    socket.save()
    board=Mesh('underplate','plate-back')
    for xx,yy in centres:
        board.lathe([(1.65,-3.78),(1.9,-3.54),(1.9,-1.46)],(xx,yy,0),'encoder',20)
        for sign in [-1,1]:
            board.lathe([(.41,-3.04),(.63,-2.86),(.63,-1.51),(.93,-1.51),(.93,-1.46)],(xx+sign*4.56,yy+2.9,0),'steel',12)
        board.block((xx,yy-4.8,-1.86),(3.2,1.42,.8),.09,.04,'ceramic',2)
    board.block((0,34.83,-2.53),(7,7,2.14),.19,.12,'encoder',3)
    for num in range(8):
        for sign in [-1,1]:board.block((sign*3.86,32.03+num*.8,-1.82),(.86,.34,.67),.05,0,'steel',1)
    board.save()
    cable=Mesh('cable')
    cable.loft([level(square(width,depth,radius,9),offset) for width,depth,radius,offset in [(7.41,2.34,1.08,-4.23),(7.41,2.34,1.08,2.72),(6.9,2, .85,2.72),(6.9,2,.85,-4.23)]],centre,'steel',rot,closed=True)
    cable.loft([level(square(width,depth,radius,8),offset) for width,depth,radius,offset in [(8.4,3.9,1.74,2.54),(9.54,5.24,2.03,2.84),(10.08,5.77,2.26,3.32),(10.15,5.85,2.42,4.1),(10.15,5.85,2.42,14.74),(9.88,5.58,2.32,15.42),(9.15,4.9,2.17,15.89)]],centre,rot=rot)
    cable.lathe([(2.42,15.87),(2.42,22.73),(2.28,23.35),(1.98,23.64),(1.72,23.64)],centre,count=40,rot=rot)
    rings=[]
    for fraction in np.linspace(0,1,41):
        distance=70.55+67.69*fraction
        smooth=fraction**2*(3-2*fraction)
        height=-3.33-(14.235+distance*.079)*smooth
        tangent=-.079*smooth-(14.235+distance*.079)*6*fraction*(1-fraction)/67.69
        rings.append(level(circle(1.59,40),0)@rotation('x',-90+math.degrees(math.atan(tangent))).T+[0,distance,height])
    cable.loft([ring@rot for ring in rings],mat='cord',rot=rot)
    cable.save()

def wedge():
    slope=.079
    foot=Mesh('foot');count=160
    profile=[(44.48,-18.18),(44.59,-18.14),(45.62,-17.11),(45.68,-16.96),(45.68,-10.25),(45.28,-9.85)]
    rings=[]
    for radius,height in profile:
        points=circle(radius,count);rings.append(level(points,height-(points[:,1]*slope if height<-12 else 0)))
    foot.loft(rings,labels={0:'polished',1:'chamfer',2:'polished','low':'recess'});foot.save()
    leather=Mesh('foot-ring',uv='leather')
    leather.lathe([(42.64,-19.16),(43.04,-19.08),(43.21,-18.88),(43.21,-18.19),(32.95,-18.19),(32.95,-18.88),(33.09,-19.08),(33.35,-19.16)],count=count,closed=True)
    leather.save(slope=slope)
    disc=Mesh('foot-disc',uv='foot')
    logo=scale_shape(mark(6.23,2.09),-1,1,origin=(0,0)).simplify(.026)
    body=Point(0,0).buffer(32.2,quad_segs=40).difference(logo)
    for shape in body.geoms:disc.solid(shape,-18.65,-18.18,mat='foot-disc')
    disc.save(slope=slope)

if __name__=='__main__':
    caps();switches();enclosure();turners();connector();wedge()
    Path('parts/index.json').write_text(json.dumps(dict(objects=objects,palette=palette,tilt=math.atan(.079))))
