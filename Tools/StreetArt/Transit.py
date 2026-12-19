"""Build TreeWorld's street-print atlas. The source meshes use eight horizontal UV tiles."""
import math
import random
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


ROOT=Path(__file__).resolve().parents[2]
INK='#102b39'
NIGHT='#102331'
PAPER='#f0ebd7'
TEAL='#128984'
FOAM='#acedda'
ORANGE='#fb582e'
GOLD='#ffc353'
BLUE='#2753ad'


def font(size,weight='bold'):
    face={'bold':'arialbd.ttf','normal':'arial.ttf','narrow':'arialnb.ttf'}[weight]
    return ImageFont.truetype('C:/Windows/Fonts/'+face,size)


def sheet(width,color):
    page=Image.new('RGB',(width,830),color)
    pen=ImageDraw.Draw(page)
    def text(x,y,s,size,tint=INK,weight='bold',anchor='lt'):
        pen.text((x,y),s,fill=tint,font=font(size,weight),anchor=anchor)
    return page,pen,text


def mark(d,x,y,color):
    for i in range(3):
        l=x+i*12
        d.polygon([(l,y),(l+9,y),(l-2,y+24),(l-11,y+24)],color)


def skyline(d,width,horizon,seed,palette):
    rng=random.Random(seed)
    for layer,tint in enumerate(palette):
        x=-12
        while x<width:
            w=rng.randint(19,52)
            roof=horizon-rng.randint(36,157)+layer*36
            d.rectangle([x,roof,x+w,horizon+75],tint)
            if rng.random()<.65:
                d.rectangle([x+5,roof-8,x+w-8,roof],tint)
                d.line((x+8,roof,x+8,roof-rng.randint(12,48)),tint,2)
            for a in range(x+5,x+w-4,8):
                for b in range(roof+6,horizon,12):
                    if rng.random()<.24:d.rectangle((a,b,a+3,b+4),GOLD)
            x+=w+rng.randint(2,12)


def market():
    page,d,text=sheet(554,NIGHT)
    text(33,38,'THE NIGHT',80,PAPER,'narrow')
    text(26,107,'MARKET',136,GOLD,'narrow')
    text(36,232,'FRI  +  SAT     /     18:00 — 01:00',27,FOAM)
    # Paper lanterns over the market awnings.
    for x,y,r,color in [(38,470,48,TEAL),(444,451,72,ORANGE),(530,360,32,GOLD),(242,409,117,ORANGE)]:
        d.line((x,270,x,y),PAPER,2)
        d.line((x,y,x,y+r+36),color,6)
        d.rounded_rectangle((x-r*.85,y-r,x+r*.85,y+r),radius=r*.73,fill=color)
        for i in range(-4,5):
            w=r*min(.84,math.sqrt(1-(i/5)**2)*.97)
            d.line((x-w,y+i*r/5,x+w,y+i*r/5),NIGHT,2)
        for z in (y-r,y+r):d.rectangle((x-r*.27,z-7,x+r*.27,z+7),GOLD)
    skyline(d,554,689,42,[TEAL,INK])
    for x,y in [(0,632),(390,601)]:
        for i in range(8):
            l=x-50+i*35
            d.polygon([(l+25,y),(l+53,y),(l+35,y+61),(l,y+61)],ORANGE if i%2 else PAPER)
    d.rectangle((0,705,554,830),GOLD)
    d.ellipse((32,727,112,807),INK)
    text(72,767,'E',52,GOLD,anchor='mm')
    text(137,738,'MARKET SQUARE',37)
    text(139,782,'FOOD   /   RECORDS   /   PRINT',19)
    return page


def bridge():
    page,d,text=sheet(554,PAPER)
    text(32,37,'VIADUCT',131,INK,'narrow')
    text(38,160,'OPEN  STUDIOS',59,BLUE)
    text(40,231,'DESIGN  +  ARCHITECTURE',25)
    d.ellipse((130,291,488,649),ORANGE)
    skyline(d,554,641,84,['#dca66a',BLUE])
    for i in range(3):
        x=i*231-80
        y=350+i*74
        d.polygon([(x,y),(x+232,y+74),(x+232,y+162),(x,y+88)],INK)
        d.polygon([(x+56,y+85),(x+136,y+110),(x+113,727),(x+78,727)],INK)
        d.line((x,y-23,x+231,y+51),INK,4)
        for j in range(11):
            a=x+j*21
            b=y+j*6.73
            d.line((a,b,a,b-23),INK,3)
    d.rectangle((0,705,554,830),INK)
    d.ellipse((32,727,112,807),PAPER)
    text(72,767,'D',52,INK,anchor='mm')
    text(136,738,'PIER DISTRICT',38,PAPER)
    text(137,782,'FREE ENTRY   /   10:00 — 18:00',20,PAPER)
    return page


