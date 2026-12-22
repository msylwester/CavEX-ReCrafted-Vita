# PS Vita button icons

19 button pictures for the PS Vita by **Nicolae (Xelu) Berbece** (@xelubest, Those Awesome Guys),
from "Xelu's FREE Controller & Keyboard Prompts", https://thoseawesomeguys.com/prompts/ .
Licence: CC0 1.0 Universal (public domain), text in `assets/CC0-1.0.txt`.

The file names are those of the ConsoleMods wiki,
https://consolemods.org/wiki/Category:Button_Icons .
The wiki's bot check blocks scripted downloads, so the files were copied unchanged from a mirror
of the original pack, https://github.com/DJLink/Xelu_Free_Controller-Key_Prompts
(commit e71969d, folder `Others/PS Vita`). There they are called `Vita_*.png`, and the left
bumper is misspelt `Vita_Bumpter_Left.png`.

All are 100x100 RGBA PNGs, except `ButtonIcon-PSvita-Touch_Pad.png` (150x81).
`build_sheet.py` puts 15 of them into `vita/assets/gui/vita-controls.png`, which the Vita build
draws. Plus, Minus, Power and the touch pad are not used.
