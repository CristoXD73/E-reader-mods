"""The app's icon: the X4 Pro, to scale (a unit is a tenth of a millimetre), with something landing on it. Writes app/icon.png."""
import pathlib
from PIL import Image, ImageDraw
S = 2048; Z = 1.42; X, Y = (S - 690 * Z) / 2, (S - 1114 * Z) / 2; im = Image.new("RGB", (S, S), (233, 228, 218)); d = ImageDraw.Draw(im)
def box(x, y, w, h, r, c): d.rounded_rectangle((X + x * Z, Y + y * Z, X + (x + w) * Z, Y + (y + h) * Z), r * Z, c)
box(-8, 257, 30, 152, 4, (20, 20, 22)); box(668, 101, 30, 71, 4, (20, 20, 22)); box(668, 257, 30, 152, 4, (20, 20, 22))
box(0, 0, 690, 1114, 41, (10, 10, 11)); box(13, 7, 664, 1098, 33, (40, 41, 44)); box(63, 56, 563, 926, 10, (240, 239, 234)); box(304.5, 1004.5, 81, 81, 40.5, (62, 63, 69))
box(309, 230, 72, 400, 0, (0, 0, 0)); d.polygon([(X + x * Z, Y + y * Z) for x, y in ((165, 560), (525, 560), (345, 790))], (0, 0, 0))
im.resize((512, 512), Image.Resampling.LANCZOS).save(pathlib.Path(__file__).resolve().parent / "app" / "icon.png")
