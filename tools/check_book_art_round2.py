"""Technical delivery checks, no game/Vortex changes."""
import json, hashlib
import numpy as np
from PIL import Image
import book_art_round2 as b

rows=json.loads((b.DOC/'delivered.json').read_text())
expected={t['path']:t for t in b.tasks()}
failures=[];checks=[];unregistered=[]
for path,t in expected.items():
 p=b.OUT/path
 if p.exists() and path not in rows:unregistered.append(path)
for path,r in rows.items():
 t=expected[path];p=b.OUT/path;im=Image.open(p);a=np.asarray(im)
 record=dict(path=path,size=list(im.size),mode=im.mode,sha256=hashlib.sha256(p.read_bytes()).hexdigest())
 if list(im.size)!=t['size'] and tuple(im.size)!=tuple(t['size']):failures.append(path+': dimensions')
 if record['sha256']!=r['sha256']:failures.append(path+': checksum changed')
 if path.endswith('.png'):
  if im.mode!='RGBA':failures.append(path+': missing RGBA')
  else:
   record['alpha_range']=list(im.getchannel('A').getextrema())
   if t['transparent'] and record['alpha_range'][0]!=0:failures.append(path+': missing transparent background')
   if t['white'] and np.any(a[:,:,:3][a[:,:,3]>0]!=255):failures.append(path+': nonwhite icon')
   if path.startswith('icons/') and (np.any(a[:8,:,3]) or np.any(a[-8:,:,3]) or np.any(a[:,:8,3]) or np.any(a[:,-8:,3])):failures.append(path+': icon padding below 8px')
   if path.endswith('/medallion.png'):
    yy,xx=np.ogrid[:im.height,:im.width];hole=(xx-(im.width-1)/2)**2+(yy-(im.height-1)/2)**2<(.36*im.width)**2
    if a[:,:,3][hole].max()!=0:failures.append(path+': central 72 percent not clear')
   if path.endswith('/frame.png') and a[112:-112,112:-112,3].max()!=0:failures.append(path+': 112px frame center not clear')
   if path.endswith('/vignette.png') and np.any(a[144:1008,256:1792,3]):failures.append(path+': vignette reading area not transparent')
 if t['seam']:
  rgb=np.asarray(im.convert('RGB')).astype(float)
  record['seam_mean_delta']={}
  if 'x' in t['seam']:record['seam_mean_delta']['x']=float(np.abs(rgb[:,0]-rgb[:,-1]).mean())
  if 'y' in t['seam']:record['seam_mean_delta']['y']=float(np.abs(rgb[0]-rgb[-1]).mean())
  if max(record['seam_mean_delta'].values())>4:failures.append(path+': seam discontinuity')
  if path.endswith('/bar_fill.png'):
   means=rgb.mean(axis=(1,2))
   if means.min()<means.max()*.05:failures.append(path+': empty letterbox rows in fill')
 if path.endswith('/page.jpg') and path.split('/')[0] in list(b.STYLES)[:6]:
  rgb=np.asarray(im.convert('RGB')).astype(float);record['luminance_percent']=float((rgb@np.array([.2126,.7152,.0722])).mean()/2.55)
  if not 8<=record['luminance_percent']<=15:failures.append(path+': brightness outside 8-15 percent')
 checks.append(record)
result=dict(expected=len(expected),delivered=len(rows),remaining=len(expected)-len(rows),unregistered=unregistered,failures=failures,checks=checks,in_game_tested=False)
(b.DOC/'CHECKS.json').write_text(json.dumps(result,indent=2),encoding='utf-8')
print(json.dumps({k:v for k,v in result.items() if k!='checks'},indent=2))
