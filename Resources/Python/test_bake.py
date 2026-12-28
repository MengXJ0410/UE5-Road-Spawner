import unittest
import numpy as np
import shapely as s
from bake import bake, output, read_paths
from pathlib import Path
from tempfile import TemporaryDirectory


class NetworkTests(unittest.TestCase):
    def test_closed_and_disconnected(self):
        theta = np.linspace(0, 2*np.pi, 150)
        circle = np.round(np.c_[40*np.cos(theta),40*np.sin(theta)],4)
        paths = [(s.LineString(circle),8.7),(s.LineString([(90,0),(90,50)]),2.8)]
        data = bake(paths,np.c_[circle,np.zeros(len(circle))])
        for key, values in data.items():
            triangles = output(values)
            self.assertGreater(len(triangles),0,key)
            self.assertTrue(np.isfinite(triangles).all())

    def test_single_lane_grade(self):
        p = np.c_[np.arange(60),np.zeros(60),np.arange(60)*.05]
        data = bake([(s.LineString(p[:,:2]),2.8)],p)
        self.assertFalse(data['Yellow'].size)
        self.assertGreater(np.ptp(data['Asphalt'][:,2]),2.9)

    def test_reject_self_intersection(self):
        with TemporaryDirectory() as directory:
            path = Path(directory)/'paths.csv'
            path.write_text('2\n0,0,0\n10,10,0\n10,0,0\n0,10,0\n')
            with self.assertRaises(ValueError):
                read_paths(path)
