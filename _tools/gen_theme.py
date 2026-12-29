import struct, json, os

APP = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\application.bin"
d = open(APP, "rb").read()
secs = [("text",0x1000,0x400,0xbc751),("rdata",0xbe000,0xbcc00,0xd50556),
        ("data",0xe0f000,0xe0d200,0x4bb820)]
def va2off(v):
    v &= 0xffffffff
    for n, va, ro, vsz in secs:
        if va <= v < va + vsz: return ro + (v - va)
    return None
def f32(va):
    return struct.unpack_from("<f", d, va2off(va))[0]

names = {
 0xe1c480: "kWindowWidth",       # 735.0
 0xe1c484: "kWindowHeight",      # 700.0
 0xe1c488: "kAnimSpeedRaw",      # = ctx+0x1c * 12.0, set each frame
 0xe1c48c: "kFooterHeight",      # 1.0 * anim
 0xe1c490: "kColBg",             # 0.0549,0.0549,0.06275,0.7843  window bg
 0xe1c4a0: "kColAccent",         # 0.902,0.5137,0.3529,1.0      accent orange
 0xe1c4b0: "kColPanel",          # 0.1059,0.1059,0.1255,0.7843  child bg
 0xe1c4c0: "kColText",           # 0.7255... (gray text)
 0xe1c4d0: "kColTextBright",     # 0.9216,0.9216,0.9412,1.0
 0xe1c4e0: "kColTextDim",        # 0.6275,0.6275,0.6667,1.0
 0xe1c4f0: "kColWhite",          # 1,1,1,1
 0xe1c500: "kColTextMuted",      # 0.7059,0.7059,0.7255,1.0
 0xe1c510: "kColDisabled",       # 0.549,0.549,0.5882,1.0
}
out = []
for va, nm in names.items():
    if nm in ("kAnimSpeedRaw", "kFooterHeight", "kWindowWidth", "kWindowHeight"): continue
    r, g, b, a = (f32(va+i*4) for i in range(4))
    out.append((nm, r, g, b, a))
    print(f"{nm:18} {r:.4f} {g:.4f} {b:.4f} {a:.4f}  -> #{int(r*255):02X}{int(g*255):02X}{int(b*255):02X}")

print("\nwindow", f32(0xe1c480), "x", f32(0xe1c484))
json.dump([{"name":n,"rgba":[r,g,b,a]} for n,r,g,b,a in out],
          open(r"C:\Users\azr\Downloads\SkinChangerSource\_tools\colors.json","w"), indent=1)

lines = []
lines.append("// language: C++, file: theme.h")
lines.append("// Colors read verbatim from application.bin .data @0x140e1c490..0x140e1c520")
lines.append("#pragma once")
lines.append('#include "imgui.h"')
lines.append("")
lines.append("namespace theme {")
lines.append("")
lines.append("inline constexpr float kWindowW = 735.0f;")
lines.append("inline constexpr float kWindowH = 700.0f;")
lines.append("inline constexpr float kTabW    = 95.0f;   // DAT_140e1c480 - 95.0f used as tab strip offset")
lines.append("inline constexpr float kAnimLerp = 12.0f;   // _DAT_140e1c488 = dt * 12.0f")
lines.append("")
for n, r, g, b, a in out:
    lines.append("inline const ImVec4 %s(%.4ff, %.4ff, %.4ff, %.4ff);  // #%02X%02X%02X" % (n, r, g, b, a, int(r*255), int(g*255), int(b*255)))
lines.append("")
lines.append("// Style pushed before the tab bar: ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {16,16});")
lines.append("// and PushStyleVar(ImGuiStyleVar_ItemSpacing, {16,9}); (FUN_140052230(0xE)/(0x2))")
lines.append("inline constexpr ImVec2 kTabFramePadding = ImVec2(16.0f, 16.0f);")
lines.append("inline constexpr ImVec2 kTabItemSpacing  = ImVec2(16.0f,  9.0f);")
lines.append("inline constexpr ImVec2 kFooterPadding   = ImVec2(10.0f,  5.0f);")
lines.append("")
lines.append("} // namespace theme")
open(r"C:\Users\azr\Downloads\SkinChangerSource\SkinChangerRebuild\src\theme.h", "w").write("\n".join(lines))
print("\nwrote theme.h")
