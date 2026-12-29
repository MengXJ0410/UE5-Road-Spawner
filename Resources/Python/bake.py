"""Offline geometry worker. Input coordinates are metres relative to the first guide."""
import sys
from pathlib import Path
import numpy as np
from scipy.spatial import cKDTree
import shapely as s
from markings import generate, conform, LANE

WIDTH = {1: 2.8, 2: 5., 4: 8.7}


def read_paths(filename):
    rows = []
    for line in filename.read_text(encoding="utf8").splitlines():
        if ',' not in line:
            rows.append((WIDTH[int(line)], []))
        else:
            rows[-1][1].append([float(x) for x in line.split(',')])
    if not rows:
        raise ValueError("No paths")
    paths, samples = [], []
    for width, points in rows:
        xyz = np.asarray(points)
        if not np.isfinite(xyz).all() or xyz.shape[1] != 3:
            raise ValueError("Invalid path coordinates")
        path = s.LineString(xyz[:, :2])
        if path.length < 5 or not path.is_simple:
            raise ValueError("Split self-crossing paths. Each path needs 5 m of XY length.")
        paths.append((path, width))
        samples.extend(points)
    return paths, np.array(samples)


def faces(polys):
    triangles = s.get_parts(s.constrained_delaunay_triangles(polys))
    return s.get_coordinates(triangles).reshape(-1, 4, 2)[:, :3, :]


def grade(surface, samples, paths):
    """Smooth nearby spline heights at junctions. Only at-grade crossings."""
    # Sparse tile set avoids filling the entire bounding rectangle.
    centers = s.get_coordinates(s.segmentize([l for l,_ in paths], 4))
    cells = np.unique(np.floor(centers/8),axis=0)
    offsets = np.mgrid[-2:3,-2:3].reshape(2,-1).T
    x,y = (8*np.unique((cells[:,None,:]+offsets).reshape(-1,2),axis=0)).T
    tiles = s.box(x,y,x+8,y+8)
    s.prepare(surface)
    pieces = s.intersection(tiles[s.intersects(surface,tiles)],surface)
    xy = faces(s.segmentize(pieces,2)).reshape(-1,2)
    tree = cKDTree(samples[:,:2])

    def height(points):
        dist, idx = tree.query(points,k=min(10,len(samples)))
        weights = 1/(dist**2+4)
        return (samples[idx,2]*weights).sum(1)/weights.sum(1)

    return np.column_stack((xy,height(xy))),height


def shoulders(surface, height):
    result = []
    for poly in s.get_parts(s.orient_polygons(surface)):
        for contour in s.get_rings(poly):
            p = s.get_coordinates(s.segmentize(contour,2))[:-1]
            delta = np.roll(p,-1,axis=0)-p
            normal = delta[:,[1,0]]*[1,-1]/np.maximum(1e-9,np.linalg.norm(delta,axis=1)[:,None])
            axis = normal+np.roll(normal,1,axis=0)
            axis /= np.maximum(.6,(axis*normal).sum(1))[:,None]
            z = height(p)
            prev = np.c_[p,z]
            for run,drop in [(.14,.012),(.32,.054),(.55,.143),(2.35,.95)]:
                curr = np.c_[p+axis*run,z-drop]
                result.append(np.stack([prev,curr,np.roll(curr,-1,axis=0),
                                        prev,np.roll(curr,-1,axis=0),np.roll(prev,-1,axis=0)],1).reshape(-1,3))
                prev = curr
    return np.vstack(result)


def dashes(path, cuts):
    p = np.asarray(path.coords)
    distance = np.r_[0,np.linalg.norm(np.diff(p,axis=0),axis=1).cumsum()]
    stations = np.arange(.1,distance[-1]-.8,1.)[:,None]+[0,.75]
    xy = np.stack([np.interp(stations,distance,col) for col in p.T],2)
    bars = s.linestrings(xy)
    return s.buffer(bars[~s.intersects(cuts,bars)],.067,cap_style=2)


def bake(paths,samples,walks=None):
    road = s.union_all([l.buffer(b) for l,b in paths]).buffer(5.35).buffer(-5.35)
    travel = s.union_all([l.buffer(b-(.65 if b<4 else 1.3)) for l,b in paths]).buffer(6.65).buffer(-6.65)
    deck,height = grade(road,samples,paths)
    details,edges,gaps,entries,skipped = generate(paths,road,travel,s.Polygon())
    if walks is not None:
        for row in entries:
            f = np.array(row['forward'])
            normal = np.array([-f[1],f[0]])
            for sign in (-1,1):
                edge = np.array(row['center']) + sign*(row['half']+3)*normal
                walks.append([*edge,row['run']/2+4])
    white = [travel.boundary.buffer(.075).difference(edges)]
    yellow = []
    for i,(line,width) in enumerate(paths):
        if width<4:
            continue
        cuts = s.union_all([gaps]+[l.buffer(b+2) for j,(l,b) in enumerate(paths) if j!=i])
        s.prepare(cuts)
        if width<6:
            white.extend(dashes(line,cuts))
        else:
            yellow.append(line.buffer(.085,cap_style=2).difference(cuts))
            for offset in [-LANE,LANE]:
                white.extend(dashes(line.offset_curve(offset),cuts))
    def paint(polys):
        # Clip markings to actual deck triangles, including on sloped roads.
        features = s.get_parts(s.union_all(polys).intersection(road))
        return np.asarray(conform(features.tolist(),deck)).reshape(-1,3)
    print(f"{len(paths)} paths, {len(entries)} crossings, {len(skipped)} approaches without room")
    return dict(Asphalt=np.vstack([deck,shoulders(road,height)]),
                White=paint(white+details), Yellow=paint(yellow) if yellow else np.empty((0,3)))


def output(points):
    # Unreal front faces have clockwise winding from above.
    tri = np.asarray(points*100,dtype='<f4').reshape(-1,3,3)
    if not np.isfinite(tri).all():
        raise ValueError("Invalid vertex")
    cross = np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])[:,2]
    tri[cross>0] = tri[cross>0,::-1,:]
    return tri[abs(cross)>.01]


if __name__=='__main__':
    folder = Path(sys.argv[1])
    walks = []
    for key,vertices in bake(*read_paths(folder/'paths.csv'),walks=walks).items():
        output(vertices).tofile(folder/(key+'.bin'))
    (np.asarray(walks,dtype='<f4')*100).tofile(folder/'walks.bin')
