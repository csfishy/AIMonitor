"""Build the original Luma example (Python 3 + Pillow, independent of AIMonitor)."""
from pathlib import Path
from PIL import Image, ImageDraw
import zipfile, json, math, wave, struct

root = Path(__file__).resolve().parent
pack = root / 'Luma'
(pack/'sprites').mkdir(parents=True, exist_ok=True)
(pack/'sounds').mkdir(exist_ok=True)
ink = '#4D345E'
lav = '#DCC6FF'

def draw(pose):
    im = Image.new('RGBA',(512,512))
    d = ImageDraw.Draw(im)
    def oval(x,y,w,h,col,edge=ink,k=7):
        d.ellipse([x-w,y-h,x+w,y+h],col,outline=edge,width=k)
    def line(points,c=ink,k=8):
        d.line(points,c,width=k,joint='curve')
    def star(x,y,r):
        pts=[(x+math.sin(i*math.pi/5)*r*(.56 if i%2 else 1),
              y-math.cos(i*math.pi/5)*r*(.56 if i%2 else 1)) for i in range(10)]
        d.polygon(pts,'#FFDA74')
        line(pts+[pts[0]],'#98555A',5)
        oval(x-r*.14,y-r*.25,r*.12,r*.1,'#FFFBE4',None)
    held=pose.startswith('lift')
    joy=pose in ('yay','wave')
    step=14 if pose=='lift1' else -14 if pose=='lift2' else 0
    # Cotton tail, feet, coat and star scarf.
    oval(125,375,50,50,'#fff5fd')
    oval(202,440+step,44,36,'#fff3f9')
    oval(315,440-step,44,36,'#fff3f9')
    oval(258,355,117,99,'#A490ED')
    oval(267,380,79,67,'#F7EDFF',None)
    oval(253,331,121,36,'#85EADB')
    # Long ears and soft rim.
    for x,y in [(152,115+step),(323,109-step)]:
        oval(x,y,53,92,lav)
        oval(x,y+12,29,64,'#FFAFC6',None)
    oval(240,225,170,136,lav)
    oval(241,217,159,120,'#F3E8FF',None)
    oval(258,246,140,95,'#FFFAF5',None)
    oval(137,159,23,11,'white',None)
    star(151,148,44)
    star(110,198,16)
    for x in (178,346):
        oval(x,268,26,14,'#FFB2BF',None)
        line([(x-8,264),(x-11,270)],'white',3)
    for x in (199,321):
        if pose in ('blink','workblink','bakeblink') or joy:
            d.arc([x-17,226,x+17,258],187,351,ink,8)
        else:
            oval(x,243,15,22,ink,None)
            oval(x+3,255,8,5,'#A0749C',None)
            oval(x-5,233,6,7,'white',None)
            if held:
                line([(x-12,201),(x+11,209)] if x>250 else [(x-12,209),(x+11,201)],ink,6)
    if held or joy:oval(260,275,14,16,'#F889A8',ink,5)
    else:
        for x in (249,271):d.arc([x-11,253,x+11,276],0,180,ink,5)
    if held:
        for x,h in [(96,365+step),(413,365-step)]:oval(x,h,37,29,'#FFF4FF')
        star(444,190-step,22)
    elif pose.startswith('bake'):
        # Batter bowl, spoon and two alternating paws.
        shift=22 if pose=='bake1' else -14
        oval(306,395,101,36,'#F7A8AD')
        d.pieslice([205,318,407,477],0,180,'#FFACC3',ink,7)
        oval(306,395,94,26,'#FFF0CC',ink,6)
        line([(312+shift,399),(367+shift,306)],ink,19)
        line([(312+shift,397),(367+shift,306)],'#E2AE76',9)
        oval(353+shift,335,32,29,'#fff6ff')
        oval(210,400,31,26,'#fff6ff')
        star(304,446,21)
        star(440,259+shift,17)
    elif pose.startswith('work'):
        d.rounded_rectangle([153,407,465,454],20,'#6A6199',ink,7)
        d.rounded_rectangle([281,324,464,437],22,'#9BBDEB',ink,7)
        d.rounded_rectangle([293,334,454,421],16,'#BDE8FF')
        star(375,379,27)
        oval(208,393 if pose=='work0' else 377,37,27,'#fff6ff')
        oval(265,379 if pose=='work0' else 395,28,23,'#fff6ff')
    else:
        oval(132,310 if joy else 367,33,43,'#fff6ff')
        oval(379,293 if joy else 364,33,43,'#fff6ff')
        star(260,365,32)
        if joy:star(432,131,35)
    im.save(pack/'sprites'/(pose+'.png'))

