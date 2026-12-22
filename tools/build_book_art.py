"""Original Book of Legend raster assets. No dependency on game assets or live Data.
Run with Python311 (Pillow/numpy/scipy); --refresh rewrites only this delivery's files.
"""
from pathlib import Path
import math,json,hashlib,sys,shutil
import numpy as np
from PIL import Image,ImageDraw,ImageFont,ImageCms,PngImagePlugin
from scipy.ndimage import map_coordinates,gaussian_filter1d

ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'view/Legende/img';DOC=ROOT/'docs/book-art-delivery';SOURCE=DOC/'source'
for p in [OUT,DOC,SOURCE]:p.mkdir(parents=True,exist_ok=True)
import os
GENERATED=Path(os.environ.get('LEGENDE_ART_SRC',Path.home()/'.codex'/'generated_images'/'01a264d2-fe6f-7141-ac5a-296a58a0802b'))
SRC={
 'gold':('5a14aaba-aa4b-4163-8156-41ccbd061f37','18ff8be9-b1e7-4230-876c-3e106f6a7416'),
 'parchment':('79d438ae-16a0-4265-a28d-41b76804c9f5','af4cc1de-35cb-4ca6-93fb-aef9e431fdaa'),
 'frost':('eff8b4bb-f1e2-457d-9a76-0e2b745e3bbc','c1d9b51b-f48d-4d07-b8bf-24273176ef59'),
 'daedric':('9507fc36-9211-41f5-af2e-63e4472c33ef','b7cfec4a-360e-42e0-bcbd-f92486df7baf'),
 'dwemer':('83c2fa11-932b-4f1f-ae57-64987922f3cb','c89a7562-724d-4e6f-8439-20f08fa3cd70')}
COLORS={'gold':'#b98f4a','parchment':'#6b4520','frost':'#8fa6b8','daedric':'#b8412a','dwemer':'#a0703a'}
TARGET={'gold':(33,25,17),'parchment':(230,211,166),'frost':(27,34,42),'daedric':(28,14,12),'dwemer':(29,26,20)}
INK={'gold':'#e6d6b4','parchment':'#2e2012','frost':'#dfe6ec','daedric':'#ead7cf','dwemer':'#e8dcc6'}
ICC=ImageCms.ImageCmsProfile(ImageCms.createProfile('sRGB')).tobytes()
REFRESH='--refresh' in sys.argv
def guard(path):
 if path.exists() and not REFRESH:raise RuntimeError('Refusing to overwrite '+str(path))
 path.parent.mkdir(parents=True,exist_ok=True)
def png(im,path):
 guard(path);im.save(path,icc_profile=ICC)
def edge(a,axis,margin):
 a=np.swapaxes(a,0,axis).copy()
 for k in range(margin):
  w=.5*(1-k/margin)**2;l=a[k].copy();r=a[-k-1].copy();a[k]=l*(1-w)+r*w;a[-k-1]=r*(1-w)+l*w
 return np.swapaxes(a,0,axis)
def rgb(s):return tuple(bytes.fromhex(s.lstrip('#')))
def background(style,source):
 a=np.asarray(Image.open(source).convert('RGB').resize((2048,2048),Image.Resampling.LANCZOS),dtype=np.float32)
 a=(a-a.mean((0,1)))*.68+np.array(TARGET[style])
 a=edge(edge(a,0,80),1,80);a=np.clip(a+.5,0,255).astype('uint8')
 # Match DCT blocks at the outer join as well as the precompression edge pixels.
 a[-16:]=a[:16][::-1];a[:,-16:]=a[:,:16][:,::-1]
 path=OUT/style/'page.jpg';guard(path)
 # JPEG MCU-aligned dimensions + identical boundary blocks prevent a seam after compression.
 im=Image.fromarray(a);im.save(path,quality=85,subsampling=0,icc_profile=ICC)
 return im
