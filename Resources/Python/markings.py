"""Automatic street paint. Metres, UE XY (+X east, +Y south), right-hand traffic."""
from dataclasses import dataclass
from itertools import combinations
from math import atan2, degrees
import numpy as np
import shapely as s
from shapely.ops import nearest_points

LANE = 3.70
SNAP = 2.25

def right(v):
    return np.array([-v[1], v[0]])

def unit(v):
    return v / np.linalg.norm(v)

@dataclass
class Approach:
    index: int
    line: s.LineString
    half: float
    station: float
    sign: int
    room: float

    def at(self, distance):
        t = self.station + self.sign * distance
        t = t % self.line.length if self.line.is_ring else max(0, min(t, self.line.length))
        return np.array(self.line.interpolate(t).coords[0])

    def frame(self, distance):
        # Local positive y points into the junction, x towards the driver's right.
        origin = self.at(distance)
        forward = unit(self.at(distance - 1.5) - self.at(distance + 1.5))
        return origin, right(forward), forward

def junctions(paths):
    """Cluster crossing events including split streets and snapped T endpoints."""
    nodes = []
    for (i,(a,_)),(j,(b,_)) in combinations(enumerate(paths),2):
        pts = [p for p in s.get_parts(a.intersection(b)) if not p.is_empty and p.geom_type=='Point']
        for l,other in ((a,b),(b,a)):
            if l.is_ring:
                continue
            for xy in (l.coords[0],l.coords[-1]):
                p = s.Point(xy)
                if p.distance(other) <= SNAP:
                    pts.append(nearest_points(p,other)[1])
        for p in pts:
            node = next((n for n in nodes if n[0].distance(p)<4),None)
            if node is None:
                node = (p,set())
                nodes.append(node)
            node[1].update((i,j))
    for point,ids in nodes:
        arms = []
        for i in sorted(ids):
            l,half = paths[i]
            t = l.project(point)
            for sign in (-1,1):
                room = l.length if l.is_ring else (t if sign<0 else l.length-t)
                if room < 5:
                    continue
                arm = Approach(i,l,half,t,sign,room)
                # Limit to own half of the block on short shared links.
                for other,links in nodes:
                    if other is point or i not in links:
                        continue
                    dt = (l.project(other)-t)*sign
                    if l.is_ring:
                        dt %= l.length
                    if dt>0:
                        arm.room = min(arm.room,dt*.5)
                arms.append(arm)
        if len(arms)>=3:
            yield point, arms

def project(shape,frame,shift=0):
    p,r,f = frame
    p = p+r*shift
    return s.affinity.affine_transform(shape,[*np.column_stack([r,f]).ravel(),*p])

def allowed(arm,arms):
    forward = arm.frame(6)[2]
    turns = set()
    for other in arms:
        if other is arm:
            continue
        out = -other.frame(6)[2]
        angle = degrees(atan2(out@right(forward),out@forward))
        if abs(angle)<40:
            turns.add('S')
        elif abs(angle)<159:
            turns.add('R' if angle>0 else 'L')
    return turns

def arrow(turns):
    """One joined stencil. Keep the shaft clear of the lane divider."""
    strokes = []
    if 'S' in turns:
        strokes += [s.box(-.105,-2.2,.105,1.24),
                    s.Polygon([(-.53,.85),(0,2.2),(.53,.85),(0,1.15)])]
    for code,sign in [('L',-1),('R',1)]:
        if code not in turns:
            continue
        y = -.15 if 'S' in turns else .98
        path = [(0,-2.2),(0,y-.52),(.05*sign,y-.27),(.19*sign,y-.09),(.4*sign,y),(.76*sign,y)]
        head = [(.52,y-.46),(1.27,y),(.52,y+.46),(.69,y)]
        strokes += [s.LineString(path).buffer(.106,cap_style=2,join_style=1),
                    s.Polygon([(x*sign,t) for x,t in head])]
    return s.union_all(strokes)

def slow():
    # Custom block lettering for 慢. Coordinates in a 20 by 24 design grid.
    strokes = [[(1,10),(2,5)],[(4,1),(4,23)],[(5,5),(6,8)],
               [(8,1),(18,1),(18,7),(8,7),(8,1)],[(8,4),(18,4)],
               [(7,10),(19,10),(19,14),(7,14),(7,10)],[(11,10),(11,14)],[(15,10),(15,14)],
               [(7,17),(18,17),(15,20),(12,21.5),(7,23)],[(9,17),(13,20.5),(19,23)]]
    return s.union_all([s.LineString([((x-10)*.102,(12-y)*.151) for x,y in st]).buffer(.073,quad_segs=2,join_style=2) for st in strokes])

def crossing(arm,travel,road):
    # Wait until both edges have resumed after the curb returns. Test the actual
    # profile on a curve rather than using one angle for all arms.
    run = 4 if arm.half>6 else 3.5 if arm.half>4 else 3
    half = {8.7:7.4,5:3.7,2.8:2.15}[arm.half]
    for d in np.arange(5,min(55,arm.room-run/2-.5),.5):
        frame = arm.frame(d)
        o,r,f = frame
        if any(travel.contains(s.Point(o+r*i*(half+.18)+f*j)) for i in (-1,1) for j in (-run/2,0,run/2)):
            continue
        width = arm.half-.38
        zone = project(s.box(-width,-run/2,width,run/2),frame)
        if not road.covers(zone):
            continue
        count = round(2*width/.95)
        pitch = (2*width-.46)/(count-1)
        stripes = [project(s.box(x-.23,-run/2,x+.23,run/2),frame)
                   for x in np.arange(count)*pitch-(width-.23)]
        return d,run,frame,zone,stripes

