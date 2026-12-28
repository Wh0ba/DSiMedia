from PIL import Image, ImageDraw
from pathlib import Path
p=Path(__file__).resolve().parent
im=Image.new('RGB',(32,32),(8,23,36))
d=ImageDraw.Draw(im)
# Rounded dark navy tile with muted inset edge.
d.rounded_rectangle((1,1,30,30),radius=6,fill=(12,39,51),outline=(45,88,103))
# Photo motif: mint framed landscape and bright sun.
d.rounded_rectangle((5,9,24,25),radius=3,fill=(21,58,70),outline=(88,214,194),width=1)
d.ellipse((8,12,11,15),fill=(255,209,108))
d.polygon([(6,23),(12,17),(17,22),(20,19),(23,23),(23,24),(6,24)],fill=(29,112,127))
# foreground musical eighth note.
d.polygon([(19,8),(26,5),(26,9),(22,11),(22,22),(19,22)],fill=(88,241,201))
d.ellipse((14,19,21,25),fill=(88,241,201))
d.line((19,9,19,21),fill=(88,241,201),width=2)
im=im.quantize(colors=16,method=Image.Quantize.MEDIANCUT)
im.save(p/'icon.gif')
im.save(p/'icon.png')
