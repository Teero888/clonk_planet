# Fonts

`sserife.fon` is the MS Sans Serif bitmap font of the [Wine](https://www.winehq.org) project
(`fonts/sserife.fon` of a Wine installation, built from `fonts/sserife.sfd` in the Wine source),
licensed under the GNU Lesser General Public License 2.1 or later (`LGPL-2.1.txt`). The launcher
draws the text of the original dialog templates with it.

Modified: the 8 point strike (13 pixels high) has the glyphs `4 6 9 A B G K M N R V W g j k w y`
redrawn to match the original font as Windows XP draws it in the launcher's tree and options
(measured on screenshots of the original launcher; same advance widths as before). The rest of the font is
unchanged.

`tahoma.ttf` is the Tahoma of the Wine project (`fonts/tahoma.ttf` of a Wine installation, built
from `fonts/tahoma.sfd` in the Wine source; Copyright (c) 2004 Larry Snyder, based on Bitstream
Vera Sans), licensed under the GNU Lesser General Public License 2.1 or later (`LGPL-2.1.txt`).
Its embedded bitmaps are the glyphs Windows XP draws for Tahoma; the launcher's menus use the
11 pixel strike (Tahoma 8, the menu font of Windows XP).

Modified: subset to the characters of Windows code page 1252, keeping the embedded bitmaps:

    pyftsubset tahoma.ttf --unicodes="U+0020-007E,U+00A0-00FF,U+0152-0153,U+0160-0161,U+0178,U+017D-017E,U+0192,U+02C6,U+02DC,U+2013-2014,U+2018-201A,U+201C-201E,U+2020-2022,U+2026,U+2030,U+2039-203A,U+20AC,U+2122" \
        --drop-tables-=EBDT,EBLC --drop-tables+=GSUB,GPOS,GDEF,FFTM,BDF --hinting --name-IDs='*' --name-languages='*' --notdef-outline

Every glyph of the subset renders as in the full font from 8 to 20 pixels.
