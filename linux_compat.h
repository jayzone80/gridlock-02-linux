#pragma once
// Linux compatibility layer for GRIDLOCK '02
// Replaces macOS OpenGL, CoreFoundation, CoreGraphics, and CoreText APIs with
// libepoxy (OpenGL 4.1 Core), Cairo, FreeType2, Fontconfig, and SDL2.

#ifndef __APPLE__

#include <SDL2/SDL.h>
#include <cairo/cairo-ft.h>
#include <cairo/cairo.h>
#include <epoxy/gl.h>
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_TRUETYPE_TABLES_H

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#ifndef MAP_ANON
#define MAP_ANON MAP_ANONYMOUS
#endif

// ---- Basic CoreGraphics / CoreFoundation types ------------------------------

using CGFloat = double;
using CFIndex = long;
using UniChar = uint16_t;
using CGGlyph = uint32_t;
using CFTypeRef = const void *;
using CFStringEncoding = uint32_t;

struct CGPoint {
  CGFloat x = 0, y = 0;
};
struct CGSize {
  CGFloat width = 0, height = 0;
};
struct CGRect {
  CGPoint origin;
  CGSize size;
};
struct CGAffineTransform {
  CGFloat a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;
};

static constexpr CGAffineTransform CGAffineTransformIdentity = {1, 0, 0, 1, 0, 0};

static inline CGRect CGRectMake(CGFloat x, CGFloat y, CGFloat w, CGFloat h) { return {{x, y}, {w, h}}; }
static inline CGSize CGSizeMake(CGFloat w, CGFloat h) { return {w, h}; }
static inline CGPoint CGPointMake(CGFloat x, CGFloat y) { return {x, y}; }

enum : uint32_t {
  kCFStringEncodingUTF8 = 0x08000100,
  kCGImageAlphaNone = 0,
  kCGImageAlphaPremultipliedLast = 1,
  kCGLineCapButt = 0,
  kCGLineCapRound = 1,
  kCGLineCapSquare = 2,
  kCGLineJoinMiter = 0,
  kCGLineJoinRound = 1,
  kCGLineJoinBevel = 2,
  kCGTextFill = 0,
  kCGTextStroke = 1,
  kCGTextFillStroke = 2,
  kCGBlendModeNormal = 0,
  kCGBlendModeClear = 16,
  kCTFontOrientationHorizontal = 1,
};

// Dummy dictionary callbacks and attribute keys matching CoreText usage
static const int kCFTypeDictionaryKeyCallBacks = 0;
static const int kCFTypeDictionaryValueCallBacks = 0;
static const int _kCFBooleanTrueVal = 1;
static const void *const kCFBooleanTrue = &_kCFBooleanTrueVal;
static const char *const kCTFontAttributeName = "CTFont";
static const char *const kCTForegroundColorFromContextAttributeName = "CTForegroundColorFromContext";

// ---- Reference-counted CF/CT base -------------------------------------------

struct CFBase {
  std::atomic<int> refs{1};
  virtual ~CFBase() = default;
};

static inline void CFRelease(CFTypeRef p) {
  if (!p) return;
  auto *b = const_cast<CFBase *>(static_cast<const CFBase *>(p));
  if (b->refs.fetch_sub(1, std::memory_order_acq_rel) == 1) delete b;
}

static inline void CFRetain(CFTypeRef p) {
  if (!p) return;
  auto *b = const_cast<CFBase *>(static_cast<const CFBase *>(p));
  b->refs.fetch_add(1, std::memory_order_relaxed);
}

struct CFStringImpl : CFBase {
  std::string str;
  explicit CFStringImpl(const char *s) : str(s ? s : "") {}
};
using CFStringRef = const CFStringImpl *;

static inline CFStringRef CFStringCreateWithCString(const void *, const char *cStr, CFStringEncoding) {
  return new CFStringImpl(cStr);
}

struct CFDictionaryImpl : CFBase {
  const void *font = nullptr;
  bool fgFromCtx = false;
};
using CFDictionaryRef = const CFDictionaryImpl *;