def medallion(style,source):
 im=Image.open(source).convert('RGBA');a=np.asarray(im,dtype=np.float32)/255;h,w=a.shape[:2];cx=(w-1)/2;cy=(h-1)/2
 # Each angular ray is remapped between its actual inner and outer edges.
 # This registers all generated art on one exact circular annulus without changing the motif.
 theta=np.linspace(0,2*np.pi,1440,endpoint=False);rr=np.linspace(w*.22,w*.499,600)
 xx=cx+np.cos(theta[:,None])*rr;yy=cy+np.sin(theta[:,None])*rr
 opaque=map_coordinates(a[:,:,3],[yy,xx],order=1,mode='constant')>.75
 assert opaque.any(1).all()
 inner=rr[np.argmax(opaque,1)]-.8;outer=rr[len(rr)-1-np.argmax(opaque[:,::-1],1)]+.8
 inner=gaussian_filter1d(inner,1.3,mode='wrap');outer=gaussian_filter1d(outer,1.3,mode='wrap')
 y,x=np.mgrid[0:512,0:512];dx=x-255.5;dy=y-255.5;r=np.hypot(dx,dy);th=np.arctan2(dy,dx)%(2*np.pi);index=th/(2*np.pi)*1440
 ri=map_coordinates(inner,[index],order=1,mode='wrap');ro=map_coordinates(outer,[index],order=1,mode='wrap')
 sr=ri+(r-185)/55*(ro-ri);sx=cx+np.cos(th)*sr;sy=cy+np.sin(th)*sr
 alpha=map_coordinates(a[:,:,3],[sy,sx],order=1,mode='constant');gate=np.clip(r-184.5,0,1)*np.clip(240.5-r,0,1);alpha*=gate
 out=np.zeros((512,512,4),np.float32)
 for c in range(3):
  premul=map_coordinates(a[:,:,c]*a[:,:,3],[sy,sx],order=1,mode='constant')
  out[:,:,c]=premul/np.maximum(map_coordinates(a[:,:,3],[sy,sx],order=1,mode='constant'),1e-6)
 out[:,:,3]=alpha;out[alpha<.04]=0
 # keep white/pale parchment contrast while respecting dark-ink ornament palette
 if style=='parchment':out[:,:,:3]*=np.array([.78,.65,.49])
 im=Image.fromarray(np.uint8(np.clip(out*255+.5,0,255)),'RGBA');png(im,OUT/style/'medallion.png');return im

class Drawing:
 """Editable vector primitives rasterized with supersampling; no third-party icon library."""
 def __init__(self,w,h,color='#ffffff',width=2):self.w=w;self.h=h;self.color=color;self.width=width;self.ops=[]
 def line(self,pts,width=None,color=None,closed=False,fill=False):
  self.ops.append(('line',list(pts),width or self.width,color or self.color,closed,fill));return self
 def circle(self,cx,cy,r,width=None,color=None,fill=False):
  self.ops.append(('ellipse',(cx-r,cy-r,cx+r,cy+r),width or self.width,color or self.color,False,fill));return self
 def ellipse(self,box,width=None,color=None,fill=False):
  self.ops.append(('ellipse',box,width or self.width,color or self.color,False,fill));return self
 def bez(self,pts,width=None,color=None):
  p=np.array(pts,float);t=np.linspace(0,1,65)[:,None]
  if len(p)==4:q=(1-t)**3*p[0]+3*(1-t)**2*t*p[1]+3*(1-t)*t*t*p[2]+t**3*p[3]
  else:q=(1-t)**2*p[0]+2*(1-t)*t*p[1]+t*t*p[2]
  return self.line([tuple(v) for v in q],width,color)
 def arc(self,cx,cy,r,a,b,width=None,color=None):
  t=np.linspace(math.radians(a),math.radians(b),max(16,int(abs(b-a))));return self.line(zip(cx+r*np.cos(t),cy+r*np.sin(t)),width,color)
 def render(self):
  scale=4 if self.w>512 else 6;im=Image.new('RGBA',(self.w*scale,self.h*scale));d=ImageDraw.Draw(im)
  for typ,pts,width,col,closed,fill in self.ops:
   c=rgb(col)+(255,);pw=max(1,round(width*scale))
   if typ=='ellipse':d.ellipse(tuple(round(v*scale) for v in pts),fill=c if fill else None,outline=None if fill else c,width=pw)
   else:
    xy=[(round(x*scale),round(y*scale)) for x,y in pts]
    if fill:d.polygon(xy,fill=c)
    else:
     if closed:xy.append(xy[0])
     d.line(xy,fill=c,width=pw,joint='curve')
     for x,y in [xy[0],xy[-1]]:d.ellipse((x-pw/2,y-pw/2,x+pw/2,y+pw/2),fill=c)
  im=im.resize((self.w,self.h),Image.Resampling.LANCZOS)
  # Straight alpha with clean pigment values on antialiased edge pixels.
  if self.color=='#ffffff':a=np.asarray(im).copy();a[:,:,:3]=255;im=Image.fromarray(a,'RGBA')
  return im
 def save(self,path):
  png(self.render(),path)
  # SVG construction source is kept outside the runtime image folder.
  bits=[]
  for typ,p,w,c,closed,fill in self.ops:
   st=f'fill="{c if fill else "none"}" stroke="{"none" if fill else c}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"'
   if typ=='ellipse':x0,y0,x1,y1=p;bits.append(f'<ellipse cx="{(x0+x1)/2}" cy="{(y0+y1)/2}" rx="{(x1-x0)/2}" ry="{(y1-y0)/2}" {st}/>')
   else:
    tag='polygon' if closed or fill else 'polyline';points=' '.join(f'{x:.3f},{y:.3f}' for x,y in p);bits.append(f'<{tag} points="{points}" {st}/>')
  rel=path.relative_to(OUT).with_suffix('.svg');s=SOURCE/'vectors'/rel;s.parent.mkdir(parents=True,exist_ok=True);s.write_text(f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.w}" height="{self.h}" viewBox="0 0 {self.w} {self.h}">'+''.join(bits)+'</svg>',encoding='utf-8')

