import sys
import unittest
from collections import Counter
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
from build_first_person_geometry import clip_skin


def tube():
    ring = [(np.cos(a), np.sin(a)) for a in np.arange(8) * np.pi / 4]
    positions = np.array([[x, y, z] for y in (0., 1.) for x, z in ring] +
                         [[5., 2., 0.], [6., 2., 0.], [5., 2., 1.]], dtype=float)
    triangles = []
    for i in range(8):
        j = (i + 1) % 8
        triangles += [[i, i + 8, j + 8], [i, j + 8, j]]
    triangles += [[16, 17, 18]]  # A disconnected hand must remain unchanged.
    joints = np.zeros((len(positions), 4), dtype=int)
    joints[8, 0] = 1  # One neck influence reaches the whole connected collar.
    weights = np.zeros((len(positions), 4)); weights[:, 0] = 1.
    normals = np.tile([0., 1., 0.], (len(positions), 1))
    uv = np.zeros((len(positions), 2))
    raw = np.zeros((len(positions), 48), dtype=np.uint8)
    raw[:, :4] = joints; raw[:, 4] = 255
    raw[:, 8:14] = positions.astype('<f2').view(np.uint8).reshape(-1, 6)
    raw[:, 24:30] = normals.astype('<f2').view(np.uint8).reshape(-1, 6)
    return dict(palette=[0, 1], raw_vertices=raw.tobytes(), joints=joints,
                weights=weights, p=positions, n=normals, uv=uv,
                triangles=np.array(triangles, dtype=int))