def generate(paths,road,travel,airport):
    s.prepare(travel)
    s.prepare(road)
    details, border_gaps, gaps, records, skipped = [],[],[],[],[]
    occupied = [airport]
    text = slow()
    pending = []
    for point,arms in junctions(paths):
        for arm in arms:
            found = crossing(arm,travel,road)
            if not found:
                skipped.append([point.x,point.y,arm.index])
                continue
            d,run,frame,zone,stripes = found
            if any(zone.intersects(g) for g in occupied):
                skipped.append([point.x,point.y,arm.index])
                continue
            occupied.append(zone)
            details.extend(stripes)
            border_gaps.append(zone.buffer(1.05,join_style=2))
            pts = [arm.at(x) for x in np.linspace(0,d+run/2,12)]
            gaps.append(s.LineString(pts).buffer(arm.half+.2,cap_style=2))
            gaps.append(zone.buffer(.45,join_style=2))
            turns = allowed(arm,arms)
            record = dict(node=[point.x,point.y],degree=len(arms),road=arm.index,
                          center=frame[0].tolist(),forward=frame[2].tolist(),
                          half=arm.half,run=run,stripes=len(stripes),turns=sorted(turns),marks=[])
            records.append(record)
            pending.append((arm,arms,d+run/2,turns,record))
    # Never let a secondary stencil cover a crossing or an adjacent approach.
    for arm,arms,end,turns,row in pending:
        def place(label,shape,d,shift):
            if d+shape.bounds[3]+1>=arm.room:
                return
            g = project(shape,arm.frame(d),shift)
            if not travel.covers(g) or any(g.intersects(h) for h in occupied):
                return
            details.append(g)
            occupied.append(g)
            row['marks'].append(label)
        if arm.half<4:
            # Undivided single-lane street, avoid directional arrows.
            continue
        four = arm.half>6
        width = LANE*(2 if four else 1)
        place('stop',s.box(.16,-.17,width-.18,.17),end+1.55,0)
        if four:
            # Hold the two inbound lanes through the last 12 m. Follow the bend.
            if 'stop' in row['marks'] and arm.room > end+14:
                div = []
                for station in np.linspace(end, end+13.8, 24):
                    point,r,_ = arm.frame(station)
                    div.append(point+r*LANE)
                guide = s.LineString(div[4:]).buffer(.073,cap_style=2)
                if travel.covers(guide) and not any(guide.intersects(h) for h in occupied):
                    gaps.append(s.LineString(div).buffer(.32))
                    details.append(guide)
                    occupied.append(guide)
                    row['marks'].append('solid')
            for pos,side in [(.5,'L'),(1.5,'R')]:
                moves = turns.intersection({'S',side})
                if moves:
                    place('arrow_'+''.join(sorted(moves)),arrow(moves),end+8.0,LANE*pos)
        elif turns and len(turns)<3:
            place('arrow_'+''.join(sorted(turns)),arrow(turns),end+8,LANE*.5)
        if any(a.half>arm.half for a in arms):
            place('slow',text,end+17,LANE*.5)
        elif four and len(arms)==4:
            diamond = s.Polygon([(0,2.0),(.78,0),(0,-2.0),(-.78,0)])
            for pos in [.5,1.5]:
                place('diamond',diamond.exterior.buffer(.085,join_style=2),end+18,LANE*pos)
    return details,s.union_all(border_gaps),s.union_all(gaps),records,skipped

def conform(shapes, street_vertices):
    """Clip stencil faces to individual road triangles and use their actual plane."""
    if not shapes:
        return []
    tri = np.asarray(street_vertices).reshape(-1,3,3)
    normals = np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
    valid = abs(normals[:,2])>1e-7
    tri, normals = tri[valid],normals[valid]
    tree = s.STRtree(s.polygons(tri[:,:,:2]))
    ids, faces = tree.query(shapes, predicate='intersects')
    pieces = s.intersection(tree.geometries[faces],np.asarray(shapes)[ids])
    def polygons(piece):
        if piece.geom_type=='Polygon':
            if piece.area>1e-6:
                yield piece
        elif hasattr(piece,'geoms'):
            for g in piece.geoms:
                yield from polygons(g)
    fragments, indexes = [],[]
    for piece,i in zip(pieces,faces):
        for poly in polygons(piece):
            fragments.append(poly)
            indexes.append(i)
    geoms, parent = s.get_parts(s.constrained_delaunay_triangles(fragments),return_index=True)
    xy = s.get_coordinates(geoms).reshape(-1,4,2)[:,:3]
    idx = np.asarray(indexes)[parent]
    origin = tri[idx,0]
    grad = normals[idx,:2]/normals[idx,2:]
    z = origin[:,None,2]+.025-((xy-origin[:,None,:2])*grad[:,None,:]).sum(axis=2)
    assert abs(sum(p.area for p in shapes)-sum(s.area(geoms))) < .03, 'Paint outside pavement or duplicate surfaces'
    return np.dstack([xy,z]).reshape(-1,3).round(5).tolist()
