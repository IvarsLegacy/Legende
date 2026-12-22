"""Round 2 delivery: generated raster inputs only; no motif drawing.
Only crop/resize, background cutout, seam blending, white icon conversion.
Contact sheets contain labels for review, never used as game assets.
"""
from pathlib import Path
import json, hashlib, sys, shutil, os, msvcrt
from PIL import Image, ImageOps, ImageDraw, ImageFont
import numpy as np

ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'view/Legende/img'
DOC=ROOT/'docs/book-art-round2'
DOC.mkdir(parents=True,exist_ok=True)
STYLES={
 'rose':'gothic plum-black velvet #0e0b0e #21151d #2b2027, rose-gold #b9787f, frame #8a4f58, highlight #f0a9c7; thorned roses and elegant gothic filigree',
 'juniper':'deep evergreen wood and leather #0d1712 #12231c #253d33, pewter #8fa89a frame #5f7a6b highlights #9ad6b2; juniper sprigs and small blue berries #6f86b8',
 'sapphire':'midnight blue enamel #07101f #0a1527 #172943 and polished blue steel #6f8fd0 frame #3e5a9a highlights #94c9ff; restrained small star motifs',
 'burgundy':'wine-red velvet #1b080f #300d19 #4a1728, dark mahogany, blackened antique gold #a8834a frame #6e2a3c highlights #ff9fbd; restrained ornate scrollwork',
 'violet':'dusky violet #120f22 #191627 #302a49, amethyst inlays #9781eb, pale silver #a9a3c4 frame #5b4f8a highlights #bca9ff; elegant night filigree',
 'goldsilver':'graphite #090a0c #30343a, steel-silver panels #50565e #bbc2ca, antique-gold lines #756238 #d7b75f highlights #f2d894; two metals visibly different, geometric engraving',
 'gold':'Nordic oiled dark leather #140f09 #241b10 #3a2a16, gilded brass #b98f4a frame #8a6a37 highlights #e2bb6e; original interlaced knotwork',
 'parchment':'illuminated manuscript vellum #d6c08e #ecdcb4 #c9ad78, brown ink #6b4520 #7a5326 highlights #fff8e1 and oxblood #7c2d1a; pen tendrils, calm LIGHT center',
 'frost':'Nordic barrow slate #0e1217 #1b222a #2c3a48, rime-crusted silver #8fa6b8 frame #7d93a6 highlight #cfe2f0; shallow icy engraved bands',
 'daedric':'black volcanic glass #0b0505 #1c0e0c #3c140e, thorned black iron with ember copper #b8412a frame #8e2c1c restrained highlights #ff8a5c; no letters or runes',
 'dwemer':'bronze machinery #0f0e0b #1d1a14 #34301f, riveted bronze plates #a0703a and small gears, verdigris #4f9a8a highlights #6fd0bc; original abstract mechanical ornament',
}
BASE={
 'page.jpg':((2048,2048),'Full-bleed perfectly seamless on BOTH axes flat material texture, calm evenly lit fine grain only, no ornaments or border or vignette, 8-15 percent brightness. No repeating identifiable motifs.','xy'),
 'corner.png':((256,256),'Isolated top-left L-shaped corner ornament, extends right and down, complete tapered ends, clean margin, transparent background and negative space.',None),
 'divider.png':((1600,48),'Single extremely long THIN horizontal divider, tiny central motif and tapered line ornament to both sides, complete ends. Central ornament height only 3 percent of width, lots of transparent space above and below for crop. Real transparent background.',None),
 'medallion.png':((512,512),'Single exact circular ornamental RING only, front-facing. Outer diameter 94 percent of image width, inner hole exactly 72 percent of IMAGE width and fully transparent. All ornament confined to annulus, no inward hanging pieces. Transparent outside.',None),
}
A={
 'frame.png':((1024,1024),'Square outer journal frame for 9-slice. Thick ornate border exactly 112px wide at 1024px, bosses inside border, center square fully transparent, complete uncropped corners and tiny transparent outside margin. All ornament strictly inside outer 11 percent, straight repeatable undecorated edge middle.',None,112),
 'header.png':((2400,240),'Single horizontal wide title cartouche plate, 10:1 aspect silhouette, end caps or curled ends ornamental, long calm blank center behind text. Transparent around whole object, no letters.',None,0),
 'aside.jpg':((512,2048),'Full-bleed very dark vertical carved leather/wood strip, spine-like texture, seamless vertically top-to-bottom, calm background slightly darker than page, no horizontal bright lines, no text.', 'y',0),
 'tab.png':((640,128),'Single horizontal plain engraved tab plate, 5:1 aspect. 9-slice border 40px, flat calm center, all detail only outer edge, no text. Isolated transparent surroundings.',None,40),
 'tab_active.png':((640,128),'Single horizontal ACTIVE engraved tab plate, 5:1 aspect, same as inactive with subtle glowing inlay line and small jewel or rivet at left end. 9-slice border 40px, flat calm center, no text. Transparent surroundings.',None,40),
 'card.png':((640,200),'Single horizontal row/card panel, 3.2:1 aspect, 9-slice border 36px. Thin engraved inner border and tiny corner flourishes, very subtle. Calm blank dark central area (light for parchment), transparent outside.',None,36),
 'button.png':((480,112),'Single horizontal raised button plate/metal tag, aspect 4.3:1. 9-slice border40px, flat calm blank center, detailed ends only, no words. Transparent outside.',None,40),
 'button_hover.png':((480,112),'Single horizontal HOVER raised button plate/metal tag, aspect4.3:1. Same as idle but slightly warmer faint rim glow. 9-slice border40px, calm blank center no words. Transparent outside.',None,40),
 'toggle_off.png':((192,96),'Single small 2:1 sliding-latch switch housing, lever on LEFT, OFF unlit. Antique physical game-menu control, clear silhouette, transparent surroundings.',None,0),
 'toggle_on.png':((192,96),'Single small 2:1 sliding-latch switch housing, lever on RIGHT, ON with small subtle good-green #9cc47a gem. Antique physical game-menu control, clear silhouette, transparent surroundings.',None,0),
 'bar_frame.png':((1200,56),'Single extremely long thin horizontal empty value bar frame, 21.4:1 silhouette, border28px at final1200x56. Thin engraved metal rim, central channel completely transparent, endcaps complete, extra transparent vertical space to crop. No center badge.',None,28),
 'bar_fill.png':((1024,36),'Full-bleed extremely thin horizontal value-bar fill MATERIAL texture, seamless horizontally. Calm softly luminous material appropriate to this skin, no frame or cap, no central object, suitable for tinting. Fine grain.', 'x',0),
 'scroll_thumb.png':((40,320),'One tall narrow vertical scrollbar thumb, 1:8 aspect, slender rod or chain link. 9-slice border40px at final40x320, plain straight repeatable middle. Transparent surroundings.',None,40),
 'seal.png':((384,384),'Single round stamped wax seal or medal, original abstract emblem without letters. Oxblood wax for gold/parchment, frost-blue wax for frost, black wax ember cracks for daedric, bronze disc for dwemer; material matched to palette for others. Complete silhouette with margin transparent background.',None,0),
 'ribbon.png':((1200,160),'Single wide horizontal cloth sash/ribbon, 7.5:1 aspect, folded ends, subtle style-matched edging, calm long blank middle for section titles. Whole silhouette transparent surroundings, no text.',None,0),
 'vignette.png':((2048,1152),'Widescreen16:9 soft dark vignette overlay with subtle style-specific smoke/frost/embers/steam at EDGES only. Middle 75percent completely transparent. No frame or solid backing, no central motif. Fine edge atmosphere.',None,0),
}

