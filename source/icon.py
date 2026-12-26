from PIL import Image, ImageDraw
im=Image.new("RGBA",(1024,1024),(0,0,0,0)); d=ImageDraw.Draw(im)
d.ellipse((24,24,1000,1000),fill=(28,158,84,255))
for x in (290,510): d.polygon([(x,300),(x,724),(x+230,512)],fill="white")
d.rounded_rectangle((745,300,815,724),20,fill="white")
im.save("app.ico",sizes=[(s,s) for s in (16,24,32,48,64,256)])