def express():
    page,d,text=sheet(420,FOAM)
    mark(d,42,30,INK)
    text(88,34,'CITY TRANSIT',20)
    text(28,92,'CROSS',126,INK,'narrow')
    text(26,202,'TOWN',130,INK,'narrow')
    d.ellipse((125,325,385,585),GOLD)
    skyline(d,420,608,7,[TEAL,INK])
    for i in range(3):
        d.line((-20,564+i*15,430,709+i*15),PAPER,7)
    d.rectangle((0,678,420,830),INK)
    text(29,706,'One pass.',43,PAPER)
    text(29,759,'Six districts.',43,FOAM)
    return page


def route():
    page,d,text=sheet(420,PAPER)
    d.rectangle((0,0,420,153),INK)
    mark(d,42,30,FOAM)
    text(88,34,'CITY TRANSIT',20,PAPER)
    text(28,81,'District lines',50,PAPER)
    text(29,182,'01    EAST  /  WEST',23,TEAL)
    d.line((62,259,62,672),TEAL,13)
    d.line([(62,429),(104,471),(104,549),(62,591)],ORANGE,10)
    for i,(code,name) in enumerate([('E','Market'),('A','Exchange'),('B','Works'),('D','Viaduct'),('C','Freight'),('F','Junction')]):
        y=259+i*83
        x=104 if code=='D' else 62
        d.ellipse((x-24,y-24,x+24,y+24),INK)
        text(x,y,code,30,PAPER,anchor='mm')
        text(149,y,name,34,INK,anchor='lm')
    d.rectangle((0,735,420,830),ORANGE)
    text(28,758,'02    VIADUCT LOOP',27,NIGHT)
    text(29,794,'CHANGE AT WORKS OR FREIGHT',16,NIGHT)
    return page


def last_train():
    page,d,text=sheet(420,BLUE)
    mark(d,42,30,PAPER)
    text(88,34,'CITY TRANSIT',20,PAPER)
    text(24,105,'ALL',140,PAPER,'narrow')
    text(24,228,'NIGHT',125,GOLD,'narrow')
    d.ellipse((33,367,383,717),GOLD)
    d.ellipse((112,326,422,641),BLUE)
    for x,y,r in [(306,497,19),(240,419,9),(207,547,13),(354,385,8)]:
        d.polygon([(x,y-r),(x+4,y-4),(x+r,y),(x+4,y+4),(x,y+r),(x-4,y+4),(x-r,y),(x-4,y-4)],PAPER)
    skyline(d,420,702,95,[TEAL,INK])
    d.rectangle((0,715,420,830),INK)
    text(26,740,'Every 20 minutes',37,PAPER)
    text(28,791,'JUNCTION   /   MARKET',20,FOAM)
    return page


def build():
    # Standing sign: tile 0, two half-width faces. Shelter: tiles 2–7,
    # centre half of each tile, paired per side. Keep margins for the mip chain.
    atlas=Image.new('RGB',(4096,1024),INK)
    preview=Image.new('RGB',(2472,902),'#d1cbbc')
    x=32
    for index,page in enumerate([market(),bridge(),express(),route(),last_train()]):
        width=page.width
        height=840 if index<2 else 830
        poster=page.resize((256,height),Image.Resampling.LANCZOS)
        starts=[index*256] if index<2 else [n*512+128 for n in (2*index-2,2*index-1)]
        for left in starts:atlas.paste(poster,(left,(1024-height)//2))
        preview.paste(poster.resize((width,830),Image.Resampling.LANCZOS),(x,36))
        x+=width+10
    atlas.save(Path(__file__).with_name('T_TW_DistrictPrint.png'))
    preview.resize((1236,451),Image.Resampling.LANCZOS).save(ROOT/'Saved/AIReview/TransitReview.png')


if __name__=='__main__':
    build()
