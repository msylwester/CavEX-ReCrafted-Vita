"""Build vita/assets/gui/vita-controls.png from the icons in this folder.

Run from the repository root:  python3 -I vita/button-icons/build_sheet.py
Needs Pillow. The sheet has the 8x8 cell layout of gui/approved-controls.png,
with 64 px cells in place of 32 px, so a cell number that means "A" or "Home"
there shows the matching Vita button here. Cells 44-49 (blank key caps and
mouse buttons, for hand-edited bindings) come from that sheet.
"""
from PIL import Image

ICONS = {
    "Cross": (0, 10, 32), "Circle": (1, 11, 33), "Square": (2, 12, 34),
    "Triangle": (3, 13, 35), "Start": (4, 5, 39), "Select": (6,),
    "Bumper_Left": (14, 22, 37), "Bumper_Right": (15, 23, 38),
    "Left_Stick": (17, 18, 40), "Right_Stick": (19, 41), "Dpad": (24,),
    "Dpad_Up": (25,), "Dpad_Down": (26,), "Dpad_Left": (27,),
    "Dpad_Right": (28,),
}
CELL = 64

sheet = Image.new("RGBA", (8 * CELL, 8 * CELL), (0, 0, 0, 0))


def put(cell, picture):
    sheet.paste(picture, (cell % 8 * CELL, cell // 8 * CELL))


for name, cells in ICONS.items():
    icon = Image.open(f"vita/button-icons/ButtonIcon-PSvita-{name}.png")
    # Premultiplied while scaling, so transparent pixels leave no dark edge.
    icon = icon.convert("RGBa").resize((CELL, CELL), Image.LANCZOS)
    for cell in cells:
        put(cell, icon.convert("RGBA"))
caps = Image.open("assets/gui/approved-controls.png").convert("RGBA")
for cell in range(44, 50):
    x, y = cell % 8 * 32, cell // 8 * 32
    put(cell, caps.crop((x, y, x + 32, y + 32)).resize((CELL, CELL),
                                                       Image.NEAREST))
sheet.save("vita/assets/gui/vita-controls.png")
