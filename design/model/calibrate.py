import json
import numpy as np
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation
from PIL import Image

views = dict(top='top-official-colours', quarter='three-quarter-official', side='side-official', corner='closeup-corner-low-angle', underside='underside-puck')
pitch = 19.05
centres = [(col * pitch, row * pitch) for row in [1.5,.5,-.5,-1.5] for col in [-1.5,-.5,.5,1.5] if abs(row*col) < 2]
bolt = 39.3
theta = np.linspace(0, 2*np.pi, 361)
def outline(extent, radius, height, centre=(0,0)):
    unit = np.array([np.cos(theta),np.sin(theta)]).T
    return np.column_stack((unit*radius+np.sign(unit)*(extent-radius)+centre, np.broadcast_to(height,theta.shape)))

def axes(az,el,roll):
    az,el,roll=np.radians([az,el,roll]); sin,cos=np.sin,np.cos
    right=[cos(az),sin(az),0]; up=[-sin(az)*sin(el),cos(az)*sin(el),cos(el)]
    return Rotation.from_euler('z',roll).as_matrix()@np.array([right,up,np.cross(right,up)])

def project(params,xyz):
    az,el,roll,cx,cy,scale,inv=params
    local=np.array(xyz).reshape(-1,3)@axes(az,el,roll).T
    return local[:,:2]*[scale,-scale]/(1-local[:,2:3]*inv/1000)+[cx,cy]

initial=dict(top=[0,90,0,960.75,641.55,6.952,0],quarter=[45,26,3,638,395,8.25,.05],side=[-46,8,-3,636,452,8.85,.1],corner=[38,26,2,527,90,14.3,.5],underside=[-115,-46,0,640,400,7.1,.4])