poses=['idle','blink','lift1','lift2','work0','work1','workblink','yay','wave']
for p in poses:draw(p)
def action(seq,ms=500,**extra):
    return dict(loop=True,frameDurationMs=ms,frames=[dict(file='sprites/'+p+'.png') for p in seq],**extra)
a={i:action([i]) for i in ['idle','blink','wave']}
for f in a['idle']['frames']+a['wave']['frames']:
    if 'idle' in f['file']:f['closedFile']='sprites/blink.png'
a.update({'work.starlight':action(['work0','work1'],245,particles='desktop',
                                  markers=[dict(atMs=245,sound='chime')]),
          'carried':action(['lift1','lift2'],160),
          'success':action(['yay','wave'],370)})
for f in a['work.starlight']['frames']:
    f['closedFile']='sprites/workblink.png'
m=dict(schemaVersion=1,id='org.aimonitor.luma',name='露瑪 Luma',version='1.0.0',author='AIMonitor',
       license='MIT',role='any',useBlinkPose=False,minAppVersion='0.4.0',
       canvas=dict(width=512,height=512,anchor=[.5,.96],mirror=True),
       anchors=dict(pickup=[.47,.23]),sounds=dict(chime='sounds/chime.wav',completed='sounds/chime.wav'),actions=a)
(pack/'manifest.json').write_text(json.dumps(m,indent=2,ensure_ascii=False),encoding='utf-8')
(pack/'LICENSE').write_bytes((root.parents[1]/'LICENSE').read_bytes())
with wave.open(str(pack/'sounds/chime.wav'),'wb') as sound:
    sound.setparams((1,2,24000,0,'NONE',''))
    for i in range(14400):
        v=0
        for j,f in enumerate((783.99,1174.66,1567.98)):
            t=i/24000-.087*j
            if t>=0:v+=.26*min(t*160,1)*math.exp(-11*t)*math.sin(2*math.pi*f*t)
        sound.writeframesraw(struct.pack('<h',int(v*32767)))
with zipfile.ZipFile(root/'Luma.aimon-pet','w',zipfile.ZIP_DEFLATED) as z:
    for p in sorted(pack.rglob('*')):
        if p.is_file():z.write(p,p.relative_to(pack))

# The alternate edition has its own new baking poses. Do not mutate the v1.0 files.
from tempfile import TemporaryDirectory
with TemporaryDirectory() as tmp:
    base=pack
    pack=Path(tmp)
    (pack/'sprites').mkdir()
    for p in ('bake0','bake1','bakeblink'):draw(p)
    m['version']='1.1.0'
    m['minAppVersion']='0.4.1'
    a['work.bake']=action(['bake0','bake1','bake0','bake1'],255,particles='bake',sound='builtin.bake')
    for f in a['work.bake']['frames']:f['closedFile']='sprites/bakeblink.png'
    with zipfile.ZipFile(root/'Luma-1.1.0.aimon-pet','w',zipfile.ZIP_DEFLATED) as z:
        z.writestr('manifest.json',json.dumps(m,indent=2,ensure_ascii=False))
        for folder in (base,pack):
            for p in sorted(folder.rglob('*')):
                if p.is_file() and p.name!='manifest.json':z.write(p,p.relative_to(folder))