def leaf(d,p,ang,L,W,color=None,width=None):
 p=np.array(p);u=np.array([math.cos(ang),math.sin(ang)]);v=np.array([-u[1],u[0]]);end=p+u*L
 d.bez([p,p+u*L*.25+v*W,end],width,color);d.bez([p,p+u*L*.25-v*W,end],width,color)

def corner(style):
 d=Drawing(256,256,COLORS[style],3)
 if style=='gold':
  # Two crossing bands, interruption at intersections gives a readable over/under weave.
  d.line([(22,230),(22,62),(62,22),(230,22)])
  d.line([(36,230),(36,68),(68,36),(230,36)])
  d.line([(52,205),(52,110),(84,78),(110,52),(205,52)])
  d.bez([(22,148),(88,134),(6,84),(82,22)])
  d.bez([(36,160),(114,134),(28,86),(96,36)])
  d.bez([(148,22),(134,88),(84,6),(22,82)])
  d.bez([(160,36),(134,114),(86,28),(36,96)])
  # Original little dragon head, neither an imperial crest nor a game logo.
  d.line([(171,52),(183,59),(201,57),(213,65),(230,64),(226,77),(211,81),(200,75),(181,78),(169,65)],closed=True)
  d.line([(185,59),(181,48),(197,57)]);d.circle(211,65,1.9,fill=True);d.line([(214,75),(224,74)])
  for x,y in [(22,190),(190,22)]:d.line([(x-5,y),(x,y-6),(x+5,y),(x,y+6)],closed=True)
 elif style=='parchment':
  d.bez([(25,231),(28,124),(22,28),(231,25)])
  d.bez([(40,203),(79,138),(45,64),(205,40)],2)
  for p,ang,L in [((28,177),-.75,35),((27,139),-.8,38),((37,99),-.4,38),((67,60),.32,38),((110,34),.75,35),((158,28),.75,32)]:leaf(d,p,ang,L,12)
  for p,ang,L in [((28,158),-2.0,28),((32,115),-2.1,25),((87,45),-1.6,28),((138,30),-1.1,25),((184,27),-1.1,24)]:leaf(d,p,ang,L,9)
  d.bez([(49,77),(8,76),(29,19),(53,33)]);d.bez([(53,33),(72,45),(54,62),(49,47)],2)
  for x,y in [(61,112),(110,58),(196,39)]:d.circle(x,y,3,fill=True)
 elif style=='frost':
  d.line([(22,231),(22,58),(58,22),(231,22)])
  d.line([(36,208),(36,70),(70,36),(208,36)],2)
  for x,L in [(86,26),(126,42),(177,24),(216,15)]:d.line([(x-8,23),(x,23+L),(x+8,23)],2.8)
  for y,L in [(86,26),(126,42),(177,24),(216,15)]:d.line([(23,y-8),(23+L,y),(23,y+8)],2.8)
  d.line([(47,47),(79,79)]);d.line([(47,79),(79,47)]);d.line([(63,41),(63,85)]);d.line([(41,63),(85,63)])
  for a in range(0,360,90):
   u=np.array([math.cos(math.radians(a)),math.sin(math.radians(a))]);v=np.array([-u[1],u[0]]);p=np.array([63,63])+u*15
   d.line([p-u*7+v*6,p,p-u*7-v*6],2)
  d.line([(94,69),(107,57),(114,70),(106,80),(106,91)],2)
 elif style=='daedric':
  d.line([(20,232),(20,63),(63,20),(232,20)])
  d.line([(37,211),(37,73),(73,37),(211,37)],2.5)
  for x in [88,139,190]:
   d.line([(x-15,37),(x+4,49),(x+10,68),(x+15,39),(x+30,30)],closed=False)
   d.line([(37,x-15),(49,x+4),(68,x+10),(39,x+15),(30,x+30)],closed=False)
  d.line([(25,59),(47,47),(59,25),(65,47),(88,57),(64,64),(57,88),(47,65)],closed=True)
  d.line([(50,50),(66,66)],2);d.line([(24,217),(35,231),(48,216)],2)
 elif style=='dwemer':
  d.line([(20,232),(20,76),(36,76),(36,44),(76,44),(76,20),(232,20)])
  d.line([(36,213),(36,94),(52,94),(52,60),(94,60),(94,36),(213,36)],2)
  d.arc(63,63,29,170,460,3);d.arc(63,63,17,170,460,2)
  for a in np.linspace(180,450,10):
   v=np.array([math.cos(math.radians(a)),math.sin(math.radians(a))]);d.line([np.array([63,63])+v*29,np.array([63,63])+v*37],5)
  for p in [(146,28),(28,146),(63,63)]:d.circle(*p,4.5,color='#4f9a8a',fill=True)
  d.line([(108,48),(119,59),(143,59),(155,47),(180,47),(191,58),(213,58)],2)
 # very faint highlight, same hue family, only short accents
 hi=tuple(min(255,round(c*.7+255*.3)) for c in rgb(COLORS[style]));hc='#'+''.join(f'{c:02x}' for c in hi)
 d.line([(24,226),(24,197)],.8,hc);d.line([(197,24),(226,24)],.8,hc)
 d.save(OUT/style/'corner.png')

