# The icon of Open It UP The PREX (chosen by the author): "PRX" on a cream blue, the "PR" in
# white blocks and the "X" in purple. The cream blue is also the launchers' "It UP".
# Own artwork. Run from assets/icons: python3 ../../tools/make_icon.py
import struct, io
from PIL import Image, ImageDraw
BLUE = (156, 192, 232)
WHITE = (255, 255, 255)
PURPLE = (118, 52, 178)
# Letters of 220 x 480 with a stroke of 80, 50 apart, from x = 120.
def p_blocks(x):
    return [(x,260,80,480),(x,260,220,80),(x+140,260,80,240),(x,420,220,80)]
P = p_blocks(120)
R = p_blocks(390) + [(390+110,500,90,120),(390+140,620,80,120)]
X0 = 660
X = [[(X0,260),(X0+90,260),(X0+220,740),(X0+130,740)],
     [(X0+130,260),(X0+220,260),(X0+90,740),(X0,740)]]
def hexc(c): return '#%02x%02x%02x' % c
def svg():
    rects = ''.join('<rect x="%d" y="%d" width="%d" height="%d" fill="%s"/>' % (x, y, w, h, hexc(WHITE)) for x,y,w,h in P + R)
    polys = ''.join('<polygon points="%s" fill="%s"/>' % (' '.join('%d,%d' % pt for pt in poly), hexc(PURPLE)) for poly in X)
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1000 1000">'
            '<rect width="1000" height="1000" rx="140" fill="%s"/>' % hexc(BLUE) + rects + polys + '</svg>')
def render(size):
    s = 4; big = size * s; k = big / 1000
    mask = Image.new('L', (big, big), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0,0,big-1,big-1), radius=int(140*k), fill=255)
    im = Image.new('RGBA', (big, big), (0,0,0,0)); im.paste(Image.new('RGBA', (big, big), BLUE + (255,)), (0,0), mask)
    d = ImageDraw.Draw(im)
    for x,y,w,h in P + R:
        d.rectangle((x*k, y*k, (x+w)*k-1, (y+h)*k-1), fill=WHITE)
    for poly in X:
        d.polygon([(px*k, py*k) for px,py in poly], fill=PURPLE)
    return im.resize((size,size), Image.LANCZOS)
def png(size):
    b = io.BytesIO(); render(size).save(b, 'PNG'); return b.getvalue()
open('icon.svg','w').write(svg())
render(1024).save('icon.png')
# .ico with PNGs inside, 6 sizes
sizes = [16,32,48,64,128,256]; data = [png(z) for z in sizes]
out = struct.pack('<HHH',0,1,len(sizes)); off = 6 + 16*len(sizes)
for z,b in zip(sizes,data):
    out += struct.pack('<BBBBHHII', z%256, z%256, 0, 0, 1, 32, len(b), off); off += len(b)
open('icon.ico','wb').write(out + b''.join(data))
# .icns with PNGs inside
ents = [(b'icp4',16),(b'icp5',32),(b'icp6',64),(b'ic07',128),(b'ic08',256),(b'ic09',512),(b'ic10',1024),
        (b'ic11',32),(b'ic12',64),(b'ic13',256),(b'ic14',512)]
body = b''.join(t + struct.pack('>I', 8+len(p)) + p for t,p in ((t,png(z)) for t,z in ents))
open('icon.icns','wb').write(b'icns' + struct.pack('>I', 8+len(body)) + body)
print(svg())
