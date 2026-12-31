import math
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
from shapely import Point, LineString, unary_union, box
from shapely.affinity import scale, translate
from scipy.ndimage import gaussian_filter

font_path=str(Path.home()/'Library/Fonts/Archivo-VariableFont_wdth,wght.ttf')

def grotesk(size,weight,width):
    font=ImageFont.truetype(font_path,size)
    font.set_variation_by_axes([weight,width])
    return font

def mark(unit,width):
    shapes=[]
    for level in [-1,0,1]:
        if level==1:
            shapes.append(LineString([(-unit,2*unit),(unit,2*unit)]).buffer(unit,quad_segs=24))
        elif level==0:
            shapes.extend([Point(unit,0).buffer(unit,quad_segs=24),LineString([(-unit,0),(0,0)]).buffer(unit,quad_segs=24)])
        else:shapes.append(Point(-unit,-2*unit).buffer(unit,quad_segs=24))
    shell=unary_union(shapes+[box(-unit,-2*unit,0,2*unit)])
    edges=[shell.boundary,LineString([(0,3*unit),(0,-2*unit)]),LineString([(-unit,unit),(unit,unit)]),LineString([(-unit,-unit),(0,-unit)]),Point(unit,0).buffer(unit,quad_segs=24).boundary]
    return unary_union([edge.buffer(width/2,quad_segs=8) for edge in edges])

def draw_shape(draw,shape,ink,base):
    draw.polygon(list(shape.exterior.coords),fill=ink)
    for ring in shape.interiors:draw.polygon(list(ring.coords),fill=base)

def text_image(text,width,height):
    font=grotesk(220,542,107)
    left,top,right,bottom=font.getbbox(text)
    mask=Image.new('L',(right-left,bottom-top))
    ImageDraw.Draw(mask).text((-left,-top),text,font=font,fill=255)
    return mask.resize((round(width),round(height)),Image.Resampling.LANCZOS)

def plate():
    size=4096
    factor=size/91.84
    colour=(207,207,207); ink=(8,8,9)
    art=Image.new('RGB',(size,size),colour)
    draw=ImageDraw.Draw(art)
    for text,offset,length,angle in [('Work Louder x Figma © 2024',-41.09,38.63,90),('Little Big Shortcuts',41.78,25.34,-90)]:
        mask=text_image(text,length*factor,2.64*factor).rotate(angle,expand=True)
        art.paste(ink,(int(size/2+offset*factor-mask.width/2),int((size-mask.height)/2)),mask)
    logo=scale(mark(1.267,.57),factor,-factor,origin=(0,0))
    draw_shape(draw,translate(logo,size/2-28.32*factor,size/2+28.73*factor),ink,colour)
    def disk(cx,cy,radius,stroke=0):
        box=[size/2+value*factor for value in (cx-radius,cy-radius,cx+radius,cy+radius)]
        draw.ellipse(box,fill=None if stroke else ink,outline=ink,width=round(stroke*factor))
    cx,cy=28.5,31.73
    disk(cx,cy,4.55,.655)
    for sign in [-1,1]:disk(cx+sign*1.38+.37,cy-.93+sign*.54,.394)
    radius=2.79
    draw.arc([size/2+value*factor for value in (cx-radius,cy-radius,cx+radius,cy+radius)],17,205,fill=ink,width=round(.59*factor))
    for pos in [-28.45,28.5]:
        center=28.65 if pos<0 else 31.73
        draw.ellipse([size/2+value*factor for value in (pos-6,center-6,pos+6,center+6)],outline='#c8c8ca',width=3)
    art.resize((2048,2048),Image.Resampling.LANCZOS).save('silkscreen.png')

def foot():
    size=2048
    art=Image.new('RGB',(size,size),(70,70,72));font=grotesk(72,402,100)
    phrase='Work Louder x Figma © 2024 - Little Big Shortcuts - '
    total=font.getlength(phrase)
    for repeat in range(3):
        offset=0
        for char in phrase:
            length=font.getlength(char)
            angle=(repeat+(offset+length/2)/total)*120-55
            offset+=length
            tile=Image.new('L',(100,100)); ImageDraw.Draw(tile).text((50,50),char,255,font=font,anchor='mm')
            tile=tile.rotate(-angle,Image.Resampling.BICUBIC)
            art.paste((227,226,229),(round(974+905*math.sin(math.radians(angle))),round(974-905*math.cos(math.radians(angle)))),tile)
    art.resize((1024,1024),Image.Resampling.LANCZOS).save('legend.png')
    noise=np.random.default_rng(753).normal(size=(512,512))
    grain=gaussian_filter(noise,(1.8,2.5),mode='wrap')*52+noise*3
    Image.fromarray(np.clip(17+grain,3,39).astype('uint8')).save('grain.png')

