"""Regression tests for the street-paint generator, independent of the editor."""
import unittest
import numpy as np
import shapely as s
from markings import generate, conform, right

def draw(paths):
    lines = [(s.LineString(p),w) for p,w in paths]
    road = s.union_all([l.buffer(w) for l,w in lines]).buffer(5.35).buffer(-5.35)
    travel = s.union_all([l.buffer({8.7:7.4,5:3.7,2.8:2.15}[w]) for l,w in lines])
    return generate(lines,road,travel.buffer(6.65).buffer(-6.65),s.Polygon())

class MarkingsTest(unittest.TestCase):
    def test_t_and_reverse_direction(self):
        for sign in (1,-1):
            trunk=[(-100,0),(100,0)][::sign]
            stem=[(0,-90),(0,-.05)][::sign]
            paint,_,cuts,rows,skipped=draw([(trunk,8.7),(stem,8.7)])
            self.assertFalse(skipped)
            self.assertEqual(len(rows),3)
            self.assertEqual(sum('stop' in r['marks'] for r in rows),3)
            r=next(r for r in rows if r['road']==1)
            self.assertEqual(r['turns'],['L','R'])
            self.assertEqual([m for m in r['marks'] if m.startswith('arrow')],['arrow_L','arrow_R'])
            self.assertTrue(all(cuts.contains(s.Point(r['center'])) for r in rows))
            self.assertTrue(s.is_valid(paint).all())

    def test_skew_crossing(self):
        a,b=(-100,0),(100,0)
        _,_,_,rows,skipped=draw([([a,b],8.7),([(-45,-100),(45,100)],5)])
        self.assertFalse(skipped)
        self.assertEqual(len(rows),4)
        for row in rows:
            axis=np.array([.45,1]) if row['road'] else np.array([1,0])
            self.assertAlmostEqual(float(right(np.asarray(row['forward']))@axis),0)
            self.assertEqual('slow' in row['marks'],row['road']==1)

    def test_split_widths_and_corner(self):
        trunk=[(-100,0),(100,0)]
        paths=[(trunk,5), ([(0,-100),(0,0)],2.8), ([(0,0),(0,100)],5)]
        _,_,_,rows,skipped=draw(paths)
        self.assertEqual((len(rows),len(skipped)),(4,0))
        self.assertFalse(draw([([(0,-80),(0,0)],5),([(0,0),(90,0)],5)])[3])
        self.assertFalse(draw([(trunk,5),([(-100,20),(100,20)],5)])[3])

    def test_curved_branch_uses_local_heading(self):
        coords = [(0,-70),(0,-30),(10,-10),(10,0)]
        _,_,_,rows,skipped=draw([([(-100,0),(100,0)],8.7),(coords,5)])
        self.assertFalse(skipped)
        arm=next(r for r in rows if r['road']==1)
        self.assertGreater(arm['forward'][0],.2)
        self.assertGreater(arm['forward'][1],.8)

    def test_short_street_and_slope(self):
        paths=[([(-80,0),(80,0)],5), ([(0,-80),(0,0)],5), ([(12,0),(12,80)],5)]
        paint,_,_,_,skip=draw(paths)
        self.assertTrue(skip)
        self.assertAlmostEqual(s.union_all(paint).area,sum(p.area for p in paint),places=4)
        tris=[[0,0,0],[10,0,1],[10,10,2],[10,10,2],[0,10,1],[0,0,0]]
        xyz=np.asarray(conform([s.box(1,1,6,7)],tris))
        np.testing.assert_allclose(xyz[:,2],.1*(xyz[:,0]+xyz[:,1])+.025)

if __name__=='__main__':
    unittest.main()
