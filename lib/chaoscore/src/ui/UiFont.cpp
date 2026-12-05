// ChaosWatch UI - built-in fonts (no external font data).
//  * 5x7 pixel font for small labels (run-length merged fillRects).
//  * 7/14-segment font with ghosted unlit segments for digit windows and
//    big names; can also be stroked as a skeleton for the vector themes.
#include <string.h>
#include "ui/UiCore.h"

namespace cw {
namespace ui {

static inline int R(float v) { return (int)lroundf(v); }

// ------------------------------------------------------------ 5x7 pixel font
// 7 rows x 5 columns per glyph, ASCII 32..95.
static const char* const kPix[64] = {
  /* ' ' */ "00000" "00000" "00000" "00000" "00000" "00000" "00000",
  /* '!' */ "00100" "00100" "00100" "00100" "00100" "00000" "00100",
  /* '"' */ "01010" "01010" "00000" "00000" "00000" "00000" "00000",
  /* '#' */ "01010" "01010" "11111" "01010" "11111" "01010" "01010",
  /* '$' */ "00100" "01111" "10100" "01110" "00101" "11110" "00100",
  /* '%' */ "11001" "11001" "00010" "00100" "01000" "10011" "10011",
  /* '&' */ "01100" "10010" "10100" "01000" "10101" "10010" "01101",
  /* ''' */ "00100" "00100" "00000" "00000" "00000" "00000" "00000",
  /* '(' */ "00010" "00100" "01000" "01000" "01000" "00100" "00010",
  /* ')' */ "01000" "00100" "00010" "00010" "00010" "00100" "01000",
  /* '*' */ "00000" "10101" "01110" "11111" "01110" "10101" "00000",
  /* '+' */ "00000" "00100" "00100" "11111" "00100" "00100" "00000",
  /* ',' */ "00000" "00000" "00000" "00000" "01100" "00100" "01000",
  /* '-' */ "00000" "00000" "00000" "11111" "00000" "00000" "00000",
  /* '.' */ "00000" "00000" "00000" "00000" "00000" "01100" "01100",
  /* '/' */ "00001" "00001" "00010" "00100" "01000" "10000" "10000",
  /* '0' */ "01110" "10001" "10011" "10101" "11001" "10001" "01110",
  /* '1' */ "00100" "01100" "00100" "00100" "00100" "00100" "01110",
  /* '2' */ "01110" "10001" "00001" "00010" "00100" "01000" "11111",
  /* '3' */ "11110" "00001" "00001" "01110" "00001" "00001" "11110",
  /* '4' */ "00010" "00110" "01010" "10010" "11111" "00010" "00010",
  /* '5' */ "11111" "10000" "11110" "00001" "00001" "10001" "01110",
  /* '6' */ "00110" "01000" "10000" "11110" "10001" "10001" "01110",
  /* '7' */ "11111" "00001" "00010" "00100" "01000" "01000" "01000",
  /* '8' */ "01110" "10001" "10001" "01110" "10001" "10001" "01110",
  /* '9' */ "01110" "10001" "10001" "01111" "00001" "00010" "01100",
  /* ':' */ "00000" "01100" "01100" "00000" "01100" "01100" "00000",
  /* ';' */ "00000" "01100" "01100" "00000" "01100" "00100" "01000",
  /* '<' */ "00010" "00100" "01000" "10000" "01000" "00100" "00010",
  /* '=' */ "00000" "00000" "11111" "00000" "11111" "00000" "00000",
  /* '>' */ "01000" "00100" "00010" "00001" "00010" "00100" "01000",
  /* '?' */ "01110" "10001" "00001" "00010" "00100" "00000" "00100",
  /* '@' */ "01110" "10001" "10111" "10101" "10111" "10000" "01110",
  /* 'A' */ "01110" "10001" "10001" "11111" "10001" "10001" "10001",
  /* 'B' */ "11110" "10001" "10001" "11110" "10001" "10001" "11110",
  /* 'C' */ "01110" "10001" "10000" "10000" "10000" "10001" "01110",
  /* 'D' */ "11110" "10001" "10001" "10001" "10001" "10001" "11110",
  /* 'E' */ "11111" "10000" "10000" "11110" "10000" "10000" "11111",
  /* 'F' */ "11111" "10000" "10000" "11110" "10000" "10000" "10000",
  /* 'G' */ "01110" "10001" "10000" "10111" "10001" "10001" "01110",
  /* 'H' */ "10001" "10001" "10001" "11111" "10001" "10001" "10001",
  /* 'I' */ "01110" "00100" "00100" "00100" "00100" "00100" "01110",
  /* 'J' */ "00111" "00010" "00010" "00010" "00010" "10010" "01100",
  /* 'K' */ "10001" "10010" "10100" "11000" "10100" "10010" "10001",
  /* 'L' */ "10000" "10000" "10000" "10000" "10000" "10000" "11111",
  /* 'M' */ "10001" "11011" "10101" "10101" "10001" "10001" "10001",
  /* 'N' */ "10001" "11001" "10101" "10011" "10001" "10001" "10001",
  /* 'O' */ "01110" "10001" "10001" "10001" "10001" "10001" "01110",
  /* 'P' */ "11110" "10001" "10001" "11110" "10000" "10000" "10000",
  /* 'Q' */ "01110" "10001" "10001" "10001" "10101" "10010" "01101",
  /* 'R' */ "11110" "10001" "10001" "11110" "10100" "10010" "10001",
  /* 'S' */ "01111" "10000" "10000" "01110" "00001" "00001" "11110",
  /* 'T' */ "11111" "00100" "00100" "00100" "00100" "00100" "00100",
  /* 'U' */ "10001" "10001" "10001" "10001" "10001" "10001" "01110",
  /* 'V' */ "10001" "10001" "10001" "10001" "10001" "01010" "00100",
  /* 'W' */ "10001" "10001" "10001" "10101" "10101" "11011" "10001",
  /* 'X' */ "10001" "10001" "01010" "00100" "01010" "10001" "10001",
  /* 'Y' */ "10001" "10001" "01010" "00100" "00100" "00100" "00100",
  /* 'Z' */ "11111" "00001" "00010" "00100" "01000" "10000" "11111",
  /* '[' */ "01110" "01000" "01000" "01000" "01000" "01000" "01110",
  /* '\' */ "10000" "10000" "01000" "00100" "00010" "00001" "00001",
  /* ']' */ "01110" "00010" "00010" "00010" "00010" "00010" "01110",
  /* '^' */ "00100" "01010" "10001" "00000" "00000" "00000" "00000",
  /* '_' */ "00000" "00000" "00000" "00000" "00000" "00000" "11111",
};

static const char* pixGlyph(char ch) {
  if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
  if (ch < 32 || ch > 95) ch = '?';
  return kPix[ch - 32];
}

// Draw one glyph with an affine frame: origin = top-left of the 5x7 cell,
// (ux,uy) = one pixel step to the right, (vx,vy) = one pixel step down.
static void pixDraw(Gfx& g, char ch, float ox, float oy, float ux, float uy, float vx, float vy, Col c) {
  const char* p = pixGlyph(ch);
  bool axis = (uy == 0 && vx == 0) || (ux == 0 && vy == 0);
  for (int r = 0; r < 7; ++r) {
    int col = 0;
    while (col < 5) {
      if (p[r * 5 + col] != '1') { ++col; continue; }
      int c1 = col;
      while (c1 < 5 && p[r * 5 + c1] == '1') ++c1;
      float ax = ox + ux * col + vx * r, ay = oy + uy * col + vy * r;          // top-left
      float bx = ox + ux * c1 + vx * (r + 1), by = oy + uy * c1 + vy * (r + 1);  // bottom-right
      if (axis) {
        int x0 = R(fminf(ax, bx)), y0 = R(fminf(ay, by)), x1 = R(fmaxf(ax, bx)), y1 = R(fmaxf(ay, by));
        if (x1 <= x0) x1 = x0 + 1;
        if (y1 <= y0) y1 = y0 + 1;
        g.fillRect(x0, y0, x1 - x0, y1 - y0, c);
      } else {
        quad(g, {ax, ay}, {ox + ux * c1 + vx * r, oy + uy * c1 + vy * r}, {bx, by},
             {ox + ux * col + vx * (r + 1), oy + uy * col + vy * (r + 1)}, c);
      }
      col = c1;
    }
  }
}

float pixWidth(const char* s, float sc) {
  int n = (int)strlen(s);
  return n ? (n * 6 - 1) * sc : 0;
}

void pixText(Gfx& g, float x, float y, const char* s, float sc, Col c, int align) {
  SectionScope sec_(g, SEC_TEXT);
  float w = pixWidth(s, sc);
  if (align == 0) x -= w * 0.5f; else if (align > 0) x -= w;
  x = floorf(x + 0.5f); y = floorf(y + 0.5f);
  for (; *s; ++s, x += 6 * sc)
    if (*s != ' ') pixDraw(g, *s, x, y, sc, 0, 0, sc, c);
}

void pixTextV(Gfx& g, float x, float y, const char* s, float sc, Col c, int dir) {
  SectionScope sec_(g, SEC_TEXT);
  float w = pixWidth(s, sc);
  // dir +1: glyph-right = screen-down, glyph-down = screen-left
  float ux = 0, uy = (float)dir * sc, vx = (float)-dir * sc, vy = 0;
  float ox = floorf(x + 0.5f) + (float)dir * 3.5f * sc, oy = floorf(y + 0.5f) - (float)dir * w * 0.5f;
  for (; *s; ++s, oy += 6 * sc * dir)
    if (*s != ' ') pixDraw(g, *s, ox, oy, ux, uy, vx, vy, c);
}

void pixArc(Gfx& g, float r, float deg, const char* s, float sc, Col c, bool flip) {
  SectionScope sec_(g, SEC_TEXT);
  int n = (int)strlen(s);
  if (!n) return;
  float pitchDeg = 6.f * sc / (r * kD2R);  // angular advance per glyph
  float start = flip ? deg + pitchDeg * (n - 1) * 0.5f : deg - pitchDeg * (n - 1) * 0.5f;
  for (int i = 0; i < n; ++i) {
    if (s[i] == ' ') continue;
    float a = flip ? start - pitchDeg * i : start + pitchDeg * i;
    float ca = fcos(a), sa = fsin(a);
    float ux, uy, vx, vy;
    if (!flip) { ux = -sa; uy = ca; vx = -ca; vy = -sa; }   // tops outward, reads clockwise
    else       { ux = sa; uy = -ca; vx = ca; vy = sa; }      // tops inward, reads counter-clockwise
    float mx = CX + r * ca, my = CY + r * sa;                 // glyph centre
    float ox = mx - ux * 2.5f * sc - vx * 3.5f * sc, oy = my - uy * 2.5f * sc - vy * 3.5f * sc;
    pixDraw(g, s[i], ox, oy, ux * sc, uy * sc, vx * sc, vy * sc, c);
  }
}

// --------------------------------------------------------- 14-segment font
//      aaaaa          bit: a0 b1 c2 d3 e4 f5 g1=6 g2=7
//     f h i j b            h8 (diag UL) i9 (vert up) j10 (diag UR)
//      g1 g2               k11 (diag LL) l12 (vert low) m13 (diag LR)
//     e k l m c
//      ddddd
enum : uint16_t { SA = 1, SB = 2, SC = 4, SD = 8, SE = 16, SF = 32, SG1 = 64, SG2 = 128,
                  SH = 256, SI = 512, SJ = 1024, SK = 2048, SL = 4096, SM = 8192, SG = SG1 | SG2 };

static uint16_t segMask(char ch) {
  if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
  switch (ch) {
    case '0': return SA | SB | SC | SD | SE | SF;
    case '1': return SB | SC;
    case '2': return SA | SB | SG | SE | SD;
    case '3': return SA | SB | SC | SD | SG;
    case '4': return SF | SG | SB | SC;
    case '5': return SA | SF | SG | SC | SD;
    case '6': return SA | SF | SE | SD | SC | SG;
    case '7': return SA | SB | SC;
    case '8': return SA | SB | SC | SD | SE | SF | SG;
    case '9': return SA | SB | SC | SD | SF | SG;
    case 'A': return SA | SB | SC | SE | SF | SG;
    case 'B': return SA | SB | SC | SD | SI | SL | SG2;
    case 'C': return SA | SD | SE | SF;
    case 'D': return SA | SB | SC | SD | SI | SL;
    case 'E': return SA | SD | SE | SF | SG;
    case 'F': return SA | SE | SF | SG1;
    case 'G': return SA | SC | SD | SE | SF | SG2;
    case 'H': return SB | SC | SE | SF | SG;
    case 'I': return SA | SD | SI | SL;
    case 'J': return SB | SC | SD | SE;
    case 'K': return SE | SF | SG1 | SJ | SM;
    case 'L': return SD | SE | SF;
    case 'M': return SB | SC | SE | SF | SH | SJ;
    case 'N': return SB | SC | SE | SF | SH | SM;
    case 'O': return SA | SB | SC | SD | SE | SF;
    case 'P': return SA | SB | SE | SF | SG;
    case 'Q': return SA | SB | SC | SD | SE | SF | SM;
    case 'R': return SA | SB | SE | SF | SG | SM;
    case 'S': return SA | SC | SD | SF | SG;
    case 'T': return SA | SI | SL;
    case 'U': return SB | SC | SD | SE | SF;
    case 'V': return SE | SF | SK | SJ;
    case 'W': return SB | SC | SE | SF | SK | SM;
    case 'X': return SH | SJ | SK | SM;
    case 'Y': return SH | SJ | SL;
    case 'Z': return SA | SD | SJ | SK;
    case '-': return SG;
    case '+': return SG | SI | SL;
    case '/': return SJ | SK;
    case '\\': return SH | SM;
    case '*': return SG | SH | SI | SJ | SK | SL | SM;
    case '=': return SG | SD;
    case '_': return SD;
    case '<': return SJ | SM;
    case '>': return SH | SK;
    case '?': return SA | SB | SG2 | SL;
    case '(': return SA | SD | SE | SF;
    case ')': return SA | SB | SC | SD;
    case '\'': return SI;
    case '%': return SF | SC | SJ | SK;
    default: return 0;
  }
}

struct SegCell {
  Gfx& g; const SegFont& f; float x, y;
  float sx(float px, float py) const { return x + px + f.slant * (f.h * 0.5f - py); }
  // bar between two skeleton points with pointed tips
  void bar(float x0, float y0, float x1, float y1, Col c, float thMul = 1.f) const {
    float th = f.th * thMul;
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.5f) return;
    dx /= len; dy /= len;
    float sp = fmaxf(0.7f, th * 0.14f);  // gap between neighbouring segments
    if (f.lines) {
      float e = sp + th * 0.2f;
      wline(g, sx(x0 + dx * e, y0 + dy * e), y + y0 + dy * e, sx(x1 - dx * e, y1 - dy * e), y + y1 - dy * e, th, c);
      return;
    }
    bool horiz = fabsf(dy) < 0.01f, vert = fabsf(dx) < 0.01f;
    bool tips = th >= 4.5f;  // pointed tips only when they are visible
    float tip = (horiz || vert) ? (tips ? th * 0.5f : th * 0.12f) : 0;
    float a = sp + tip, b = len - sp - tip;
    if (b <= a) return;
    if (horiz) {
      float xa = sx(x0 + a, y0), xb = sx(x0 + b, y0), yy = y + y0;
      g.fillRect(R(xa), R(yy - th * 0.5f), R(xb) - R(xa) + 1, R(th), c);
      if (tips) {
        int yt = R(yy - th * 0.5f), yb = yt + R(th) - 1, ym = (yt + yb) / 2;
        g.fillTriangle(R(xa), yt, R(xa), yb, R(xa - tip), ym, c);
        g.fillTriangle(R(xb), yt, R(xb), yb, R(xb + tip), ym, c);
      }
    } else if (vert) {
      float ya = y + y0 + a, yb = y + y0 + b;
      float xa = sx(x0, y0 + a), xb = sx(x0, y0 + b);
      if (f.slant == 0) {
        g.fillRect(R(xa - th * 0.5f), R(ya), R(th), R(yb) - R(ya) + 1, c);
      } else {
        quad(g, {xa - th * 0.5f, ya}, {xa + th * 0.5f, ya}, {xb + th * 0.5f, yb}, {xb - th * 0.5f, yb}, c);
      }
      if (tips) {
        float xt = sx(x0, y0 + a - tip), xbt = sx(x0, y0 + b + tip);
        g.fillTriangle(R(xa - th * 0.5f), R(ya), R(xa + th * 0.5f), R(ya), R(xt), R(ya - tip), c);
        g.fillTriangle(R(xb - th * 0.5f), R(yb), R(xb + th * 0.5f), R(yb), R(xbt), R(yb + tip), c);
      }
    } else {
      float e0 = th * 1.15f, e1 = th * 0.95f;  // diagonals: flat ends, kept clear of the frame bars
      wline(g, sx(x0 + dx * e0, y0 + dy * e0), y + y0 + dy * e0, sx(x1 - dx * e1, y1 - dy * e1), y + y1 - dy * e1,
            fmaxf(1.6f, th * 0.7f), c);
    }
  }
  void seg(int bit, Col c) const {
    float h2 = f.th * 0.5f;
    float L = h2, Rr = f.w - h2, T = h2, M = f.h * 0.5f, B = f.h - h2, C = f.w * 0.5f;
    switch (bit) {
      case 0: bar(L, T, Rr, T, c); break;
      case 1: bar(Rr, T, Rr, M, c); break;
      case 2: bar(Rr, M, Rr, B, c); break;
      case 3: bar(L, B, Rr, B, c); break;
      case 4: bar(L, M, L, B, c); break;
      case 5: bar(L, T, L, M, c); break;
      case 6: if (f.seven) bar(L, M, Rr, M, c); else bar(L, M, C, M, c); break;
      case 7: if (!f.seven) bar(C, M, Rr, M, c); break;
      case 8: bar(L, T, C, M, c); break;
      case 9: bar(C, T, C, M, c, 0.9f); break;
      case 10: bar(Rr, T, C, M, c); break;
      case 11: bar(L, B, C, M, c); break;
      case 12: bar(C, M, C, B, c, 0.9f); break;
      case 13: bar(Rr, B, C, M, c); break;
    }
  }
};

static float segAdvance(const SegFont& f, char ch) {
  if (ch == '.') return 0;
  if (ch == ':') return f.w * 0.4f + f.gap;
  return f.w + f.gap;
}

float segWidth(const SegFont& f, const char* s) {
  float w = 0;
  for (; *s; ++s) w += segAdvance(f, *s);
  return w > 0 ? w - f.gap : 0;
}

void segText(Gfx& g, float x, float y, const char* s, const SegFont& f, int align) {
  SectionScope sec_(g, SEC_TEXT);
  float w = segWidth(f, s);
  if (align == 0) x -= w * 0.5f; else if (align > 0) x -= w;
  int nbits = f.seven ? 8 : 14;
  for (; *s; ++s) {
    char ch = *s;
    SegCell cell{g, f, x, y};
    if (ch == '.') {  // decimal point hangs in the gap after the previous cell
      float d = fmaxf(2.f, f.th);
      rectf(g, cell.sx(-f.gap * 0.5f - d * 0.5f, f.h - d), y + f.h - d, d, d, f.on);
      continue;
    }
    if (ch == ':') {
      float d = fmaxf(2.f, f.th);
      float cx = f.w * 0.2f - d * 0.5f;
      rectf(g, cell.sx(cx, f.h * 0.3f), y + f.h * 0.3f - d * 0.5f, d, d, f.on);
      rectf(g, cell.sx(cx, f.h * 0.7f), y + f.h * 0.7f - d * 0.5f, d, d, f.on);
      x += segAdvance(f, ch);
      continue;
    }
    if (ch == '#') {  // sharp sign: small lattice in the upper half of the cell
      if (f.showGhost) for (int b = 0; b < nbits; ++b) cell.seg(b, b >= 8 ? f.ghostIn : f.ghost);
      float lw = f.lines ? fminf(f.th, 2.f) : fmaxf(1.6f, f.th * 0.55f);
      float x0 = f.w * 0.22f, x1 = f.w * 0.78f, y0 = f.h * 0.12f, y1 = f.h * 0.62f;
      float xa = lerp(x0, x1, 0.3f), xb = lerp(x0, x1, 0.7f), ya = lerp(y0, y1, 0.33f), yb = lerp(y0, y1, 0.67f);
      wline(g, cell.sx(xa, y0), y + y0, cell.sx(xa, y1), y + y1, lw, f.on);
      wline(g, cell.sx(xb, y0), y + y0, cell.sx(xb, y1), y + y1, lw, f.on);
      wline(g, cell.sx(x0, ya), y + ya - 1, cell.sx(x1, ya), y + ya - 1, lw, f.on);
      wline(g, cell.sx(x0, yb), y + yb + 1, cell.sx(x1, yb), y + yb + 1, lw, f.on);
      x += segAdvance(f, ch);
      continue;
    }
    uint16_t mask = segMask(ch);
    if (f.seven && (mask & SG)) mask |= SG;
    // ghost only the segments that are NOT lit (no overdraw)
    if (f.showGhost)
      for (int b = 0; b < nbits; ++b)
        if (!(mask & (1u << b))) cell.seg(b, b >= 8 ? f.ghostIn : f.ghost);
    for (int b = 0; b < nbits; ++b)
      if (mask & (1u << b)) cell.seg(b, f.on);
    x += segAdvance(f, ch);
  }
}

}  // namespace ui
}  // namespace cw