static inline CFDictionaryRef CFDictionaryCreate(const void *, const void **keys, const void **values, CFIndex numValues, const void *, const void *) {
  auto *d = new CFDictionaryImpl();
  for (CFIndex i = 0; i < numValues; i++) {
    if (keys[i] == kCTFontAttributeName) {
      d->font = values[i];
      CFRetain(d->font);
    } else if (keys[i] == kCTForegroundColorFromContextAttributeName) {
      d->fgFromCtx = (values[i] == kCFBooleanTrue);
    }
  }
  return d;
}

struct CFAttributedStringImpl : CFBase {
  std::string str;
  const void *font = nullptr;
  bool fgFromCtx = false;
  ~CFAttributedStringImpl() override {
    if (font) CFRelease(font);
  }
};
using CFAttributedStringRef = const CFAttributedStringImpl *;

static inline CFAttributedStringRef CFAttributedStringCreate(const void *, CFStringRef str, CFDictionaryRef attrs) {
  auto *a = new CFAttributedStringImpl();
  if (str) a->str = str->str;
  if (attrs) {
    a->font = attrs->font;
    if (a->font) CFRetain(a->font);
    a->fgFromCtx = attrs->fgFromCtx;
  }
  return a;
}

// ---- FreeType + Fontconfig font cache ---------------------------------------

struct CachedFace {
  FT_Face ftFace = nullptr;
  cairo_font_face_t *cairoFace = nullptr;
  double capRatio = 0.72;
  double sizeScale = 1.0;
};

struct FontSystem {
  std::mutex mtx;
  FT_Library ft = nullptr;
  bool fcReady = false;
  std::unordered_map<std::string, CachedFace *> byName;
  std::unordered_map<std::string, CachedFace *> byPath;

  void ensureInit() {
    if (!ft) FT_Init_FreeType(&ft);
    if (!fcReady) {
      FcInit();
      fcReady = true;
    }
  }

  static const char *mapMacFont(const std::string &name) {
    if (name == "HelveticaNeue-CondensedBlack") return "Open Sans Condensed ExtraBold";
    if (name == "HelveticaNeue-CondensedBold") return "Open Sans Condensed:weight=bold";
    if (name == "DINCondensed-Bold") return "Nimbus Sans Narrow:weight=bold";
    if (name == "Impact") return "Open Sans Condensed ExtraBold";
    if (name == "Helvetica-Bold") return "Nimbus Sans:weight=bold";
    if (name == "Futura-CondensedExtraBold") return "URW Gothic:weight=demibold";
    if (name == "Copperplate-Bold") return "P052:weight=bold";
    if (name == "Rockwell-Bold") return "C059:weight=bold";
    if (name == "BrushScriptMT") return "Z003:slant=italic";
    if (name == "MarkerFelt-Wide") return "FantasqueSansM Nerd Font:weight=bold";
    if (name == "Chalkduster") return "FantasqueSansM Nerd Font:weight=bold";
    if (name == "Menlo-Bold") return "Liberation Mono:weight=bold";
    return name.c_str();
  }