def observations(name,params,dims):
    cap,screw,knob,rim,bottom,puck,slope,roller=dims
    result=[]
    def add(label,calculated,actual):
        result.append([label,np.atleast_1d(calculated),np.atleast_1d(actual)])
    def at(label,xyz,point):add(label,project(params,xyz)[0],point)
    def bounds(label,points,limits):
        coords=project(params,points)
        for key,value,target in zip(['left','top','right','bottom'],[*coords.min(0),*coords.max(0)],limits):
            if target is not None:add(label+' '+key,value,target)
    caps=dict(top=[(894.6,443.1),(1027,443.1),(762.3,575.3),(894.6,575.3),(1027,575.3),(1159.2,575.3),(762.3,707.6),(894.6,707.6),(1027,707.6),(1159.2,707.6),(894.6,840),(1027,840)],quarter=[(744,193),(855,238),(524,205),(635,250),(746,297),(858,343),(414,263),(523,309),(634,355),(748,403),(412,368),(523,415)],corner=[None]*5+[(979,33),None,None,(607,70),(816,131),(237,105),(439,167)],side=[None,None,None,None,None,None,(395,363),None,None,None,(508,384),(747,397)])
    caps['side']=[None,None,(395,363),None,None,None,(508,385),None,None,None,(747,397),(873,391)]
    for index,point in enumerate(caps.get(name,[])):
        if point:at('cap-'+str(index+1),[*centres[index],cap],point)
    screws=dict(top=[(687.4,368.3),(1234,368.3),(687.4,914.7),(1234,914.7)],quarter=[None,(1097,328),(179,379),(638,577)],side=[(150,389),None,(608,492),(1130,453)],corner=[None,None,None,(676,417)],underside=[None,(283,275),(1022,510),(668,682)])
    for num,point in enumerate(screws[name]):
        if point:at('bolt'+str(num),[(num%2*2-1)*bolt,(1-num//2*2)*bolt,screw if name!='underside' else bottom],point)
    if name in ['top','quarter','corner','side']:
        if name!='side':
            for index,point in enumerate(dict(top=[(1135.5,796.8),(1159,796.8),(1182,796.8)],quarter=[(657,506),(676,514),(695,522)],corner=[(673,308),(709,318),(745,328)])[name]):
                at('led'+str(index),[25.15+index*3.35,-22.32,.93],point)
        at('smile',[28.5,-31.73,.04],dict(top=(1159,862),quarter=(621,549),corner=(627,376),side=(1007,476))[name])
        if name!='corner':
            at('figma',[-28.45,-28.7,.04],dict(top=(763,841),quarter=(299,396),side=(616,500))[name])
            bounds('knob',np.vstack([outline(9.05,9.05,knob,(28.68,28.68))[90:271],outline(9.05,9.05,knob-3,(28.68,28.68))]),dict(top=[1097,379,1223,505],quarter=[887,143,1037,None],side=[596,176,749,None])[name])
            at('knob step',[28.68,19.63,knob],dict(top=(1160,505),quarter=(909,206),side=(724,197))[name])
            drum=np.vstack([np.column_stack((np.full_like(theta,xx),27.36+5.96*np.cos(theta),roller+5.96*np.sin(theta))) for xx in [-34.6,-22.14]])
            bounds('roller',drum,dict(top=[718,410,805,492],quarter=[560,112,None,None],side=[222,306,367,None])[name])
    if name!='underside':
        bounds('plate',outline(45.92,6,0),dict(top=[641.5,322.3,1280,961],quarter=[124,None,1156,630],corner=[None,None,None,505],side=[89,None,1190,530])[name])
    bounds('case',np.vstack([outline(54.8,13.8,level) for level in [rim-.95,bottom+.95]]+[outline(53.85,12.85,level) for level in [rim,bottom]]),dict(top=[580,260.5,1341.5,1022.5],quarter=[48,103,1236,735],corner=[None,None,None,684],side=[3,None,1272,629],underside=[152,27,1130,809])[name])
    if name in ['underside','side','quarter']:
        ring=np.vstack([outline(45.68,45.68,bottom-.4),outline(45.68,45.68,bottom-puck+2.23-45.68*slope*np.sin(theta)),outline(44.48,44.48,bottom-puck+.98-44.48*slope*np.sin(theta)),outline(42.64,42.64,bottom-puck-42.64*slope*np.sin(theta))])
        bounds('foot',ring,dict(underside=[354,79,980,641],side=[225,None,1034,650],quarter=[None,None,None,None])[name])
        if name=='underside':
            bounds('disc',outline(32.2,32.2,bottom-puck+.51-32.2*slope*np.sin(theta)),[480,153,897,535])
    return result

def fit(name,dims):
    def errors(params):return np.concatenate([pred-target for label,pred,target in observations(name,params,dims)])
    if name=='top':return initial[name]
    starts=[initial[name]] if name!='underside' else [[69,-39,147,627,436,7.33,.35]]
    return min([least_squares(errors,start,bounds=([-360,-90,-180,-2000,-2000,1,0],[360,90,180,2000,2000,22,4]),loss='linear' if name=='underside' else 'soft_l1',f_scale=2) for start in starts],key=lambda res:res.cost).x.tolist()

def run(dims):
    cameras={}
    for name,filename in views.items():
        params=fit(name,dims)
        width,height=Image.open('../reference/'+filename+'.png').size
        az,el,roll,cx,cy,scale,inv=params
        rotation=axes(az,el,roll)
        distance=1000/inv if inv>.005 else 1000
        cameras[name]=dict(width=width,height=height,rotation=rotation.T.tolist(),location=(rotation[2]*distance/10).tolist(),shift=[(.5-cx/width),(cy-height/2)/width],ortho=width/scale/10 if inv<=.005 else None,lens=36*scale*distance/width,params=params)
        obs=observations(name,params,dims)
        err=[np.linalg.norm(pred-target) for label,pred,target in obs]
        print(name,np.round(params,4),'RMS',round(np.mean(np.square(err))**.5,2),'max',round(max(err),2))
        print(' '.join(label+':'+str(np.round(pred-target,1).tolist()) for label,pred,target in obs if np.linalg.norm(pred-target)>3))
    for name,params,width,height in [('beauty',[32,36,2,816,531,9.7,2.2],1600,1240),('plug',[0,90,0,600,1090,15,0],1200,600)]:
        az,el,roll,cx,cy,scale,inv=params;rotation=axes(az,el,roll);distance=1000/inv if inv else 1000
        cameras[name]=dict(width=width,height=height,rotation=rotation.T.tolist(),location=(rotation[2]*distance/10).tolist(),shift=[(.5-cx/width),(cy-height/2)/width],ortho=width/scale/10 if not inv else None,lens=36*scale*distance/width,params=params)
    json.dump(cameras,open('cameras.json','w'),indent=2)

if __name__=='__main__':run([10.28,3.2,24.55,-.36,-9.85,9.31,.079,7.29])
