"""Generate private first-person geometry from legally owned Eddie resources.
The cache contains owned data; never distribute it with the mod or source.
"""
import argparse,json,struct,io,re
from pathlib import Path
from collections import defaultdict
import numpy as np
from PIL import Image
from build_eddie_rig import mesh,skeleton

def fnv(data):
 h=14695981039346656037
 for v in data:h=((h^v)*1099511628211)&0xffffffffffffffff
 return h

def clip_skin(sub,hidden,spine,plane,minimum_cap_area=0.,cap_texture=None,rounded=False,cap_height=None,neck=None):
 palette=sub['palette'];local_spine=palette.index(spine)
 raw=np.frombuffer(sub['raw_vertices'],np.uint8).reshape(-1,48)
 affected=np.any(np.array(hidden)[sub['joints']]&(sub['weights']>0),axis=1)
 # Clip the whole connected neck surface, including its unweighted collar
 # edge. Testing only triangles with neck weights leaves an open seam where
 # the authored blend transitions to SpineTop.
 while True:
  touched=sub['triangles'][np.any(affected[sub['triangles']],axis=1)].reshape(-1)
  before=int(affected.sum());affected[touched]=True
  if int(affected.sum())==before:break
 vertices=[bytes(v) for v in raw];indices=[];cuts=[]
 def original(i):
  weights={int(j):float(w) for j,w in zip(sub['joints'][i],sub['weights'][i]) if w>0}
  return [sub['p'][i].astype(float),sub['n'][i].astype(float),sub['uv'][i].astype(float),weights,bytes(raw[i])]
 def mix(a,b,t):
  weights={j:a[3].get(j,0)*(1-t)+b[3].get(j,0)*t for j in a[3].keys()|b[3].keys()}
  # Clipping creates new vertices within a native triangle. Interpolate its
  # secondary UV, tangent and colours as well as its position/normal; copying
  # one endpoint makes visible lighting steps along every new cut edge.
  template=bytearray(a[4])
  for offset,count in ((20,2),(32,4)):
   av=np.frombuffer(a[4][offset:offset+count*2],'<f2').astype(float)
   bv=np.frombuffer(b[4][offset:offset+count*2],'<f2').astype(float)
   template[offset:offset+count*2]=np.asarray(av*(1-t)+bv*t,dtype='<f2').tobytes()
  for offset in range(40,48):template[offset]=round(a[4][offset]*(1-t)+b[4][offset]*t)
  return [a[0]*(1-t)+b[0]*t,a[1]*(1-t)+b[1]*t,a[2]*(1-t)+b[2]*t,weights,bytes(template)]
 def emit(v,cap=False,material=None):
  p,n,uv,weights,template=v;data=bytearray(template)
  mapped=defaultdict(float)
  for j,w in weights.items():mapped[(spine if neck is None else neck) if hidden[j] else j]+=w
  chosen=sorted(mapped.items(),key=lambda x:x[1],reverse=True)[:4]
  total=sum(w for j,w in chosen);quant=[round(w/total*255) for j,w in chosen];quant[0]+=255-sum(quant)
  data[:4]=bytes([palette.index(j) for j,w in chosen]+[local_spine]*(4-len(chosen)))
  data[4:8]=bytes(quant+[0]*(4-len(chosen)))
  n=n/max(np.linalg.norm(n),1e-10)
  data[8:14]=np.asarray(p,dtype='<f2').tobytes();data[16:20]=np.asarray(uv,dtype='<f2').tobytes();data[24:30]=np.asarray(n,dtype='<f2').tobytes()
  if cap:
   # Native RenderMesh packs tangent handedness and baked occlusion into
   # COLOR0 alpha: sign(2*a-1), abs(2*a-1). The new closure has no authored
   # under-chin occluder. Preserve handedness without copying that baked
   # shadow onto an entirely new surface.
   data[43]=255 if template[43]>=128 else 0
   # COLOR1.rgb is a second authored under-chin tint, multiplied into albedo
   # by the native skin shader. It belongs to the removed face, not the new
   # closure. Keep native dynamic lighting but remove that baked face tint.
   data[44:47]=bytes([255,255,255])
   if material is not None:data[40:48]=material
   # The live declaration confirms FLOAT16_4 TANGENT at +32. Keep its
   # authored fourth channel, but make xyz perpendicular to the new cap
   # normal so native normal mapping has a valid tangent frame.
   tangent=np.frombuffer(template[32:38],dtype='<f2').astype(float)
   tangent-=n*np.dot(tangent,n)
   if not np.isfinite(tangent).all() or np.linalg.norm(tangent)<1e-6:
    axis=np.eye(3)[np.argmin(np.abs(n))];tangent=axis-n*np.dot(axis,n)
   tangent/=np.linalg.norm(tangent)
   data[32:38]=np.asarray(tangent,dtype='<f2').tobytes()
  vertices.append(bytes(data));return len(vertices)-1
 for tri in sub['triangles']:
  if not any(affected[tri]):indices.extend(int(i) for i in tri);continue
  polygon=[original(int(i)) for i in tri];clipped=[];crossings=[]
  for a,b in zip(polygon,polygon[1:]+polygon[:1]):
   ina=a[0][1]<=plane;inb=b[0][1]<=plane
   if ina:clipped.append(a)
   if ina!=inb:
    v=mix(a,b,(plane-a[0][1])/(b[0][1]-a[0][1]));v[0][1]=plane;clipped.append(v);crossings.append(v)
  if len(crossings)==2:cuts.append(crossings)
  if len(clipped)>=3:
   ids=[emit(v) for v in clipped]
   for i in range(1,len(ids)-1):indices.extend([ids[0],ids[i],ids[i+1]])
 # Weld seams and walk the actual boundary; lower-detail neck loops can be
 # concave. A degree-two boundary alone does not make a center fan safe.
 points={};adj=defaultdict(set)
 def key(v):return tuple(round(float(x),6) for x in v[0])
 for a,b in cuts:
  ka,kb=key(a),key(b)
  if ka==kb:continue
  points[ka]=a;points[kb]=b;adj[ka].add(kb);adj[kb].add(ka)
 if not points:raise ValueError('No neck intersection')
 # The authored collar has front and back skin strips separated beneath
 # the shirt. Bridge their measured short seams, preserving every cut edge.
 # Larger openings and branches fail import instead of making a chest cap.
 ends=[k for k,v in adj.items() if len(v)==1]
 while len(ends)>=2:
  pairs=[(np.linalg.norm(np.array(a)-b),a,b) for i,a in enumerate(ends) for b in ends[i+1:]]
  distance,a,b=min(pairs)
  if distance>=.10:raise ValueError('Unbounded collar seam')
  adj[a].add(b);adj[b].add(a);ends.remove(a);ends.remove(b)
 if any(len(v)!=2 for v in adj.values()):raise ValueError('Nonmanifold neck intersection')
 remaining=set(points);loops=0
 while remaining:
  start=next(iter(remaining));order=[];at=start;previous=None
  while True:
   order.append(at);remaining.remove(at)
   choices=adj[at]-({previous} if previous is not None else set());nxt=sorted(choices)[0]
   previous,at=at,nxt
   if at==start:break
   if at not in remaining:raise ValueError('Crossed neck loop')
  ring=[points[k] for k in order];positions=np.array([v[0] for v in ring]);center=positions.mean(0)
  area=sum(np.cross(positions[i]-center,positions[(i+1)%len(ring)]-center)[1] for i in range(len(ring)))
  if abs(area)*.5<minimum_cap_area:raise ValueError('Cut intersects a seam rather than the neck tube')
  if area<0:ring.reverse()
  # Find a center visible from every boundary edge (the polygon kernel).
  # The vertex mean can lie outside a concave LOD's kernel, folding an entire
  # strip of the closure underneath itself and producing a dark sharp notch.
  def side(a,b,p):return (b[2]-a[2])*(p[0]-a[0])-(b[0]-a[0])*(p[2]-a[2])
  if any(side(a[0],b[0],center)<-1e-10 for a,b in zip(ring,ring[1:]+ring[:1])):
   lo=positions.min(0);hi=positions.max(0)
   kernel=[np.array([x,plane,z]) for x,z in [(lo[0],lo[2]),(hi[0],lo[2]),(hi[0],hi[2]),(lo[0],hi[2])]]
   for a,b in zip(ring,ring[1:]+ring[:1]):
    clipped=[]
    for u,v in zip(kernel,kernel[1:]+kernel[:1]):
     su,sv=side(a[0],b[0],u),side(a[0],b[0],v)
     if su>=0:clipped.append(u)
     if (su>=0)!=(sv>=0):clipped.append(u+(v-u)*su/(su-sv))
    kernel=clipped
    if not kernel:raise ValueError('Neck boundary has no nonfolding closure center')
   center=np.mean(kernel,axis=0)
   if any(side(a[0],b[0],center)<=1e-12 for a,b in zip(ring,ring[1:]+ring[:1])):
    raise ValueError('Neck closure center has zero clearance')
  # The neck crosses several disconnected atlas charts. A UV fan through
  # their mean samples unrelated face/hair texels and makes radial streaks.
  # Use an owned neck texel for this hidden-surface closure; preserve
  # the original UVs on the clipped skin wall and use one packed template.
  def surface_score(v):
   if cap_texture is None:return float(v[0][2])
   height,width=cap_texture.shape[:2]
   x=int(np.clip(v[2][0]*width,0,width-1));y=int(np.clip(v[2][1]*height,0,height-1))
   return float(np.mean(cap_texture[y,x,:3]))
  surface=max(ring,key=surface_score)
  normal=np.array([0.,1.,0.]);uv=surface[2]
  if rounded:
   # A planar fan reads as a severed neck when looking down. Close the same
   # measured boundary with a shallow elliptical dome, keeping the collar
   # silhouette and skinning fixed. Its radial normals meet the neck wall.
   radii=np.maximum(np.max(np.abs(positions-center),axis=0),1e-5)
   rise=(min(.035,float(min(radii[0],radii[2]))*.3) if cap_height is None else float(cap_height)-plane)
   if not np.isfinite(rise) or not 0<rise<=.20:raise ValueError('Invalid anatomical closure height')
   # Blend the last 25 mm of the retained wall into the closure's rim normal.
   # The source includes downward-facing under-chin normals; retaining them
   # right up to a newly upward-facing cap creates a bright, jagged crease.
   for index in range(len(raw),len(vertices)):
    data=bytearray(vertices[index]);p=np.frombuffer(data[8:14],'<f2').astype(float)
    if not plane-.025<p[1]<=plane+.001:continue
    amount=float(np.clip((p[1]-(plane-.025))/.025,0,1));amount=amount*amount*(3-2*amount)
    rim=np.array([(p[0]-center[0])/radii[0]**2,0.,(p[2]-center[2])/radii[2]**2]);rim/=max(np.linalg.norm(rim),1e-10)
    n=np.frombuffer(data[24:30],'<f2').astype(float)*(1-amount)+rim*amount;n/=max(np.linalg.norm(n),1e-10)
    tangent=np.frombuffer(data[32:38],'<f2').astype(float);tangent-=n*np.dot(tangent,n)
    if np.linalg.norm(tangent)<1e-6:
     axis=np.eye(3)[np.argmin(np.abs(n))];tangent=axis-n*np.dot(axis,n)
    tangent/=max(np.linalg.norm(tangent),1e-10)
    data[24:30]=np.asarray(n,dtype='<f2').tobytes();data[32:38]=np.asarray(tangent,dtype='<f2').tobytes();vertices[index]=bytes(data)
   def texel(at):
    if cap_texture is None:return np.ones(3)
    height,width=cap_texture.shape[:2]
    return cap_texture[int(np.clip(at[1]*height,0,height-1)),int(np.clip(at[0]*width,0,width-1)),:3][::-1].astype(float)/255
   neutral=np.maximum(texel(uv),1/255)
   rings=[]
   # Equal angular steps resolve the steep rim; three radial rings left a
   # visibly faceted strip between the original wall and the shallow dome.
   for angle in np.linspace(0.,np.pi/2,13)[:-1]:
    fraction=float(np.cos(angle))
    ids=[]
    for v in ring:
     p=center+(v[0]-center)*fraction;p[1]+=rise*np.sqrt(1-fraction*fraction)
     n=np.array([(p[0]-center[0])/radii[0]**2,(p[1]-center[1])/rise**2,(p[2]-center[2])/radii[2]**2])
     blend=float(np.sin(angle));material=bytearray(surface[4][40:48])
     # Use one safe atlas texel, but carry the boundary's authored albedo/tint
     # into it. Fade to untinted skin inside the closure without sampling across
     # disconnected UV charts or leaving a hard material seam at the cut.
     tint=np.frombuffer(v[4][44:47],np.uint8).astype(float)/255
     edge=np.clip(tint*texel(v[2])/neutral,0,1)
     material[4:7]=np.rint(255*(edge*(1-blend)+blend)).astype(np.uint8).tobytes()
     visibility=abs(2*v[4][43]/255-1);visibility+=blend*(1-visibility)
     material[3]=round(255*(1+(1 if surface[4][43]>=128 else -1)*visibility)/2)
     # Identical boundary weights on wall and closure keep the seam welded
     # after neck articulation, not just in the neutral import pose.
     cap_weights={spine:1.} if neck is None else {j:w*(1-blend) for j,w in v[3].items()}
     if neck is not None:cap_weights[neck]=cap_weights.get(neck,0)+blend
     ids.append(emit([p,n,uv,cap_weights,surface[4]],True,material))
    rings.append(ids)
   for outer,inner in zip(rings,rings[1:]):
    for i in range(len(ring)):
     j=(i+1)%len(ring);indices.extend([inner[i],outer[i],outer[j],inner[i],outer[j],inner[j]])
   top=center.copy();top[1]+=rise;center_id=emit([top,normal,uv,{spine if neck is None else neck:1.},surface[4]],True)
   for i in range(len(ring)):indices.extend([center_id,rings[-1][i],rings[-1][(i+1)%len(ring)]])
  else:
   center_id=emit([center,normal,uv,{spine:1.},surface[4]],True)
   ids=[emit([v[0],normal,uv,{spine:1.},surface[4]],True) for v in ring]
   for i in range(len(ids)):indices.extend([center_id,ids[i],ids[(i+1)%len(ids)]])
  loops+=1
 if len(vertices)>65535:raise ValueError('Index range exceeded')
 return b''.join(vertices),np.asarray(indices,dtype='<u2').tobytes(),loops