  CachedFace *resolveLocked(const std::string &name) {
    ensureInit();
    auto it = byName.find(name);
    if (it != byName.end()) return it->second;

    const char *patStr = mapMacFont(name);
    std::string filePath;
    int faceIdx = 0;

    FcPattern *pat = FcNameParse(reinterpret_cast<const FcChar8 *>(patStr));
    if (pat) {
      FcConfigSubstitute(nullptr, pat, FcMatchPattern);
      FcDefaultSubstitute(pat);
      FcResult res = FcResultNoMatch;
      FcPattern *match = FcFontMatch(nullptr, pat, &res);
      if (match) {
        FcChar8 *file = nullptr;
        if (FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch && file) {
          filePath = reinterpret_cast<const char *>(file);
        }
        FcPatternGetInteger(match, FC_INDEX, 0, &faceIdx);
        FcPatternDestroy(match);
      }
      FcPatternDestroy(pat);
    }

    if (filePath.empty()) {
      FcPattern *fb = FcNameParse(reinterpret_cast<const FcChar8 *>("sans-serif:weight=bold"));
      if (fb) {
        FcConfigSubstitute(nullptr, fb, FcMatchPattern);
        FcDefaultSubstitute(fb);
        FcResult res = FcResultNoMatch;
        FcPattern *match = FcFontMatch(nullptr, fb, &res);
        if (match) {
          FcChar8 *file = nullptr;
          if (FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch && file) {
            filePath = reinterpret_cast<const char *>(file);
          }
          FcPatternGetInteger(match, FC_INDEX, 0, &faceIdx);
          FcPatternDestroy(match);
        }
        FcPatternDestroy(fb);
      }
    }

    std::string key = filePath + "#" + std::to_string(faceIdx);
    auto pit = byPath.find(key);
    if (pit != byPath.end()) {
      byName[name] = pit->second;
      return pit->second;
    }

    auto *cf = new CachedFace();
    if (!filePath.empty() && FT_New_Face(ft, filePath.c_str(), faceIdx, &cf->ftFace) == 0) {
      cf->cairoFace = cairo_ft_font_face_create_for_ft_face(cf->ftFace, 0);
      FT_Set_Char_Size(cf->ftFace, 0, 100 * 64, 72, 72);
      FT_UInt gH = FT_Get_Char_Index(cf->ftFace, 'H');
      if (gH && FT_Load_Glyph(cf->ftFace, gH, FT_LOAD_NO_BITMAP) == 0 && cf->ftFace->glyph->metrics.horiBearingY > 0) {
        cf->capRatio = (cf->ftFace->glyph->metrics.horiBearingY / 64.0) / 100.0;
      } else if (auto *os2 = static_cast<TT_OS2 *>(FT_Get_Sfnt_Table(cf->ftFace, FT_SFNT_OS2))) {
        if (os2->sCapHeight > 0 && cf->ftFace->units_per_EM > 0) {
          cf->capRatio = (double)os2->sCapHeight / (double)cf->ftFace->units_per_EM;
        }
      }
    }
    byPath[key] = cf;
    byName[name] = cf;
    return cf;
  }
};

static inline FontSystem &fontSys() {
  static FontSystem s;
  return s;
}

// ---- CoreGraphics ColorSpace, Path, Context ---------------------------------

struct CGColorSpaceImpl {
  bool isGray = false;
};
using CGColorSpaceRef = CGColorSpaceImpl *;

static inline CGColorSpaceRef CGColorSpaceCreateDeviceRGB() { return new CGColorSpaceImpl{false}; }
static inline CGColorSpaceRef CGColorSpaceCreateDeviceGray() { return new CGColorSpaceImpl{true}; }
static inline void CGColorSpaceRelease(CGColorSpaceRef cs) { delete cs; }

struct CGPathImpl {
  CGRect rect;
  CGFloat rx = 0, ry = 0;
  bool rounded = false;
};
using CGPathRef = CGPathImpl *;

static inline CGPathRef CGPathCreateWithRoundedRect(CGRect r, CGFloat rx, CGFloat ry, const CGAffineTransform *) {
  return new CGPathImpl{r, rx, ry, true};
}
static inline void CGPathRelease(CGPathRef p) { delete p; }

struct CGContextImpl {
  cairo_surface_t *surf = nullptr;
  cairo_t *cr = nullptr;
  uint8_t *userData = nullptr;
  size_t width = 0, height = 0, userBytesPerRow = 0;
  bool isGray = false;
  std::vector<uint8_t> ownedBuf;

  struct State {
    double fill[4] = {0, 0, 0, 1};
    double stroke[4] = {0, 0, 0, 1};
    int textMode = kCGTextFill;
  };
  std::vector<State> stack;
  double textX = 0, textY = 0;

  State &st() { return stack.back(); }

