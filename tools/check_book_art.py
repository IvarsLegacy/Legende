from pathlib import Path
import json,hashlib,math
import numpy as np
from PIL import Image,ImageDraw,ImageFont
from build_book_art import OUT,DOC,SRC,INK,COLORS,ICC
def font(n):return ImageFont.truetype(r'C:\Windows\Fonts\georgia.ttf',n)
def small(n):return ImageFont.truetype(r'C:\Windows\Fonts\segoeui.ttf',n)
STYLES=list(SRC);ICONS=['kills','thefts','quests','thane','property','gold','alert','news','standing','effects','reputation','titles','chronicle','stats','settings']
expected={f'{s}/page.jpg':(2048,2048) for s in STYLES}
expected.update({f'{s}/{n}.png':size for s in STYLES for n,size in [('corner',(256,256)),('divider',(1600,48)),('medallion',(512,512))]})
expected.update({'emblem.png':(512,512),**{i+'.png':(64,64) for i in ICONS}})
assert len(expected)==36
rows=[];checks={}
def lum(a):
 a=a/255.;v=np.where(a<=.04045,a/12.92,((a+.055)/1.055)**2.4);return v@np.array([.2126,.7152,.0722])
for rel,size in expected.items():
 p=OUT/rel;im=Image.open(p);im.verify();im=Image.open(p);assert im.size==size
 assert im.info.get('icc_profile')
 if p.suffix=='.png':
  assert im.mode=='RGBA';a=np.asarray(im);alpha=a[:,:,3];assert alpha.min()==0 and alpha.max()==255
  if rel=='emblem.png' or rel in [n+'.png' for n in ICONS]:assert (a[:,:,:3][alpha>0]==255).all()
  if 'medallion' in rel:
   y,x=np.mgrid[0:512,0:512];hole=np.hypot(x-255.5,y-255.5)<=184.5
   assert not alpha[hole].any();assert not alpha[:12].any() and not alpha[-12:].any() and not alpha[:,:12].any() and not alpha[:,-12:].any()
 else:assert im.mode=='RGB'
 rows.append({'file':rel,'width':size[0],'height':size[1],'mode':im.mode,'sha256':hashlib.sha256(p.read_bytes()).hexdigest()})
for s in STYLES:
 a=np.asarray(Image.open(OUT/s/'page.jpg'),dtype=float);text=np.array(tuple(bytes.fromhex(INK[s][1:])));L=lum(a);T=lum(text)
 c=(np.maximum(L,T)+.05)/(np.minimum(L,T)+.05)
 checks[s]={'mean_rgb':a.mean((0,1)).round(2).tolist(),'mean_srgb_brightness_percent':round(float((a@np.array([.2126,.7152,.0722])).mean()/255*100),2),'main_text_min_contrast':round(float(c.min()),2),'main_text_5percentile_contrast':round(float(np.quantile(c,.05)),2),'opposite_edge_max_difference_8bit':int(max(np.abs(a[0]-a[-1]).max(),np.abs(a[:,0]-a[:,-1]).max()))}
 assert np.quantile(c,.05)>7,(s,checks[s])
sheet=Image.new('RGB',(2560,800))
for n,s in enumerate(STYLES):
 bg=Image.open(OUT/s/'page.jpg').resize((800,800));panel=bg.crop((144,0,656,800)).convert('RGBA');d=ImageDraw.Draw(panel);ink=INK[s];muted=COLORS[s]
 for corner,pos,flip in [('tl',(12,12),None),('tr',(416,12),'h'),('bl',(12,704),'v'),('br',(416,704),'both')]:
  c=Image.open(OUT/s/'corner.png').resize((84,84))
  if flip in ['h','both']:c=c.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
  if flip in ['v','both']:c=c.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
  panel.alpha_composite(c,pos)
 em=Image.open(OUT/'emblem.png').resize((58,58));e=np.asarray(em).copy();e[:,:,:3]=tuple(bytes.fromhex(ink[1:]));panel.alpha_composite(Image.fromarray(e),(227,39))
 d=ImageDraw.Draw(panel);d.text((256,111),'Book of Legend',font=font(31),anchor='mt',fill=ink)
 panel.alpha_composite(Image.open(OUT/s/'divider.png').resize((446,14)),(33,162))
 d=ImageDraw.Draw(panel);d.text((256,198),s.upper(),font=small(16),anchor='mt',fill=muted)
 for j,(label,value) in enumerate([('Morality','64'),('Fame','72'),('Standing','48')]):
  x=27+j*158;m=Image.open(OUT/s/'medallion.png').resize((142,142));panel.alpha_composite(m,(x,251));d=ImageDraw.Draw(panel)
  d.arc((x+28,279,x+114,365),-90,165,fill=ink,width=4);d.text((x+71,321),value,font=font(29),anchor='mm',fill=ink);d.text((x+71,410),label,font=small(18),anchor='mt',fill=ink)
 d.text((43,475),'Chronicle',font=font(26),fill=ink)
 for i,t in enumerate(['A name carried beyond the hold.','Deeds remembered, promises kept.','Your standing grows with every choice.']):d.text((43,523+i*35),t,font=small(19),fill=ink)
 for i,ic in enumerate(['quests','reputation','property','gold','chronicle','settings']):
  im=Image.open(OUT/(ic+'.png')).resize((32,32));a=np.asarray(im).copy();a[:,:,:3]=tuple(bytes.fromhex(ink[1:]));panel.alpha_composite(Image.fromarray(a),(43+i*73,665))
 sheet.paste(panel.convert('RGB'),(n*512,0))
sheet.save(DOC/'VORSCHAU_STILE.png',icc_profile=ICC)
icons=Image.new('RGB',(1500,660),(30,28,25));d=ImageDraw.Draw(icons)
for n,name in enumerate(ICONS):
 x=n%5*300;y=n//5*220;im=Image.open(OUT/(name+'.png'));icons.paste(im,(x+36,y+54),im);large=im.resize((128,128));icons.paste(large,(x+131,y+22),large);d.text((x+25,y+171),name,font=small(18),fill='#e8dcc6');d.text((x+25,y+193),'64 px / 2x',font=small(12),fill='#a08e73')
icons.save(DOC/'VORSCHAU_ICONS.png',icc_profile=ICC)
orn=Image.new('RGB',(1600,900),(28,26,23));d=ImageDraw.Draw(orn)
for n,s in enumerate(STYLES):
 y=n*180;d.text((20,y+12),s,font=small(18),fill=COLORS[s]);im=Image.open(OUT/s/'corner.png').resize((154,154));orn.paste(im,(150,y+12),im);im=Image.open(OUT/s/'divider.png').resize((1200,36));orn.paste(im,(360,y+70),im)
orn.save(DOC/'VORSCHAU_ORNAMENTE.png',icc_profile=ICC)
(DOC/'FILES.json').write_text(json.dumps(rows,indent=2),encoding='utf-8')
(DOC/'CHECKS.json').write_text(json.dumps(checks,indent=2),encoding='utf-8')
(DOC/'FILES.txt').write_text('\n'.join(f"{r['file']} | {r['width']}x{r['height']} {r['mode']} | SHA256 {r['sha256']}" for r in rows)+'\n',encoding='utf-8-sig')
print('36 assets validated',json.dumps(checks))