def build(root,output):
 avatar=root/'characters/bipeds/a01_avatar';bones=skeleton(avatar/'rig/a01_avatar.rig')
 material=(avatar/'materials/skin.material').read_bytes().decode('utf-8',errors='ignore')
 diffuse=re.search(r'DiffuseTexture=@([^;]+)',material)
 if not diffuse:raise ValueError('Skin material has no owned diffuse texture')
 texture=(root/(diffuse.group(1).lower()+'.texture')).read_bytes()
 cap_texture=np.asarray(Image.open(io.BytesIO(texture[texture.index(b'DDS '):])).convert('RGB'))
 neck=next(i for i,b in enumerate(bones) if b['name']=='Neck1');spine=bones[neck]['parent'];hidden=[]
 for i in range(len(bones)):
  ancestor=i
  while ancestor>=0 and ancestor!=neck:ancestor=bones[ancestor]['parent']
  hidden.append(ancestor==neck)
 # The authored collar is above the Neck1 pivot. Cutting at SpineTop clips
 # the chest's V seam instead of the neck tube and exposes the body interior.
 plane=float(bones[neck]['matrix'][3,1])+.030
 # Continue the neck into the removed head volume, ending below the measured
 # eyes. A shallow lid below the chin exposes a broad severed-neck surface
 # at downward gaze. The eye anchor and authored collar boundary stay fixed.
 eyes=[float(b['matrix'][3,1]) for b in bones if b['name'] in ('Lf_Eye','Rt_Eye')]
 if len(eyes)!=2:raise ValueError('Owned eye landmarks are missing')
 cap_height=float(np.mean(eyes))-.030
 records=[];audit=[];identities={}
 signature=14695981039346656037
 for bone in bones:
  for byte in bone['name'].encode()+b'\0':signature=((signature^byte)*1099511628211)&0xffffffffffffffff
 for file in sorted((avatar/'rig').glob('a01_avatar*.mesh')):
  for sub in mesh(file):
   if sub['fmt']!=4:continue
   weight=(np.array(hidden)[sub['joints']]*sub['weights']).sum(1)
   if not np.any(weight):continue
   vb,ib=sub['raw_vertices'],sub['raw_indices'];name=sub['material'].rsplit('/',1)[-1];outvb=b'';loops=0
   neck_palette=0xffffffff
   if name=='skin' and spine in sub['palette']:
    if neck not in sub['palette']:raise ValueError('Closed neck has no cervical palette slot')
    neck_palette=sub['palette'].index(neck)
    try:outvb,outib,loops=clip_skin(sub,hidden,spine,plane,.015,cap_texture,rounded=True,cap_height=cap_height,neck=neck)
    except ValueError as error:
     if str(error)!='No neck intersection':raise
     local_plane=float(sub['p'][weight>0,1].min())+.015
     outvb,outib,loops=clip_skin(sub,hidden,spine,local_plane,.015,cap_texture,rounded=True,cap_height=cap_height,neck=neck)
   elif np.all(weight>.99):outib=b''
   else:
    # Keep clothing in its authored shape. Collapsing its partial neck
    # influences creates spikes across the open collar. Remove only wholly
    # hidden triangles (e.g. mouth pieces sharing the shoe material).
    raw=np.frombuffer(vb,np.uint8).reshape(-1,48).copy()
    kept=sub['triangles'][~np.all(weight[sub['triangles']]>.99,axis=1)]
    if spine in sub['palette']:
     for vertex in range(len(raw)):
      for influence in range(4):
       if raw[vertex,4+influence] and hidden[sub['palette'][raw[vertex,influence]]]:
        raw[vertex,influence]=sub['palette'].index(spine)
    elif np.any((weight>0)&(weight<.99)):raise ValueError('Mixed neck skin without torso palette')
    outvb=raw.tobytes();outib=kept.astype('<u2').tobytes()
   identity=(len(vb),len(ib),sub['topology'],fnv(vb),fnv(ib))
   replacement=(outvb,outib,neck_palette)
   if identity in identities and identities[identity]!=replacement:raise ValueError('Ambiguous native geometry identity')
   identities[identity]=replacement
   records.append(struct.pack('<IIIQQIII',*identity,len(outvb),len(outib),neck_palette)+outvb+outib)
   audit.append(dict(mesh=file.name,material=name,before=len(sub['triangles']),after=len(outib)//6,caps=loops,plane=plane))
 output.parent.mkdir(parents=True,exist_ok=True);output.write_bytes(b'BLVCAP03'+struct.pack('<IQ',len(records),signature)+b''.join(records))
 output.with_suffix('.json').write_text(json.dumps(audit,indent=2));print('Generated',len(records),'records;',sum(a['caps'] for a in audit),'closed collars;',output.stat().st_size,'bytes')
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--input',type=Path,default=Path('artifacts/eddie-assets'));p.add_argument('--output',type=Path,default=Path('artifacts/eddie-rig/first-person.capcache'));a=p.parse_args();build(a.input,a.output)