  void applyColor(const double rgba[4]) {
    if (isGray) {
      double lum = 0.299 * rgba[0] + 0.587 * rgba[1] + 0.114 * rgba[2];
      cairo_set_source_rgba(cr, lum, lum, lum, rgba[3]);
    } else {
      // Cairo ARGB32 on little-endian stores bytes as [B, G, R, A].
      // Swapping R and B makes Cairo write [R, G, B, A] matching kCGImageAlphaPremultipliedLast.
      cairo_set_source_rgba(cr, rgba[2], rgba[1], rgba[0], rgba[3]);
    }
  }
  void applyFill() { applyColor(st().fill); }
  void applyStroke() { applyColor(st().stroke); }
};
using CGContextRef = CGContextImpl *;

static inline CGContextRef CGBitmapContextCreate(void *data, size_t width, size_t height, size_t /*bitsPerComponent*/, size_t bytesPerRow,
                                                 CGColorSpaceRef cs, uint32_t /*bitmapInfo*/) {
  auto *g = new CGContextImpl();
  g->width = width;
  g->height = height;
  g->userData = static_cast<uint8_t *>(data);
  g->userBytesPerRow = bytesPerRow;
  g->isGray = cs && cs->isGray;
  g->stack.push_back(CGContextImpl::State{});

  int cairoStride = cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, (int)width);
  if (!g->isGray && g->userData && (int)bytesPerRow == cairoStride) {
    g->surf = cairo_image_surface_create_for_data(g->userData, CAIRO_FORMAT_ARGB32, (int)width, (int)height, cairoStride);
  } else {
    g->ownedBuf.assign((size_t)cairoStride * height, 0);
    g->surf = cairo_image_surface_create_for_data(g->ownedBuf.data(), CAIRO_FORMAT_ARGB32, (int)width, (int)height, cairoStride);
  }
  g->cr = cairo_create(g->surf);
  if (g->isGray) {
    cairo_set_source_rgba(g->cr, 0, 0, 0, 1);
    cairo_paint(g->cr);
  }
  // CoreGraphics bitmap contexts are Y-up with row 0 at the top of memory (y = height).
  cairo_translate(g->cr, 0.0, (double)height);
  cairo_scale(g->cr, 1.0, -1.0);
  cairo_set_antialias(g->cr, CAIRO_ANTIALIAS_DEFAULT);
  return g;
}

static inline void CGContextRelease(CGContextRef g) {
  if (!g) return;
  if (g->surf) {
    cairo_surface_flush(g->surf);
    if (g->userData && !g->ownedBuf.empty()) {
      int stride = cairo_image_surface_get_stride(g->surf);
      const uint8_t *src = cairo_image_surface_get_data(g->surf);
      if (g->isGray) {
        for (size_t y = 0; y < g->height; y++) {
          const uint8_t *srow = src + y * (size_t)stride;
          uint8_t *drow = g->userData + y * g->userBytesPerRow;
          for (size_t x = 0; x < g->width; x++) drow[x] = srow[x * 4 + 1];
        }
      } else {
        size_t copyBytes = std::min((size_t)stride, g->userBytesPerRow);
        for (size_t y = 0; y < g->height; y++) {
          memcpy(g->userData + y * g->userBytesPerRow, src + y * (size_t)stride, copyBytes);
        }
      }
    }
  }
  if (g->cr) cairo_destroy(g->cr);
  if (g->surf) cairo_surface_destroy(g->surf);
  delete g;
}

static inline void CGContextSaveGState(CGContextRef g) {
  cairo_save(g->cr);
  g->stack.push_back(g->stack.back());
}
static inline void CGContextRestoreGState(CGContextRef g) {
  cairo_restore(g->cr);
  if (g->stack.size() > 1) g->stack.pop_back();
}
static inline void CGContextTranslateCTM(CGContextRef g, CGFloat tx, CGFloat ty) { cairo_translate(g->cr, tx, ty); }
static inline void CGContextScaleCTM(CGContextRef g, CGFloat sx, CGFloat sy) { cairo_scale(g->cr, sx, sy); }
static inline void CGContextRotateCTM(CGContextRef g, CGFloat angle) { cairo_rotate(g->cr, angle); }
static inline void CGContextClipToRect(CGContextRef g, CGRect r) {
  cairo_new_path(g->cr);
  cairo_rectangle(g->cr, r.origin.x, r.origin.y, r.size.width, r.size.height);
  cairo_clip(g->cr);
}
static inline void CGContextClip(CGContextRef g) { cairo_clip(g->cr); }
static inline void CGContextSetBlendMode(CGContextRef g, uint32_t mode) {
  cairo_set_operator(g->cr, mode == kCGBlendModeClear ? CAIRO_OPERATOR_CLEAR : CAIRO_OPERATOR_OVER);
}
static inline void CGContextSetShadow(CGContextRef, CGSize, CGFloat) {}

