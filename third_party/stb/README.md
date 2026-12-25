# stb_image and stb_image_write

`stb_image.h` (2.34) and `stb_image_write.h` (1.19) from
<https://github.com/nothings/stb> at commit
`6b5799bae8a1fe3792691ef4b72ae26434c3e799`, unmodified. Licence: MIT or
public domain, at the end of each file (`third_party/licenses/stb.txt`).

| File | SHA-256 |
|---|---|
| `stb_image.h` | `dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020` |
| `stb_image_write.h` | `5d89edc8bffd848f3e138b2a1dbec67aadbed591894bde16ade7c83dc233af9b` |

The desktop app's icon converter (`src/gui/icon.cpp`) builds them, as
static copies of its own: it reads a picture with stb_image and writes the
icon with stb_image_write. borealis carries its own stb_image for nanovg.