def divider(style):
 d=Drawing(1600,48,COLORS[style],2)
 d.line([(24,24),(760,24)]);d.line([(840,24),(1576,24)])
 for x in [16,1584]:d.line([(x-4,24),(x,20),(x+4,24),(x,28)],closed=True)
 if style=='gold':
  for off in [-9,9]:d.line([(800+off,7),(817+off,24),(800+off,41),(783+off,24)],closed=True)
 elif style=='parchment':
  d.bez([(770,24),(791,16),(805,33),(830,24)],1.8)
  for p,a in [((789,24),-1),((800,25),1),((810,24),-1)]:leaf(d,p,a,13,4,width=1.6)
 elif style=='frost':
  d.line([(800,5),(800,43)]);d.line([(783,14),(817,34)]);d.line([(783,34),(817,14)])
  d.line([(792,11),(800,18),(808,11)],1.5);d.line([(792,37),(800,30),(808,37)],1.5)
 elif style=='daedric':d.line([(777,24),(791,19),(800,5),(807,19),(823,24),(809,29),(800,43),(793,29)],closed=True)
 else:
  d.circle(800,24,13);d.circle(800,24,5,color='#4f9a8a')
  for a in range(0,360,45):
   u=np.array([math.cos(math.radians(a)),math.sin(math.radians(a))]);d.line([np.array([800,24])+u*14,np.array([800,24])+u*19],3)
 d.save(OUT/style/'divider.png')

