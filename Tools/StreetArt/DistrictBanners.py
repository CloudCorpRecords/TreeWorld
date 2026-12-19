"""Print atlas and low-poly double-faced street banners, in Unreal centimetres."""
import json
import math
import random
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont


HERE=Path(__file__).resolve().parent
WORK=HERE.parents[1]/'Saved/AIReview/district-landmarks'
NAMES=('EXCHANGE','WORKS','FREIGHT','VIADUCT','MARKET','JUNCTION')
PALETTES=[
    ('#123646','#159790','#ff6b3e','#ffca78'),
    ('#302838','#a73231','#f5602d','#ffd668'),
    ('#132e49','#2168a0','#24b6bd','#ffc559'),
    ('#1f2541','#5d4985','#ee6850','#ffc97b'),
    ('#11383a','#147e63','#ee4130','#ffbc36'),
    ('#17283c','#315e61','#da8535','#ffd242')]
PAPER='#fff0cc'
METAL=['#162329','#526066','#aa804e','#e7c48e']


def panel(i):
    dark,mid,pop,gold=PALETTES[i]
    rng=random.Random(i+341)
    image=Image.new('RGB',(464,976),dark)
    draw=ImageDraw.Draw(image)
    rect,poly,line,oval=draw.rectangle,draw.polygon,draw.line,draw.ellipse

    def title(word,x,y,w,h,ink):
        mask=Image.new('L',(2100,400))
        font=ImageFont.truetype('C:/Windows/Fonts/arialnb.ttf',275)
        ImageDraw.Draw(mask).text((5,0),word,font=font,fill=255)
        mask=mask.crop(mask.getbbox()).resize((w,h),Image.Resampling.LANCZOS)
        image.paste(ink,(x,y,x+w,y+h),mask)

    def facades(x,y,w,h,color,highlight):
        rect((x,y,x+w,y+h),color)
        for dx in range(7,w-6,13):
            for dy in range(9,h-8,20):
                if rng.random()<.63:rect((x+dx,y+dy,x+dx+4,y+dy+10),highlight)

    # A common municipal print system with a different railway-poster scene per street.
    rect((0,0,464,682),mid)
    oval((69,334,395,660),gold)
    for y in range(390,640,37):
        x=rng.randrange(-50,340)
        rect((x,y,x+rng.randint(30,175),y+3),PAPER)
    if i==0:
        for x in range(0,464,48):facades(x,rng.randrange(480,600),48,205,pop,mid)
        for x,y,w in [(-15,452,81),(90,505,49),(160,413,88),(347,461,72),(279,548,42),(446,386,80)]:
            rect((x+w//2-2,y-65,x+w//2+2,y),dark)
            rect((x+15,y-22,x+w-15,y+14),dark)
            facades(x,y,w,280,dark,mid)
        for h in [0,19,38]:line((0,675-h,464,570-h),gold,5)
    elif i==1:
        for x,y in [(162,444),(243,404),(324,371)]:
            poly([(x,y),(x+29,y),(x+44,638),(x-14,638)],dark)
            rect((x-4,y-4,x+33,y+9),dark)
            for h in (18,39):rect((x,y+h,x+28,y+h+6),pop)
        for x in range(-5,470,90):
            poly([(x,581),(x+88,508),(x+88,700),(x,700)],dark)
            rect((x+12,590,x+78,623),gold)
            for w in range(23,80,14):line((x+w,590,x+w,626),dark,5)
        for y in (639,652):line((0,y,464,y),pop,3)
    elif i==2:
        for x,y in [(88,443),(282,399)]:
            poly([(x-21,653),(x+8,y),(x+28,y),(x+62,653),(x+45,653),(x+17,y+60),(x-6,653)],dark)
            rect((x-79,y,x+172,y+15),dark)
            line([(x-70,y),(x+17,y-52),(x+161,y)],dark,6)
            line((x+125,y,x+125,y+94),dark,4)
            rect((x+92,y+88,x+158,y+118),dark)
        for x,y in [(21,565),(101,565),(195,534),(274,565),(351,565)]:
            rect((x,y,x+72,612),pop)
            for xp in range(x+5,x+70,9):line((xp,y+5,xp,609),dark,3)
        poly([(0,602),(459,582),(410,657),(0,657)],dark)
        for x in range(20,410,32):oval((x,623,x+10,633),gold)
    elif i==3:
        for x in range(0,464,35):rect((x,rng.randrange(535,620),x+33,700),pop)
        for x in range(0,485,31):line((x,385+x*.26,x,437+x*.26),dark,5)
        for offset in (387,416):line((0,offset,464,offset+121),dark,7)
        poly([(0,427),(464,548),(464,586),(0,465)],dark)
        for x,y,w in [(-53,451,189),(136,501,155),(291,541,108),(399,570,92)]:
            rect((x,y,x+w,y+27),dark)
            draw.arc((x,y+10,x+w,y+2*w),180,360,fill=dark,width=25)
            for side in (x,x+w-23):rect((side,y+22,side+23,695),dark)
        line((0,661,464,610),gold,5)
    elif i==4:
        for x,y,r in [(33,411,38),(151,508,79),(326,430,53),(445,545,59)]:
            line((x,250,x,y+int(1.6*r)),dark,5)
            rect((x-r*.43,y-r-8,x+r*.43,y+r+8),dark)
            draw.rounded_rectangle((x-r,y-r,x+r,y+r),radius=r*.7,fill=pop)
            for dy in range(-3,4):
                w=r*(1-abs(dy)*.07)
                line((x-w,y+dy*r*.24,x+w,y+dy*r*.24),dark,3)
            oval((x-r*.63,y-r*.53,x-r*.48,y+r*.13),gold)
        for x in range(-20,490,61):
            poly([(x,676),(x+29,600),(x+50,640),(x+78,612),(x+90,698)],dark)
    else:
        for x in range(0,464,49):facades(x,rng.randint(485,581),46,224,dark,mid)
        for x1,y1,x2,y2 in [(480,368,-20,649),(-20,426,485,671)]:
            line((x1,y1,x2,y2),dark,66)
            line((x1,y1,x2,y2),pop,38)
            line((x1,y1,x2,y2),dark,28)
            for n in range(12):
                t=n/12
                x,y=x1+(x2-x1)*t,y1+(y2-y1)*t
                line((x,y,x+(x2-x1)*.044,y+(y2-y1)*.044),PAPER,4)
    rect((0,682,464,975),dark)
    rect((0,0,464,315),dark)
    for j in range(3):
        x=43+30*j
        poly([(x,72),(x+14,72),(x+38,39),(x+24,39)],gold)
    title('CITY   /   0'+str(i+1),263,42,161,28,PAPER)
    title(chr(65+i),151,99,162,186,PAPER)
    line((0,309,464,309),gold,9)
    title(NAMES[i],30,726,404,99,PAPER)
    line((32,864,432,864),mid,4)
    title('T R E E W O R L D',38,898,249,30,gold)
    for j in range(6):
        x=314+j*20
        rect((x,899,x+11,927),PAPER if i==j else mid)
    for x in (7,456):
        for y in range(0,976,12):line((x,y,x,y+6),'#846c50',1)
    pixels=np.asarray(image).astype(float)
    noise=np.random.default_rng(88+i)
    pixels+=noise.normal(0,6,(976,464,1))+noise.normal(0,3,(1,464,1))
    pixels[::3]*=.965
    pixels[:,:6]*=.73
    pixels[:,-6:]*=.73
    return Image.fromarray(np.clip(pixels,0,255).astype('uint8'))


def mesh(i):
    vertices,uv,triangles=[],[],[]
    def face(points,coords):
        n=len(vertices)
        vertices.extend([list(map(lambda x:round(x,4),p)) for p in points])
        uv.extend([(x/2048,y/2048) for x,y in coords])
        # GeometryScript front faces use clockwise vertex winding.
        triangles.extend([(n,n+j+1,n+j) for j in range(1,len(points)-1)])
    def hardware(points,index):
        angles=np.arange(len(points))*math.tau/len(points)
        face(points,[(1700+60*math.cos(t),128+index*256+60*math.sin(t)) for t in angles])
    def tube(a,b,r,index,count=8):
        a,b=np.array(a),np.array(b)
        axis=(b-a)/np.linalg.norm(b-a)
        side=np.array([1,0,0])
        up=np.cross(axis,side)
        offsets=[r*(side*math.cos(t)+up*math.sin(t)) for t in np.arange(count)*math.tau/count]
        for j,q in enumerate(offsets):
            s=offsets[(j+1)%count]
            hardware([a+q,a+s,b+s,b+q],index)
        hardware([a+q for q in reversed(offsets)],index)
        hardware([b+q for q in offsets],index)
    for z in (381,601):
        tube((0,0,z-6),(0,0,z+6),10.6,0,12)
        tube((0,0,z-1),(0,0,z+1),11.2,2,12)
        tube((0,5,z),(0,129,z),2.4,1)
        tube((0,126,z),(0,131,z),3.8,2)
        for y in (17,119):tube((0,y,z),(0,y+5,z),3.1,0)
    def point(s,t,sign):
        bow=math.sin(t*math.pi)
        x=bow*(2.2*math.sin(10*s+3*t+i)+5*s+2*math.cos(t*7+i))
        return (x+sign*.22,16+105*s+bow*1.4*math.sin(t*6+i),601-220*t)
    for sign in (-1,1):
        for col in range(8):
            for row in range(10):
                cell=[(col/8,row/10),((col+1)/8,row/10),((col+1)/8,(row+1)/10),(col/8,(row+1)/10)]
                if sign==1:cell.reverse()
                face([point(s,t,sign) for s,t in cell],
                     [(512*(i%3)+24+464*(s if sign<0 else 1-s),1024*(i//3)+24+976*t) for s,t in cell])
    assert len(uv)==len(vertices) and len(triangles)<1000
    return vertices,uv,triangles


if __name__=='__main__':
    WORK.mkdir(exist_ok=True,parents=True)
    atlas=Image.new('RGB',(2048,2048),METAL[0])
    proof=Image.new('RGB',(1552,536),'#d8d4ca')
    for i,name in enumerate(NAMES):
        art=panel(i)
        padded=np.pad(np.array(art),((24,24),(24,24),(0,0)),mode='edge')
        atlas.paste(Image.fromarray(padded),(512*(i%3),1024*(i//3)))
        proof.paste(art.resize((240,504),Image.Resampling.LANCZOS),(16+i*256,16))
        (WORK/(name+'.json')).write_text(json.dumps(mesh(i)))
    for i,ink in enumerate(METAL):
        ImageDraw.Draw(atlas).rectangle((1536,256*i,2047,256*i+255),ink)
    atlas.save(HERE/'T_TW_Boroughs.png')
    proof.save(WORK/'print-proof.png')
