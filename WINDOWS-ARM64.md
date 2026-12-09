# Windows ARM64 build notes

## Build (native, no WSL)
```powershell
.\build-pc.ps1                  # ntsc-final -> build-pc\
.\build-pc.ps1 pal-final
```
Needs MSYS2 CLANGARM64 (`clangarm64` toolchain; see `docs/building.md`).

## Prebuilt binaries from the WSL cross-build
See `dist\` (ge007.*.aarch64.exe + SDL2/zlib DLLs). Rebuild after the
Library/Archives texture fixes below — the shipped `dist\` exes predate them.

## Texture fix (Archives / Library)
`Video.WrapFix = 1` is now the **default** (N64 wrap period on non-power-of-two
room textures). That is the stretched/smeared ceiling fix for Archives and
Library (and Depot).

If an old `ge007.ini` still has `Video.WrapFix = 0`, change it to `1` (or
delete the line and restart). You can also launch with `GE_WRAPFIX=1`.

## XBLA HD assets
Copy or junction your licensed Xbox CAFF dump under `added-content\Bean\`
(see `added-content\WHAT GOES HERE.txt`). In ge007.ini (next to the exe / working dir):
```
Mod.XblaHd = 1
Mod.XblaChars = 1
Mod.XblaGuns = 1
Video.TexturePack = xbla
```
Optional: `Mod.XblaDump = <path-to-your-licensed-Bean-dump>`

Bad Archives/Library texpack mappings were demoted from the live importer
(tex 1478 bridge-only; tex 1671 1×1→512×512).