static inline void CGContextSetRGBFillColor(CGContextRef g, CGFloat r, CGFloat gr, CGFloat b, CGFloat a) {
  auto &f = g->st().fill;
  f[0] = r;
  f[1] = gr;
  f[2] = b;
  f[3] = a;
}
static inline void CGContextSetRGBStrokeColor(CGContextRef g, CGFloat r, CGFloat gr, CGFloat b, CGFloat a) {
  auto &s = g->st().stroke;
  s[0] = r;
  s[1] = gr;
  s[2] = b;
  s[3] = a;
}
static inline void CGContextSetGrayFillColor(CGContextRef g, CGFloat gray, CGFloat a) {
  auto &f = g->st().fill;
  f[0] = f[1] = f[2] = gray;
  f[3] = a;
}
static inline void CGContextSetLineWidth(CGContextRef g, CGFloat w) { cairo_set_line_width(g->cr, w); }
static inline void CGContextSetLineCap(CGContextRef g, uint32_t cap) {
  cairo_set_line_cap(g->cr, cap == kCGLineCapRound ? CAIRO_LINE_CAP_ROUND : cap == kCGLineCapSquare ? CAIRO_LINE_CAP_SQUARE : CAIRO_LINE_CAP_BUTT);
}
static inline void CGContextSetLineJoin(CGContextRef g, uint32_t join) {
  cairo_set_line_join(g->cr, join == kCGLineJoinRound ? CAIRO_LINE_JOIN_ROUND : join == kCGLineJoinBevel ? CAIRO_LINE_JOIN_BEVEL : CAIRO_LINE_JOIN_MITER);
}

static inline void CGContextFillRect(CGContextRef g, CGRect r) {
  cairo_new_path(g->cr);
  cairo_rectangle(g->cr, r.origin.x, r.origin.y, r.size.width, r.size.height);
  g->applyFill();
  cairo_fill(g->cr);
}
static inline void CGContextStrokeRect(CGContextRef g, CGRect r) {
  cairo_new_path(g->cr);
  cairo_rectangle(g->cr, r.origin.x, r.origin.y, r.size.width, r.size.height);
  g->applyStroke();
  cairo_stroke(g->cr);
}
static inline void CGContextClearRect(CGContextRef g, CGRect r) {
  cairo_save(g->cr);
  cairo_set_operator(g->cr, CAIRO_OPERATOR_CLEAR);
  cairo_new_path(g->cr);
  cairo_rectangle(g->cr, r.origin.x, r.origin.y, r.size.width, r.size.height);
  cairo_fill(g->cr);
  cairo_restore(g->cr);
}
static inline void CGContextFillEllipseInRect(CGContextRef g, CGRect r) {
  if (r.size.width <= 0 || r.size.height <= 0) return;
  cairo_new_path(g->cr);
  cairo_save(g->cr);
  cairo_translate(g->cr, r.origin.x + r.size.width * 0.5, r.origin.y + r.size.height * 0.5);
  cairo_scale(g->cr, r.size.width * 0.5, r.size.height * 0.5);
  cairo_arc(g->cr, 0.0, 0.0, 1.0, 0.0, 2.0 * M_PI);
  cairo_restore(g->cr);
  g->applyFill();
  cairo_fill(g->cr);
}
static inline void CGContextStrokeEllipseInRect(CGContextRef g, CGRect r) {
  if (r.size.width <= 0 || r.size.height <= 0) return;
  cairo_new_path(g->cr);
  cairo_save(g->cr);
  cairo_translate(g->cr, r.origin.x + r.size.width * 0.5, r.origin.y + r.size.height * 0.5);
  cairo_scale(g->cr, r.size.width * 0.5, r.size.height * 0.5);
  cairo_arc(g->cr, 0.0, 0.0, 1.0, 0.0, 2.0 * M_PI);
  cairo_restore(g->cr);
  g->applyStroke();
  cairo_stroke(g->cr);
}

