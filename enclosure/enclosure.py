"""Generate the open-sided TouchDeck desktop enclosure in millimetres.

Run with Python, numpy and manifold3d. The front glass rests on its side
margins. Vary the dimensions below to tune a printed fit sample.
"""
from pathlib import Path
import math
import struct
import numpy as np
from manifold3d import Manifold, CrossSection, Error

glass_width = 127.7
glass_height = 84.5
board_width = 120.76
angle = 30
wall = 2.8
side_clearance = 0.6
support_margin = 2.3
front_height = 17
output = Path(__file__).with_name("TouchDeck-30deg.stl")

def box(x, y, z, width, depth, height):
    return Manifold.cube((width, depth, height)).translate((x, y, z))

def side_section(x, width, start, end, top_start, top_end):
    section = CrossSection([[(start, 0), (end, 0), (end, top_end), (start, top_start)]])
    return section.extrude(width).transform(((0, 0, 1, x), (1, 0, 0, 0), (0, 1, 0, 0)))

outer_width = glass_width + 2 * (side_clearance + wall)
depth = glass_height * math.cos(math.radians(angle)) + 5
slope = math.tan(math.radians(angle))
def top(y):
    return front_height + y * slope

# A base, rear and front tie the two edge supports together. Open side
# windows leave room to approach the board's connectors from either side.
shell = box(0, 0, 0, outer_width, depth, wall)
shell += box(0, depth-wall, 0, outer_width, wall, top(depth-wall)-12)
shell += box(0, 0, 0, outer_width, wall, front_height-2)
for left in (True, False):
    width = wall + side_clearance + support_margin
    x = 0 if left else outer_width-width
    for a,b in ((0,12), (depth-11,depth)):
        shell += side_section(x,width,a,b,top(a),top(b))
        rim_x = 0 if left else outer_width-wall
        shell += side_section(rim_x,wall,a,b,top(a)+1.5,top(b)+1.5)
    shell += box(x,0,0,width,3.5,front_height+3.2)
assert glass_width-2*support_margin > board_width
assert shell.status()==Error.NoError and len(shell.decompose())==1 and shell.volume()>0
mesh=shell.to_mesh()
points=mesh.vert_properties[:,:3]
with output.open("wb") as stream:
    stream.write(b"TouchDeck 30 degree open-sided enclosure".ljust(80,b" "))
    stream.write(struct.pack("<I",len(mesh.tri_verts)))
    for tri in mesh.tri_verts:
        a,b,c=points[tri]
        normal=np.cross(b-a,c-a)
        normal/=np.linalg.norm(normal)
        stream.write(struct.pack("<12fH",*normal,*a,*b,*c,0))
print(output.name, len(mesh.tri_verts), "triangles", round(shell.volume()), "cubic mm")
