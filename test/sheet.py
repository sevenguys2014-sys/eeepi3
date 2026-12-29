import sys, glob
from PIL import Image, ImageDraw
files=sys.argv[2:]; W,H=320,640; n=len(files); cols=min(5,n); rows=(n+cols-1)//cols
S=Image.new("RGB",(cols*(W+10),rows*(H+30)),(40,40,40)); d=ImageDraw.Draw(S)
for i,f in enumerate(files):
    x,y=(i%cols)*(W+10),(i//cols)*(H+30); S.paste(Image.open(f).convert("RGB").resize((W,H)),(x,y+24)); d.text((x+5,y+6),f.split('/')[-1],fill=(255,255,255))
S.save(sys.argv[1])