static inline void CGContextMoveToPoint(CGContextRef g, CGFloat x, CGFloat y) { cairo_move_to(g->cr, x, y); }
static inline void CGContextAddLineToPoint(CGContextRef g, CGFloat x, CGFloat y) { cairo_line_to(g->cr, x, y); }
static inline void CGContextAddQuadCurveToPoint(CGContextRef g, CGFloat cpx, CGFloat cpy, CGFloat x, CGFloat y) {
  double x0 = 0, y0 = 0;
  if (cairo_has_current_point(g->cr)) cairo_get_current_point(g->cr, &x0, &y0);
  double cp1x = x0 + (2.0 / 3.0) * (cpx - x0);
  double cp1y = y0 + (2.0 / 3.0) * (cpy - y0);
  double cp2x = x + (2.0 / 3.0) * (cpx - x);
  double cp2y = y + (2.0 / 3.0) * (cpy - y);
  cairo_curve_to(g->cr, cp1x, cp1y, cp2x, cp2y, x, y);
}
static inline void CGContextClosePath(CGContextRef g) { cairo_close_path(g->cr); }
static inline void CGContextFillPath(CGContextRef g) {
  g->applyFill();
  cairo_fill(g->cr);
}
static inline void CGContextStrokePath(CGContextRef g) {
  g->applyStroke();
  cairo_stroke(g->cr);
}

static inline void CGContextAddPath(CGContextRef g, CGPathRef p) {
  if (!p) return;
  double x = p->rect.origin.x, y = p->rect.origin.y, w = p->rect.size.width, h = p->rect.size.height;
  double rx = std::min(p->rx, w * 0.5), ry = std::min(p->ry, h * 0.5);
  double r = std::min(rx, ry);
  cairo_new_sub_path(g->cr);
  cairo_arc(g->cr, x + w - r, y + h - r, r, 0, M_PI * 0.5);
  cairo_arc(g->cr, x + r, y + h - r, r, M_PI * 0.5, M_PI);
  cairo_arc(g->cr, x + r, y + r, r, M_PI, M_PI * 1.5);
  cairo_arc(g->cr, x + w - r, y + r, r, M_PI * 1.5, M_PI * 2.0);
  cairo_close_path(g->cr);
}

static inline void CGContextSetTextMatrix(CGContextRef, CGAffineTransform) {}
static inline void CGContextSetTextPosition(CGContextRef g, CGFloat x, CGFloat y) {
  g->textX = x;
  g->textY = y;
}
static inline void CGContextSetTextDrawingMode(CGContextRef g, uint32_t mode) { g->st().textMode = (int)mode; }

// ---- CoreText Font & Line ---------------------------------------------------

struct CTFontImpl : CFBase {
  CachedFace *entry = nullptr;
  CGFloat size = 12.0;
};
using CTFontRef = const CTFontImpl *;

static inline CTFontRef CTFontCreateWithName(CFStringRef name, CGFloat size, const CGAffineTransform *) {
  auto &fs = fontSys();
  std::lock_guard<std::mutex> lock(fs.mtx);
  auto *f = new CTFontImpl();
  f->entry = fs.resolveLocked(name ? name->str : "");
  f->size = size > 0.1 ? size : 0.1;
  return f;
}

static inline CGFloat CTFontGetCapHeight(CTFontRef f) {
  if (!f || !f->entry) return 0;
  return f->size * f->entry->capRatio;
}

