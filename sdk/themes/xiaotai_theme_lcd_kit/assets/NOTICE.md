# Expressions

The expressions are drawn by code of this project (`src/lcd_face*.c`, MIT).
No pictures, fonts or other files go with them.

Their general look follows the earlier procedural expressions of the XiaoTai
project, which the project owner confirmed for internal use and public
distribution with the XiaoTai SDK and firmware (poses, colors and motion
tracks; not unrelated images, fonts, or marks). The files of that earlier
model, Git commit `3140fcfea002e3481809646bcf43d83b46b37898` of the XiaoTai
development repository, SHA-256
`f97dfc6218f2cb5a337c9386e507ec62d69fe8cbee0b85ea106b4ff2bc1eb829`, are not
part of this tree.

# Phone key

`source/phone_key.png` (200 x 200, SHA-256
`6c0bc141933f0dadb442b905dcd30bf4acc174ac99fbbb53a94f1e44f34b8706`) is the phone
shortcut picture of the earlier XiaoTai firmware: a green disc with the handset
cut out. The project owner confirmed it, like the expressions, for public
distribution with the XiaoTai SDK and firmware. `lcd_phone_key.c` holds it reduced
to 64 and 128 px (`scripts/generate_lcd_phone_key.py`).