def tasks():
 out=[]
 def add(path,size,desc,seam=None,border=0,style=None,white=False):
  core=('Palette and material: '+STYLES[style]+'. ') if style else ''
  prompt='Use case: stylized-concept. Production raster game UI asset, one asset ONLY. '+core+desc+' Intended exact output '+str(size[0])+'x'+str(size[1])+'px. Original handcrafted medieval fantasy RPG book menu aesthetic, natural painted/engraved detail, consistent shallow engraving, soft light from upper left. No copied game assets, no Bethesda imagery, no logos, NO TEXT, NO LETTERS, NO LEGIBLE RUNES. '+('Real alpha transparency, no fake checkerboard, no white or black backdrop. ' if path.endswith('.png') and not seam else 'Flat even light, no cast shadows. ')+'Readable at TV viewing distance, calm center and ornament at edges.'
  out.append(dict(path=path,size=size,prompt=prompt,transparent=path.endswith('.png') and not seam,seam=seam,border=border,style=style,white=white))
 for s in list(STYLES)[:6]:
  for f,(size,desc,seam) in BASE.items():add(s+'/'+f,size,desc,seam,style=s)
 for names in [('frame.png','header.png','card.png','tab.png','tab_active.png')]:
  for s in STYLES:
   for f in names:
    size,desc,seam,border=A[f];add(s+'/'+f,size,desc,seam,border,s)
 icons=dict(overview='open book',axes='compass rose',back='curved back arrow',chev='small arrowhead',coin='coin',crown='crown',hand='hand',heart='heart',house='house',info='stone with a simple dot',moon='crescent moon',mountain='mountain',person='person silhouette',pin='map pin',scroll='scroll',shield='shield',sword='sword',letter='sealed letter',missive='noticeboard with pinned blank notes',bounty='torn blank wanted note pierced by dagger',link='two chain links',mine='pickaxe',farm='wheat sheaf',inn='tankard',shop='balance scales',drunk='tipped tankard',donation='offering bowl with coin',dragon='dragon head',vampire='blood drop with fangs',werewolf='paw with claws',outcast='broken chain',halo='halo ring',horns='horns',aura='soft flame',ostim='two interlocked rings',love='two interlocked rings',music='lute',herald='herald horn with blank banner',courier='satchel')
 for f,subject in icons.items():add('icons/'+f+'.png',(128,128),'One monochrome WHITE line-art icon: '+subject+'. Flat line art, 3px strokes at128px, centered with8px padding, clean silhouette, no shading no gray fill.',white=True)
 crests=dict(wr='running horse in profile',fk='stag skull within wreath',re='ram horns over mountain',ha='wolf head',hj='heron over reeds',pa='bear paw',wi='owl on tower',em='rearing bear',ri='fish over crossed key and dagger',rr='raven on rock')
 for f,subject in crests.items():add('hold_'+f+'.png',(512,512),'One original heraldic shield containing '+subject+'. Monochrome white flat line art, 3-4px strokes at512px, single bold charge readable48px, no copied game heraldry.',white=True)
 for s in STYLES:
  for f,(size,desc,seam,border) in A.items():
   if f not in ('frame.png','header.png','card.png','tab.png','tab_active.png','vignette.png'):add(s+'/'+f,size,desc,seam,border,s)
 estates=dict(house='rural timber and stone manor house',shop='medieval shop exterior with blank hanging board',inn='welcoming inn exterior at dusk',farm='farmstead with fields and barn',mine='mine entrance in a rocky hillside',mill='watermill beside a quiet stream',stable='stable with horse in distant silhouette',special='small tower keep')
 for f,subject in estates.items():add('estate_'+f+'.jpg',(1024,576),'One painted property illustration: '+subject+'. Oil on canvas, muted warm candle/daylight, slight vignette, original imaginary medieval landscape, no real game location, no people close-up.')
 badges=dict(unknown='closed eye',newcomer='open door',neutral='level balance scales',disliked='turned back/cold shoulder silhouette',liked='raised cup',hated='broken shield',admired='laurel wreath',feared='skull with crown',worshipped='radiant sun over two hands')
 for f,subject in badges.items():add('lvl_'+f+'.png',(256,256),'One monochrome WHITE line-art standing badge: '+subject+'. Clean 3px line style, centered, no shading, no text.',white=True)
 shapes=dict(a='one dot',b='one ring',x='one triangle',y='one square',lb='left-facing short horizontal bar',rb='right-facing short horizontal bar',lt='left-facing bent bar',rt='right-facing bent bar',start='two vertical bars',dpad='four simple directional wedges')
 for version in ('stone','coin'):
  for f,subject in shapes.items():add(('' if version=='stone' else 'controller_coin/')+'pad_'+f+'.png',(128,128),'One round carved '+version+' controller hint glyph with abstract mark: '+subject+'. Original neutral hardware symbol, NO letters A B X Y L R, no console logos. All silhouette inside margin.')
 for s in STYLES:
  size,desc,seam,border=A['vignette.png'];add(s+'/vignette.png',size,desc,seam,border,s)
 return out