static inline bool CTFontGetGlyphsForCharacters(CTFontRef f, const UniChar *chars, CGGlyph *glyphs, CFIndex count) {
  if (!f || !f->entry || !f->entry->ftFace) return false;
  auto &fs = fontSys();
  std::lock_guard<std::mutex> lock(fs.mtx);
  bool all = true;
  for (CFIndex i = 0; i < count; i++) {
    FT_UInt g = FT_Get_Char_Index(f->entry->ftFace, chars[i]);
    glyphs[i] = g;
    if (!g) all = false;
  }
  return all;
}

static inline void CTFontGetBoundingRectsForGlyphs(CTFontRef f, uint32_t, const CGGlyph *glyphs, CGRect *rects, CFIndex count) {
  if (!f || !f->entry || !f->entry->ftFace) {
    for (CFIndex i = 0; i < count; i++) rects[i] = CGRectMake(0, 0, 0, 0);
    return;
  }
  auto &fs = fontSys();
  std::lock_guard<std::mutex> lock(fs.mtx);
  FT_Face face = f->entry->ftFace;
  FT_Set_Char_Size(face, 0, (FT_F26Dot6)std::round(f->size * 64.0), 72, 72);
  for (CFIndex i = 0; i < count; i++) {
    if (FT_Load_Glyph(face, glyphs[i], FT_LOAD_NO_BITMAP) == 0) {
      const auto &m = face->glyph->metrics;
      rects[i] = CGRectMake(m.horiBearingX / 64.0, (m.horiBearingY - m.height) / 64.0, m.width / 64.0, m.height / 64.0);
    } else {
      rects[i] = CGRectMake(0, 0, 0, 0);
    }
  }
}

static inline double CTFontGetAdvancesForGlyphs(CTFontRef f, uint32_t, const CGGlyph *glyphs, CGSize *advances, CFIndex count) {
  if (!f || !f->entry || !f->entry->ftFace) {
    for (CFIndex i = 0; i < count; i++) advances[i] = CGSizeMake(0, 0);
    return 0;
  }
  auto &fs = fontSys();
  std::lock_guard<std::mutex> lock(fs.mtx);
  FT_Face face = f->entry->ftFace;
  FT_Set_Char_Size(face, 0, (FT_F26Dot6)std::round(f->size * 64.0), 72, 72);
  double total = 0;
  for (CFIndex i = 0; i < count; i++) {
    if (FT_Load_Glyph(face, glyphs[i], FT_LOAD_NO_BITMAP) == 0) {
      double adv = face->glyph->metrics.horiAdvance / 64.0;
      if (advances) advances[i] = CGSizeMake(adv, 0);
      total += adv;
    } else if (advances) {
      advances[i] = CGSizeMake(0, 0);
    }
  }
  return total;
}

static inline void CTFontDrawGlyphs(CTFontRef f, const CGGlyph *glyphs, const CGPoint *positions, size_t count, CGContextRef g) {
  if (!f || !f->entry || !f->entry->cairoFace || !g || !count) return;
  auto &fs = fontSys();
  std::lock_guard<std::mutex> lock(fs.mtx);
  cairo_save(g->cr);
  cairo_set_font_face(g->cr, f->entry->cairoFace);
  cairo_set_font_size(g->cr, f->size);
  g->applyFill();
  for (size_t i = 0; i < count; i++) {
    cairo_save(g->cr);
    cairo_translate(g->cr, positions[i].x, positions[i].y);
    cairo_scale(g->cr, 1.0, -1.0);
    cairo_glyph_t cg{glyphs[i], 0.0, 0.0};
    cairo_show_glyphs(g->cr, &cg, 1);
    cairo_restore(g->cr);
  }
  cairo_restore(g->cr);
}

struct CTLineImpl : CFBase {
  CTFontRef font = nullptr;
  std::vector<cairo_glyph_t> glyphs;
  double width = 0;
  ~CTLineImpl() override {
    if (font) CFRelease(font);
  }
};
using CTLineRef = const CTLineImpl *;

