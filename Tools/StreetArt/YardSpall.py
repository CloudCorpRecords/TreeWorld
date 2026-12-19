"""Build the intermediate municipal wall from the intact wall's boxes and atlas."""
import json
import math
import random
from pathlib import Path


def build(intact):
    vertices, faces = intact
    # Keep all concrete piers, hazard plates and coping. Replace only the infill box.
    assert len(vertices) == 27*24 and len(faces) == 27*12
    core = vertices[18*24:19*24]
    assert [sorted(set(a)) for a in zip(*(v[:3] for v in core))] == [[-12, 12], [-241, 241], [-4, 220]]
    out = vertices[:18*24] + vertices[19*24:]
    triangles = faces[:18*12] + [[v-24 for v in t] for t in faces[19*12:]]
    rng = random.Random(985)

    def block(center, half, *, painted=False, angle=0., stone=False):
        start = len(out)
        for index, (x, y, z, *_) in enumerate(core):
            dx, dy, dz = [math.copysign(h, p) for p, h in zip((x, y, z-108), half)]
            X = center[0] + dx*math.cos(angle) - dy*math.sin(angle)
            Y = center[1] + dx*math.sin(angle) + dy*math.cos(angle)
            Z = center[2] + dz
            axis = index // 8
            if painted and axis == 0:
                u = 1024 - math.copysign(3.2, dx)*Y
                v = min(766, 768 - 3.2*Z)
            else:
                a, b = (axis+1) % 3, (axis+2) % 3
                u = (256 if stone else 1792) + max(-235, min(235, 3.2*(dx, dy, dz)[a]))
                v = 893 + max(-115, min(115, 3.2*(dx, dy, dz)[b]))
            out.append([round(p, 6) for p in (X, Y, Z, u/2048, v/1024, 0, 0)])
        triangles.extend([[start+i for i in t] for t in faces[:12]])

    # A continuous inner wythe keeps the solid silhouette until the actual breach.
    block((0, 0, 108), (4, 241, 112), stone=True)
    for side in (-1, 1):
        block((8*side, 0, 18), (4, 241, 22), painted=True)
        block((8*side, 0, 200), (4, 241, 20), painted=True)
        for row in range(14):
            z = 45 + row*10
            width = math.sqrt(1-((z-110)/71)**2)*rng.uniform(46, 74)
            stagger = (row % 2)*12.5
            left = 25*round((-width-stagger)/25)+stagger
            right = 25*round((width-stagger)/25)+stagger
            for a,b in [(-241,left),(right,241)]:
                block((side*8,(a+b)/2,z),(4,(b-a)/2,5),painted=True)
            for i in range(round((right-left)/25)):
                y = left + 12.5 + 25*i
                if abs(y) < width*.6 and rng.random() < .45:
                    continue
                depth = rng.uniform(1.2, 6.5)
                block((side*(4+depth/2), y, z), (depth/2,12.15,4.68), stone=rng.random()<.18)
        for i in range(32):
            h = rng.uniform(1.4, 4.5)
            block((side*rng.uniform(23,56),rng.uniform(-80,80),h*.5),
                  (h,1.55*h,h*.7),angle=rng.random()*math.pi,stone=i%4==0)
    assert all(0 <= p[3] <= 1 and 0 <= p[4] <= 1 for p in out)
    assert len(triangles) < 4000 and max(max(t) for t in triangles) < len(out)
    return [out, triangles]


if __name__ == '__main__':
    review = Path(__file__).resolve().parents[2]/'Saved/AIReview'
    mesh = build(json.loads((review/'yard-Solid.json').read_text()))
    (review/'yard-Spall.json').write_text(json.dumps(mesh))
    print(len(mesh[1]), 'triangles')