def frost():
    size=768
    grid=(np.arange(size)+.5)/size
    xx,yy=np.meshgrid((grid-.5)*112,(grid-.5)*112)
    def gauss(val,delta):return np.exp(-.5*(val/delta)**2)
    def rounded(extent,radius):
        dx,dy=np.abs(xx)-extent+radius,np.abs(yy)-extent+radius
        return np.hypot(np.maximum(dx,0),np.maximum(dy,0))+np.minimum(np.maximum(dx,dy),0)-radius
    def rgb(arr):return Image.fromarray(np.clip(arr[:,:,None]+[2,1,0],0,255).astype('uint8'))
    edge=rounded(54.8,13.8);lip=rounded(46.14,6.24)
    top=158+7*gauss(edge+1.7,4)+6*gauss(edge+.27,.39)-6*gauss(lip-1.63,1.6)+15*gauss(lip-.94,.19)+19*gauss(lip-.19,.3)
    notch=np.clip((7.2-abs(xx))*1.9,0,1)*np.clip((-yy-44)*.65,0,1)
    top+=notch*(16+16*gauss(abs(xx)-5.28,.48)+16*gauss(yy+47,1.62)-25*gauss(yy+54,.45))
    back=189-9*gauss(rounded(46,6)+1,2)-24*gauss(np.hypot(xx,yy)-40,4)+10*gauss(edge+1,1.7)+12*gauss(rounded(50.85,9.85),.26)
    back-=notch*(9+16*gauss(abs(xx)-5.9,.46))
    insert=np.hypot(abs(xx)-39.3,abs(yy)-39.3)
    back+=10*gauss(insert-2.6,.8)-25*gauss(insert,3.2)
    around,depth=np.meshgrid(np.linspace(-.75*np.pi,1.25*np.pi,1536),np.linspace(1.0,-11,192))
    side=182+7*gauss(depth+1.52,1.3)+12*gauss(depth+1.28,.21)+7*gauss(depth+8.42,.43)+4*gauss(depth+7.3,1.65)
    side+=np.clip((.152-abs(around-np.pi/2))*63,0,1)*21
    def scatter(angle):
        front=np.exp(3.5*(np.cos(angle+1.30)-1))
        right=np.exp(4.6*(np.cos(angle+.068)-1))
        violet=np.exp(2.8*(np.cos(angle-2.18)-1))
        return np.stack([.70*right+.45*violet,front+.14*violet,.96*front+1.14*right+.82*violet],axis=-1)
    angle=np.arctan2(-yy,xx)
    along=np.minimum(abs(xx),abs(yy))
    pool=gauss(along-9.525,4.1)+.69*gauss(along-28.575,4.3)
    rim_strength=(.34+.24*pool)*gauss(lip-3.5,3.8)*(1-notch*.92)
    back_strength=(.46+.64*pool)*gauss(lip+1.1,5.8)*(1-notch*.75)
    top-=gauss(lip-2.75,3.3)*(25+11*pool)*(1-notch)
    back-=back_strength*24
    offset=(around+np.pi/4)%(np.pi/2)-np.pi/4
    distance=offset*(41/np.arctan2(41,54.73))
    hot=gauss(distance+3,3.1)+gauss(distance-16.1,3.2)+.42*gauss(distance-34.5,4)
    core=gauss(depth+4.85,1.44)*hot
    haze=gauss(depth+4.8,3.95)*(.52+.28*gauss(distance-8,20))
    band=gauss(depth+2.16,.76)*gauss(around+.34,.33)
    strength=.60*haze+.59*core+.49*band+.25*gauss(around+.10,.5)*gauss(depth+5,3.4)
    side-=haze*24+core*4+band*24
    atlas=Image.new('RGB',(1536,960));atlas.paste(rgb(top));atlas.paste(rgb(back),(768,0));atlas.paste(rgb(side),(0,768))
    atlas.save('frost.png',optimize=True)
    glow=Image.new('RGB',atlas.size)
    for coords,light,origin in [(angle,rim_strength,(0,0)),(angle,back_strength,(768,0)),(around,strength,(0,768))]:
        radiance=np.clip(scatter(coords)*light[:,:,None],0,1)
        srgb=np.where(radiance<=.0031308,12.92*radiance,1.055*radiance**(1/2.4)-.055)
        glow.paste(Image.fromarray(np.rint(srgb*255).astype('uint8')),origin)
    glow.save('edge-rgb.png',optimize=True)

def plastic():
    rng=np.random.default_rng(290)
    xx,yy=np.meshgrid(np.linspace(-9,9,384),np.linspace(-9,9,384))
    radius=np.hypot(xx,yy)
    diffuse=253.5-5.7/(1+np.exp((radius-6.91)*7))+rng.normal(size=xx.shape)*1.5
    Image.fromarray(np.clip(diffuse,238,255).astype('uint8')).save('matte.png')
    xx,yy=np.meshgrid(np.linspace(-7.625,7.625,512),np.linspace(0,1,96))
    def ridge(value,spread):return np.exp(-.5*(value/spread)**2)
    light=34+14*ridge(yy-.73,.13)-9*ridge(yy-.88,.05)-17*ridge(yy-.23,.17)
    light+=ridge(abs(xx)-4.51,.87)*ridge(yy-.64,.18)*22+ridge(yy-.795,.025)*12
    Image.fromarray(np.clip(light,12,98).astype('uint8')).save('smoke.png')

if __name__=='__main__':
    plate();foot();frost();plastic()
