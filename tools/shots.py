"""Show each mood on the board and save what the board drew to docs/moods.png.
Stop the Mac side first: launchctl remove wanderbit

  uv run --with pyserial --with pillow --with pyobjc-framework-Cocoa --no-project python tools/shots.py
"""
import io,re,sys,time,pathlib; S=pathlib.Path(__file__).parents[1]; sys.path.insert(0,str(S/"mac"))
import status as s
from PIL import Image
pal=[int(x,16) for x in re.findall(r"0x([0-9A-F]{6})",(S/"firmware/src/mascot.h").read_text())[:16]]
flat=[v for c in pal for v in (c>>16,c>>8&255,c&255)]
port=s.connect(); port.timeout=2
def shot():
    port.write(b"SHOT\n")
    for _ in range(20):
        l=port.readline()
        if l.startswith(b"SHOT "): break
    raw=port.read(int(l.split()[1])); px=bytes(v for b in raw for v in (b>>4,b&15))
    im=Image.frombytes("P",(320,140),px); im.putpalette(flat); return im.convert("RGB")
items=[("running","Operation Paper Boat: demo",60,"a","running",None),("ask","Operation Tall Ladder: demo",60,"b","completed","t"),("seen","Operation Slow River: demo",9999,"c","completed","t")]
moods=["idle","work","ask","wait","done","fail","sleep"]; sheet=Image.new("RGB",(4*330,2*250),"#888")
for n,m in enumerate(moods):
    srv=("red","ล่ม: inlay") if m=="fail" else ("green","server ปกติ")
    it=[] if m=="idle" else [i for i in items if m!="sleep" or i[0]!="running"]
    h,f=s.draw_head(it,srv),s.draw_foot(*s.speech(m,it,srv,"Operation Tall Ladder: demo"),False)
    r=[s.say(port,s.image(0,h)),s.say(port,s.image(178,f)),s.say(port,f"MOOD {m}\n".encode())]
    time.sleep(1.6); im=Image.new("RGB",(320,240)); im.paste(Image.open(io.BytesIO(h)),(0,0)); im.paste(shot(),(0,38)); im.paste(Image.open(io.BytesIO(f)),(0,178))
    sheet.paste(im,(n%4*330+5,n//4*250+5)); print(m,r,len(h),len(f))
sheet.paste(Image.open(io.BytesIO(s.draw_list(items,("green","server ปกติ")))).convert("RGB"),(995,255)); sheet.save(S/"docs/moods.png")