def icon(name):
 d=Drawing(64,64,width=2)
 if name=='kills':
  for flip in [False,True]:
   def pts(q):return [(64-x if flip else x,y) for x,y in q]
   d.line(pts([(21,39),(47,11),(54,8),(52,16),(26,44)]),closed=True)
   d.line(pts([(15,35),(29,49)]));d.line(pts([(21,43),(11,53)]));d.circle(54 if flip else 10,54,2.5)
 elif name=='thefts':
  d.line([(33,24),(45,24),(44,18),(35,18)],closed=True)
  d.bez([(33,27),(12,56),(59,61),(48,30)]);d.line([(48,30),(45,27),(33,27)])
  d.bez([(9,14),(15,9),(22,11),(25,16)]);d.line([(25,16),(25,29),(29,33)])
  d.bez([(29,33),(34,35),(30,40),(26,37)]);d.line([(26,37),(20,30),(18,19)]);d.line([(10,17),(14,30),(20,37)])
  d.circle(39,39,3)
 elif name=='quests':
  d.bez([(18,15),(18,8),(48,8),(48,15)]);d.line([(18,15),(18,49),(42,49),(42,17),(49,17)])
  d.bez([(42,17),(39,7),(55,7),(51,17)]);d.bez([(18,49),(18,58),(39,58),(42,49)])
  d.line([(25,23),(35,23)]);d.line([(25,31),(35,31)]);d.line([(25,39),(31,39)])
 elif name=='thane':
  d.line([(10,20),(20,29),(32,13),(44,29),(54,20),(49,46),(15,46)],closed=True);d.line([(16,52),(48,52)])
  for x,y in [(10,17),(32,10),(54,17)]:d.circle(x,y,2)
 elif name=='property':
  d.line([(9,30),(32,11),(55,30)]);d.line([(15,27),(15,53),(49,53),(49,27)]);d.line([(27,53),(27,38),(37,38),(37,53)])
  d.line([(43,19),(43,12),(49,12),(49,24)])
 elif name=='gold':
  for x,y in [(22,38),(42,25)]:
   d.ellipse((x-13,y-4,x+13,y+4));d.line([(x-13,y),(x-13,y+15)]);d.line([(x+13,y),(x+13,y+15)]);d.bez([(x-13,y+15),(x-7,y+20),(x+7,y+20),(x+13,y+15)])
   d.bez([(x-13,y+6),(x-7,y+11),(x+7,y+11),(x+13,y+6)],1.5)
  d.ellipse((29,13,55,21));d.line([(29,17),(29,25)]);d.line([(55,17),(55,25)])
 elif name=='alert':
  d.line([(32,8),(57,53),(7,53)],closed=True);d.line([(32,22),(32,36)]);d.line([(29,41),(32,44),(35,41),(32,38)],closed=True)
  d.line([(12,51),(18,51),(18,47)],1.5);d.line([(46,47),(46,51),(52,51)],1.5)
 elif name=='news':
  d.bez([(11,39),(25,40),(44,29),(48,17)]);d.bez([(12,46),(30,53),(49,42),(54,30)])
  d.ellipse((46,12,57,32));d.line([(11,39),(9,45),(13,47)]);d.line([(24,46),(24,54),(35,51),(35,43)])
  d.line([(29,35),(34,41)]);d.line([(33,31),(39,37)])
 elif name=='standing':
  d.line([(16,55),(16,10)]);d.circle(16,8,2)
  d.line([(17,13),(51,13),(45,26),(51,38),(17,38)],closed=True);d.line([(10,55),(22,55)])
 elif name=='effects':
  d.line([(25,10),(39,10),(39,16),(36,16),(36,26)])
  d.bez([(36,26),(62,47),(48,55),(32,55)]);d.bez([(32,55),(16,55),(2,47),(28,26)])
  d.line([(28,26),(28,16),(25,16),(25,10)]);d.bez([(20,40),(28,35),(38,45),(45,39)],1.7);d.circle(34,46,2)
 elif name=='reputation':
  d.line([(32,10),(32,53)]);d.line([(21,54),(43,54)]);d.line([(11,20),(53,20)]);d.circle(32,16,3)
  for x in [13,51]:
   d.line([(x,21),(x-8,37),(x+8,37),(x,21)]);d.bez([(x-8,37),(x-7,46),(x+7,46),(x+8,37)])
 elif name=='titles':
  d.arc(32,31,22,92,245);d.arc(32,31,22,-65,88)
  for side in [-1,1]:
   for a in [20,45,70,95,120]:
    th=math.radians(a);p=(32+side*22*math.sin(th),31+22*math.cos(th));leaf(d,p,math.atan2(-math.sin(th),side*math.cos(th))+side*.55,9,3,width=1.5)
  d.line([(24,53),(40,53)]);d.line([(27,58),(32,54),(37,58)])
 elif name=='chronicle':
  d.line([(10,45),(25,45),(29,54),(7,54),(10,45)],closed=True);d.line([(12,41),(23,41),(23,45),(12,45)],closed=True)
  d.bez([(20,42),(28,21),(42,9),(56,8)]);d.bez([(56,8),(55,25),(42,39),(27,38)])
  d.line([(23,43),(49,15)]);d.line([(35,30),(35,22)]);d.line([(39,26),(47,25)])
 elif name=='stats':
  d.line([(10,11),(54,11),(54,54),(10,54)],closed=True)
  for y,xs in [(22,[20,29,41]),(33,[22,40,47]),(44,[20,29,39])]:
   d.line([(11,y),(53,y)],1.4)
   for x in xs:d.ellipse((x-2.4,y-4.1,x+2.4,y+4.1),1.6)
 elif name=='settings':
  pts=[]
  for i in range(48):
   th=i/48*2*math.pi;r=23 if i%6 in [0,1,2] else 18;pts.append((32+r*math.cos(th),32+r*math.sin(th)))
  d.line(pts,closed=True);d.circle(32,32,8)
 return d