def prepare():
 data=tasks();(DOC/'tasks.json').write_text(json.dumps(data,indent=2),encoding='utf-8');print(len(data),'requested outputs queued')

def seamless(im,axes):
 # Heal opposing edge pixels with a narrow source-only blend; no mirrored tiles.
 a=np.asarray(im.convert('RGB')).astype(np.float32)
 for axis,letter in [(0,'y'),(1,'x')]:
  if letter not in axes:continue
  b=np.swapaxes(a,0,axis);n=min(32,b.shape[0]//8)
  avg=(b[0]+b[-1])/2
  dl=avg-b[0];dr=avg-b[-1]
  for i in range(n):
   w=(1-i/n)**2;b[i]+=dl*w;b[-1-i]+=dr*w
  a=np.swapaxes(b,0,axis)
 return Image.fromarray(np.uint8(np.clip(a,0,255)))

def frame_slice(im):
 # Slice and resize the generated frame so corner ornaments stay within 112px.
 # No drawn/recreated ornament; every output pixel comes from the source raster.
 w,h=im.size;sx=[0,round(w*.32),round(w*.68),w];sy=[0,round(h*.32),round(h*.68),h]
 tx=[0,112,912,1024];ty=tx
 canvas=Image.new('RGBA',(1024,1024))
 for y in range(3):
  for x in range(3):
   patch=im.crop((sx[x],sy[y],sx[x+1],sy[y+1]))
   patch=patch.resize((tx[x+1]-tx[x],ty[y+1]-ty[y]),Image.Resampling.LANCZOS)
   canvas.paste(patch,(tx[x],ty[y]))
 return canvas

def plate_slice(im,size,border):
 # Resize source slices instead of stretching ornament through the text area.
 w,h=im.size;tw,th=size
 sx=[0,round(w*.32),round(w*.68),w] if tw>2*border else [0,w]
 tx=[0,border,tw-border,tw] if tw>2*border else [0,tw]
 sy=[0,round(h*.4),round(h*.6),h] if th>2*border else [0,h]
 ty=[0,border,th-border,th] if th>2*border else [0,th]
 canvas=Image.new('RGBA',size)
 for y in range(len(sy)-1):
  for x in range(len(sx)-1):
   patch=im.crop((sx[x],sy[y],sx[x+1],sy[y+1]))
   canvas.paste(patch.resize((tx[x+1]-tx[x],ty[y+1]-ty[y]),Image.Resampling.LANCZOS),(tx[x],ty[y]))
 return canvas

def install(index,source):
 t=tasks()[int(index)];dest=OUT/t['path'];ledger=DOC/'delivered.json'
 rows=json.loads(ledger.read_text()) if ledger.exists() else {}
 replacing='--replace-own' in sys.argv and t['path'] in rows
 if '--recover-own' in sys.argv:
  record=json.loads((DOC/'generation'/(str(index)+'.json')).read_text())
  if record['path']!=t['path'] or Path(record['source'])!=Path(source):raise RuntimeError('Recovery provenance mismatch')
  replacing=True
 if t['path'] in rows and not replacing:raise RuntimeError('Already delivered '+t['path'])
 if dest.exists() and not replacing:raise RuntimeError('Target already exists; preserve '+str(dest))
 source=Path(source);im=Image.open(source).convert('RGBA');size=tuple(t['size'])
 if t['transparent'] and not t['path'].endswith('/vignette.png'):
  # Remove low-alpha background residue from generated cutouts, keeping solid art.
  a=np.asarray(im).copy();a[a[:,:,3]<32]=0;im=Image.fromarray(a)
 if t['path'].endswith('/page.jpg'):
  # Take only the calm material center; discard any unwanted generated edge ornament.
  w,h=im.size;im=im.crop((round(w*.22),round(h*.22),round(w*.78),round(h*.78)))
 if t['path'].endswith('/aside.jpg'):
  # Discard any generated top/bottom endcaps before vertical seam healing.
  w,h=im.size;im=im.crop((0,round(h*.22),w,round(h*.78)))
 if t['path'].endswith('/bar_fill.png'):
  # Some generated strips arrive with black letterboxing. Extract only material.
  pixels=np.asarray(im.convert('RGB')).astype(float);w,h=im.size
  band=max(1,h//10);edges=np.concatenate((pixels[:band],pixels[-band:]),axis=0)
  background=np.median(edges.reshape(-1,3),axis=0)
  contrast=np.abs(pixels-background).mean(axis=(1,2))
  active=np.flatnonzero(contrast>max(2,float(contrast.max())*.15))
  if len(active):y0=int(active[0]);y1=int(active[-1])+1
  else:y0=0;y1=h
  inset=max(0,round((y1-y0)*.05))
  im=im.crop((round(w*.2),y0+inset,round(w*.8),y1-inset))
 if t['transparent'] and t['path'].split('/')[-1]!='vignette.png':
  if im.getchannel('A').getextrema()[0]==255:raise RuntimeError('Missing alpha')
  bbox=im.getchannel('A').point(lambda v:255 if v>8 else 0).getbbox()
  if not bbox:raise RuntimeError('Empty image')
  im=im.crop(bbox);inner=(size[0]-max(2,round(size[0]*.02))*2,size[1]-max(1,round(size[1]*.03))*2)
  if t['path'].startswith('icons/') and size==(128,128):inner=(112,112)
  # Resize the generated complete silhouette into the required UI footprint.
  if '--prepared' in sys.argv:im=im.resize(size,Image.Resampling.LANCZOS)
  elif t['path'].endswith('/frame.png'):im=frame_slice(im)
  elif t['border']:im=plate_slice(im,size,t['border'])
  elif t['path'].endswith(('corner.png','medallion.png','seal.png')) or t['white'] or '/pad_' in t['path'] or t['path'].startswith('pad_'):
   im=ImageOps.contain(im,inner,Image.Resampling.LANCZOS)
  else:im=im.resize(inner,Image.Resampling.LANCZOS)
  canvas=Image.new('RGBA',size);canvas.paste(im,((size[0]-im.width)//2,(size[1]-im.height)//2));im=canvas
 else:im=im.resize(size,Image.Resampling.LANCZOS)
 if t['path'].endswith('/vignette.png'):
  # Background cutout: keep the central reading area completely unobstructed.
  a=np.asarray(im).copy();w,h=size
  a[round(h*.125):round(h*.875),round(w*.125):round(w*.875),3]=0
  im=Image.fromarray(a)
 if t['path'].endswith('medallion.png'):
  a=np.asarray(im).copy();yy,xx=np.ogrid[:size[1],:size[0]];a[(xx-(size[0]-1)/2)**2+(yy-(size[1]-1)/2)**2<(.36*size[0])**2,3]=0;im=Image.fromarray(a)
 if t['white']:
  a=np.asarray(im).copy();a[:,:,:3]=255;im=Image.fromarray(a)
 if t['seam']:im=seamless(im,t['seam'])
 dest.parent.mkdir(parents=True,exist_ok=True)
 if dest.suffix=='.jpg':im.convert('RGB').save(dest,quality=88,subsampling=0)
 else:im.convert('RGBA').save(dest)
 src=DOC/'source'/t['path'].replace('.jpg','.png');src.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(source,src)
 rows[t['path']]=dict(size=size,sha256=hashlib.sha256(dest.read_bytes()).hexdigest(),source=str(source),prompt=t['prompt'],seam=t['seam'],border=t['border'],prepared='--prepared' in sys.argv)
 temp=ledger.with_suffix('.'+str(os.getpid())+'.tmp');temp.write_text(json.dumps(rows,indent=2),encoding='utf-8');temp.replace(ledger)
 slices={f:b for f,(_,_,_,b) in A.items() if b};(dest.parent/'slices.json').write_text(json.dumps(slices,indent=2)) if t['style'] else None
 print('DELIVERED',t['path'],size)

def report():
 rows=json.loads((DOC/'delivered.json').read_text()) if (DOC/'delivered.json').exists() else {};todo=[t['path'] for t in tasks() if t['path'] not in rows]
 (DOC/'OFFEN.txt').write_text('\n'.join(todo)+'\n',encoding='utf-8')
 (DOC/'FILES.txt').write_text('\n'.join(f'{r["sha256"]}  {p}' for p,r in sorted(rows.items()))+'\n',encoding='utf-8')
 ordered=[t['path'] for t in tasks() if t['path'] in rows]
 groups={s:[p for p in ordered if p.startswith(s+'/')] for s in STYLES}
 for s in STYLES:
  for f in reversed(list(BASE)):
   p=s+'/'+f
   if (OUT/p).exists() and p not in groups[s]:groups[s].insert(0,p)
 groups.update({
  'shared-icons':[p for p in ordered if p.startswith('icons/')],
  'shared-crests':[p for p in ordered if p.startswith('hold_')],
  'shared-standing':[p for p in ordered if p.startswith('lvl_')],
  'shared-controller':[p for p in ordered if p.startswith(('pad_','controller_coin/'))],
  'shared-estates':[p for p in ordered if p.startswith('estate_')],
 })
 for s,members in groups.items():
  if not members:continue
  sheet=Image.new('RGB',(1100,((len(members)+2)//3)*260),(28,29,32));draw=ImageDraw.Draw(sheet)
  for k,p in enumerate(members):
   image=Image.open(OUT/p).convert('RGBA');image.thumbnail((340,220));x=(k%3)*365+10;y=(k//3)*260+25
   sheet.paste(image,(x+(340-image.width)//2,y),image);draw.text((x,y-20),p,fill='white')
  folder=OUT/'_sheets';folder.mkdir(exist_ok=True);sheet.save(folder/(s+'.jpg'),quality=88)
 print(json.dumps(dict(delivered=len(rows),remaining=len(todo)),indent=2))

if __name__=='__main__':
 if sys.argv[1]=='prepare':prepare()
 elif sys.argv[1]=='install':
  lockfile=DOC/'.install.lock'
  if not lockfile.exists():lockfile.write_bytes(b'0')
  with open(lockfile,'r+b') as lock:
   lock.seek(0);msvcrt.locking(lock.fileno(),msvcrt.LK_LOCK,1)
   try:install(sys.argv[2],sys.argv[3])
   finally:lock.seek(0);msvcrt.locking(lock.fileno(),msvcrt.LK_UNLCK,1)
 elif sys.argv[1]=='report':report()