static inline uint32_t nextUtf8(const char *&p) {
  unsigned char c = (unsigned char)*p++;
  if (c < 0x80) return c;
  if ((c & 0xE0) == 0xC0 && p[0]) {
    uint32_t cp = ((c & 0x1F) << 6) | ((unsigned char)*p++ & 0x3F);
    return cp;
  }
  if ((c & 0xF0) == 0xE0 && p[0] && p[1]) {
    uint32_t cp = ((c & 0x0F) << 12) | (((unsigned char)p[0] & 0x3F) << 6) | ((unsigned char)p[1] & 0x3F);
    p += 2;
    return cp;
  }
  if ((c & 0xF8) == 0xF0 && p[0] && p[1] && p[2]) {
    uint32_t cp = ((c & 0x07) << 18) | (((unsigned char)p[0] & 0x3F) << 12) | (((unsigned char)p[1] & 0x3F) << 6) | ((unsigned char)p[2] & 0x3F);
    p += 3;
    return cp;
  }
  return '?';
}

static inline CTLineRef CTLineCreateWithAttributedString(CFAttributedStringRef a) {
  auto *ln = new CTLineImpl();
  if (!a || !a->font) return ln;
  ln->font = static_cast<CTFontRef>(a->font);
  CFRetain(ln->font);
  if (!ln->font->entry || !ln->font->entry->ftFace) return ln;

  auto &fs = fontSys();
  std::lock_guard<std::mutex> lock(fs.mtx);
  FT_Face face = ln->font->entry->ftFace;
  FT_Set_Char_Size(face, 0, (FT_F26Dot6)std::round(ln->font->size * 64.0), 72, 72);
  bool hasKern = FT_HAS_KERNING(face) != 0;

  double penX = 0.0;
  FT_UInt prev = 0;
  const char *p = a->str.c_str();
  while (*p) {
    uint32_t cp = nextUtf8(p);
    FT_UInt gi = FT_Get_Char_Index(face, cp);
    if (hasKern && prev && gi) {
      FT_Vector delta;
      if (FT_Get_Kerning(face, prev, gi, FT_KERNING_DEFAULT, &delta) == 0) penX += delta.x / 64.0;
    }
    ln->glyphs.push_back(cairo_glyph_t{gi, penX, 0.0});
    if (FT_Load_Glyph(face, gi, FT_LOAD_NO_BITMAP) == 0) {
      penX += face->glyph->metrics.horiAdvance / 64.0;
    }
    prev = gi;
  }
  ln->width = penX;
  return ln;
}

static inline double CTLineGetTypographicBounds(CTLineRef ln, CGFloat *ascent, CGFloat *descent, CGFloat *leading) {
  if (ascent) *ascent = ln && ln->font ? ln->font->size * 0.8 : 0;
  if (descent) *descent = ln && ln->font ? ln->font->size * 0.2 : 0;
  if (leading) *leading = 0;
  return ln ? ln->width : 0;
}

static inline void CTLineDraw(CTLineRef ln, CGContextRef g) {
  if (!ln || !ln->font || !ln->font->entry || !ln->font->entry->cairoFace || !g || ln->glyphs.empty()) return;
  auto &fs = fontSys();
  std::lock_guard<std::mutex> lock(fs.mtx);
  cairo_save(g->cr);
  cairo_translate(g->cr, g->textX, g->textY);
  cairo_scale(g->cr, 1.0, -1.0);
  cairo_set_font_face(g->cr, ln->font->entry->cairoFace);
  cairo_set_font_size(g->cr, ln->font->size);
  if (g->st().textMode == kCGTextFillStroke) {
    cairo_new_path(g->cr);
    cairo_glyph_path(g->cr, ln->glyphs.data(), (int)ln->glyphs.size());
    g->applyFill();
    cairo_fill_preserve(g->cr);
    g->applyStroke();
    cairo_stroke(g->cr);
  } else {
    g->applyFill();
    cairo_show_glyphs(g->cr, ln->glyphs.data(), (int)ln->glyphs.size());
  }
  cairo_restore(g->cr);
}

#endif  // !__APPLE__