def emblem():
 d=Drawing(512,512,width=10)
 d.bez([(64,204),(124,175),(195,183),(256,211)]);d.bez([(256,211),(317,183),(388,175),(448,204)])
 d.line([(64,204),(64,390)]);d.line([(448,204),(448,390)]);d.line([(256,211),(256,412)])
 d.bez([(64,390),(126,367),(194,383),(256,412)]);d.bez([(256,412),(318,383),(386,367),(448,390)])
 d.line([(48,216),(48,411)]);d.bez([(48,411),(127,390),(198,407),(256,430)]);d.bez([(256,430),(314,407),(385,390),(464,411)]);d.line([(464,411),(464,216)])
 for y in [237,281,325]:
  d.bez([(96,y),(137,y-12),(181,y-4),(222,y+12)],6);d.bez([(290,y+12),(331,y-4),(375,y-12),(416,y)],6)
 d.line([(177,139),(160,74),(211,103),(256,49),(301,103),(352,74),(335,139)],closed=True);d.line([(186,158),(326,158)],7)
 for x,y in [(160,66),(256,39),(352,66)]:d.circle(x,y,6,fill=True)
 d.save(OUT/'emblem.png')

def main():
 for style,(page,med) in SRC.items():
  print('Building',style,flush=True)
  for name,key in [('page',page),('medallion',med)]:
   src=GENERATED/('exec-'+key+'.png');dest=SOURCE/(style+'_'+name+'.png')
   if not dest.exists():shutil.copy2(src,dest)
  background(style,SOURCE/(style+'_page.png'));medallion(style,SOURCE/(style+'_medallion.png'));corner(style);divider(style)
 emblem()
 for name in ['kills','thefts','quests','thane','property','gold','alert','news','standing','effects','reputation','titles','chronicle','stats','settings']:icon(name).save(OUT/(name+'.png'))
 print('36 runtime assets built')
if __name__=='__main__':main()