class CollarGeometryTests(unittest.TestCase):
    def test_articulated_closure_keeps_wall_weights_at_every_rim_vertex(self):
        source=tube()
        vb,ib,_=clip_skin(source,[False,True],0,.5,1.,rounded=True,neck=1)
        raw=np.frombuffer(vb,np.uint8).reshape(-1,48)
        p=np.frombuffer(raw[:,8:14].copy(),'<f2').reshape(-1,3).astype(float)
        t=np.frombuffer(ib,'<u2').reshape(-1,3)
        wall=t[np.any(p[t,1]<.5,axis=1)]
        cap=t[np.all(p[t,1]>=.5,axis=1)&~np.any(np.isin(t,[16,17,18]),axis=1)]
        rim_wall=np.unique(wall[p[wall,1]==.5]);rim_cap=np.unique(cap[p[cap,1]==.5])
        for index in rim_cap:
            matches=[j for j in rim_wall if np.array_equal(p[index],p[j])]
            self.assertTrue(matches)
            def influences(i):
                weights=np.zeros(2)
                for joint,w in zip(raw[i,:4],raw[i,4:8]):weights[joint]+=w/255
                return weights
            self.assertTrue(any(np.array_equal(influences(index),influences(j)) for j in matches))
        top=np.argmax(p[:,1]*(np.arange(len(p))>=len(source['p'])))
        self.assertEqual(raw[top,0],1)
        self.assertEqual(raw[top,4],255)

    def test_connected_collar_closed_without_changing_hand(self):
        source = tube()
        vb, ib, loops = clip_skin(source, [False, True], 0, .5, 1.)
        self.assertEqual(loops, 1)
        raw = np.frombuffer(vb, np.uint8).reshape(-1, 48)
        positions = np.frombuffer(raw[:, 8:14].copy(), '<f2').reshape(-1, 3)
        triangles = np.frombuffer(ib, '<u2').reshape(-1, 3)
        self.assertTrue(any(np.array_equal(t, [16, 17, 18]) for t in triangles))
        self.assertEqual(vb[16*48:19*48], source['raw_vertices'][16*48:19*48])
        collar = triangles[~np.any(np.isin(triangles, [16, 17, 18]), axis=1)]
        self.assertLessEqual(float(positions[collar, 1].max()), .5)
        self.assertTrue(np.all(raw[np.unique(collar), :4] == 0))
        edges = Counter()
        for tri in collar:
            points = [tuple(float(v) for v in positions[i]) for i in tri]
            for a, b in zip(points, points[1:] + points[:1]):
                edges[tuple(sorted((a, b)))] += 1
        top_edges = {edge: count for edge, count in edges.items()
                     if edge[0][1] == .5 and edge[1][1] == .5}
        self.assertTrue(top_edges)
        self.assertTrue(all(count == 2 for count in top_edges.values()))
        caps = positions[collar[np.all(positions[collar, 1] == .5, axis=1)]]
        self.assertTrue(np.all(np.cross(caps[:, 1]-caps[:, 0], caps[:, 2]-caps[:, 0])[:, 1] > 0))

    def test_tiny_cut_cannot_masquerade_as_neck(self):
        source = tube(); source['p'][:, [0, 2]] *= .01
        with self.assertRaisesRegex(ValueError, 'seam rather than the neck'):
            clip_skin(source, [False, True], 0, .5, .015)

    def test_concave_neck_cannot_fold_its_closure(self):
        source=tube()
        outline=np.array([(0,0),(4,0),(4,1),(1,1),(1,4),(0,4),(-.1,3),(-.1,1)])
        for level in (0,8):source['p'][level:level+8,[0,2]]=outline
        for rounded in (False,True):
            vb,ib,_=clip_skin(source,[False,True],0,.5,1.,rounded=rounded)
            raw=np.frombuffer(vb,np.uint8).reshape(-1,48)
            p=np.frombuffer(raw[:,8:14].copy(),'<f2').reshape(-1,3).astype(float)
            t=np.frombuffer(ib,'<u2').reshape(-1,3)
            caps=t[np.all(p[t,1]>=.5,axis=1)&~np.any(np.isin(t,[16,17,18]),axis=1)]
            normal=np.cross(p[caps[:,1]]-p[caps[:,0]],p[caps[:,2]]-p[caps[:,0]])
            self.assertTrue(np.all(normal[:,1]>0))

    def test_rounded_closure_is_watertight_and_preserves_collar(self):
        source=tube();vb,ib,loops=clip_skin(source,[False,True],0,.5,1.,rounded=True)
        raw=np.frombuffer(vb,np.uint8).reshape(-1,48)
        p=np.frombuffer(raw[:,8:14].copy(),'<f2').reshape(-1,3).astype(float)
        n=np.frombuffer(raw[:,24:30].copy(),'<f2').reshape(-1,3).astype(float)
        t=np.frombuffer(ib,'<u2').reshape(-1,3)
        collar=t[~np.any(np.isin(t,[16,17,18]),axis=1)]
        self.assertEqual(loops,1)
        self.assertGreater(p[collar,1].max(),.5)
        self.assertLessEqual(p[collar,1].max(),.536)
        edges=Counter()
        for tri in collar:
            points=[tuple(x) for x in p[tri]]
            self.assertGreater(np.linalg.norm(np.cross(p[tri[1]]-p[tri[0]],p[tri[2]]-p[tri[0]])),1e-8)
            for a,b in zip(points,points[1:]+points[:1]):edges[tuple(sorted((a,b)))]+=1
        self.assertTrue(all(count==2 for edge,count in edges.items() if edge[0][1]>=.5 and edge[1][1]>=.5))
        cap=collar[np.all(p[collar,1]>=.5,axis=1)].reshape(-1)
        self.assertTrue(np.allclose(np.linalg.norm(n[cap],axis=1),1,atol=.001))
        self.assertEqual(vb[16*48:19*48],source['raw_vertices'][16*48:19*48])

    def test_cap_does_not_interpolate_between_disconnected_atlas_charts(self):
        source=tube();source['uv'][:,0]=np.arange(len(source['uv']))*.05
        vb,ib,_=clip_skin(source,[False,True],0,.5,1.)
        raw=np.frombuffer(vb,np.uint8).reshape(-1,48)
        positions=np.frombuffer(raw[:,8:14].copy(),'<f2').reshape(-1,3)
        triangles=np.frombuffer(ib,'<u2').reshape(-1,3)
        caps=triangles[np.all(positions[triangles,1]==.5,axis=1)]
        uv=np.frombuffer(raw[:,16:20].copy(),'<f2').reshape(-1,2)
        self.assertEqual(len(np.unique(uv[caps.reshape(-1)],axis=0)),1)
        cap_indices=caps.reshape(-1)
        normals=np.frombuffer(raw[:,24:30].copy(),'<f2').reshape(-1,3).astype(float)
        tangents=np.frombuffer(raw[:,32:38].copy(),'<f2').reshape(-1,3).astype(float)
        self.assertTrue(np.allclose(np.sum(normals[cap_indices]*tangents[cap_indices],axis=1),0,atol=.001))
        self.assertTrue(np.allclose(np.linalg.norm(tangents[cap_indices],axis=1),1,atol=.001))

    def test_absent_intersection_rejected(self):
        with self.assertRaisesRegex(ValueError, 'No neck intersection'):
            clip_skin(tube(), [False, True], 0, 3.)

    def test_clipped_wall_preserves_linear_material_gradient(self):
        source=tube();raw=np.frombuffer(source['raw_vertices'],np.uint8).reshape(-1,48).copy()
        raw[:8,44:47]=20;raw[8:16,44:47]=220
        raw[:8,20:24]=np.asarray([0.,.2],dtype='<f2').view(np.uint8)
        raw[8:16,20:24]=np.asarray([1.,.8],dtype='<f2').view(np.uint8)
        source['raw_vertices']=raw.tobytes()
        vb,ib,_=clip_skin(source,[False,True],0,.5,1.)
        out=np.frombuffer(vb,np.uint8).reshape(-1,48)
        positions=np.frombuffer(out[:,8:14].copy(),'<f2').reshape(-1,3)
        triangles=np.frombuffer(ib,'<u2').reshape(-1,3)
        wall=triangles[np.any(positions[triangles,1]<.5,axis=1)]
        cuts=np.unique(wall[positions[wall,1]==.5])
        self.assertTrue(len(cuts))
        self.assertTrue(np.all(out[cuts,44:47]==120))
        uv2=np.frombuffer(out[:,20:24].copy(),'<f2').reshape(-1,2)
        self.assertTrue(np.allclose(uv2[cuts],[.5,.5],atol=.001))

    def test_new_cap_clears_baked_occlusion_preserving_tangent_handedness(self):
        for alpha, expected in ((178,255),(60,0)):
            source=tube();raw=bytearray(source['raw_vertices'])
            for i in range(len(raw)//48):raw[i*48+43]=alpha
            source['raw_vertices']=bytes(raw)
            vb,ib,_=clip_skin(source,[False,True],0,.5,1.)
            vertices=np.frombuffer(vb,np.uint8).reshape(-1,48)
            positions=np.frombuffer(vertices[:,8:14].copy(),'<f2').reshape(-1,3)
            normals=np.frombuffer(vertices[:,24:30].copy(),'<f2').reshape(-1,3)
            triangles=np.frombuffer(ib,'<u2').reshape(-1,3)
            cap=triangles[np.all(positions[triangles,1]==.5,axis=1)].reshape(-1)
            self.assertTrue(np.all(vertices[cap,43]==expected))
            self.assertTrue(np.all(vertices[cap,44:47]==255))
            self.assertEqual(vb[16*48:19*48],source['raw_vertices'][16*48:19*48])


if __name__ == '__main__':
    unittest.main()
