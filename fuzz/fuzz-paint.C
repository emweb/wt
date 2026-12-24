/*
 * Copyright (C) 2026 Emweb bv, Herent, Belgium.
 *
 * See the LICENSE file for terms of use.
 */

#include <stdint.h>
#include <stddef.h>
#include <string>
#include <vector>
#include <memory>

#include <Wt/WPainter.h>
#include <Wt/WPainterPath.h>
#include <Wt/WPen.h>
#include <Wt/WBrush.h>
#include <Wt/WColor.h>
#include <Wt/WFont.h>
#include <Wt/WRectF.h>
#include <Wt/WSvgImage.h>
#include <Wt/WVmlImage.h>
#include <Wt/WCanvasPaintDevice.h>

#define kMaxInputLength 8192

namespace {
  volatile std::size_t sink;

  void absorb(const std::string &s)
  {
    sink += std::hash<std::string>()(s);
  }

  /* Deterministic double in [-500, 500] from four fuzz bytes. */
  double d4(const uint8_t *p)
  {
    const uint32_t v = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
                       (uint32_t(p[2]) << 8) | uint32_t(p[3]);
    return static_cast<double>(v % 1000001) / 1000.0 - 500.0;
  }

  Wt::WColor color4(const uint8_t *p)
  {
    return Wt::WColor(p[0], p[1], p[2], p[3] >> 2);
  }
}

/*
 * Threat model: Wt renders untrusted rich text (WText/WTemplate XHTML,
 * charts, paint widgets) through its vector paint devices. The drawn
 * geometry, text, colours, fonts and transforms are attacker-influenced
 * in every deployment that renders user content. WSvgImage/WVmlImage
 * serialise the painted state back into markup strings served to
 * browsers; WCanvasPaintDevice generates JS.
 *
 * Coverage gap being fixed: WSvgImage (686), WCanvasPaintDevice (768),
 * WVmlImage (514), WPainterPath (347), WTransform (378), WFont (295) and
 * most of WPainter (622) had 0% coverage — no harness painted anything.
 * The open render/xhtml PR covers the WTextRenderer layout path with a
 * harness-local no-op device, not these devices.
 *
 * Shape: stateful painter sequence. The first byte selects the device
 * (SVG / VML / canvas), the second bounds the op loop, remaining bytes
 * drive WPainter ops with fuzz-controlled geometry, colours, fonts and
 * transforms. SVG/VML output is absorbed so the serialisers cannot be
 * optimised away. Expected bug classes: out-of-bounds writes in string
 * number formatting (round_js_str), escapes in SVG/VML/JS emission,
 * transform matrix logic, font-metric arithmetic.
 */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size) {
  if (Size < 25 || Size > kMaxInputLength) {
    return 1;
  }

  const uint8_t deviceSel = Data[0] % 3;
  std::unique_ptr<Wt::WPaintDevice> device;
  Wt::WSvgImage *svg = nullptr;
  Wt::WVmlImage *vml = nullptr;

  if (deviceSel == 0) {
    svg = new Wt::WSvgImage(600.0, 800.0);
    device.reset(svg);
  } else if (deviceSel == 1) {
    vml = new Wt::WVmlImage(600.0, 800.0, false);
    device.reset(vml);
  } else {
    device.reset(new Wt::WCanvasPaintDevice(600.0, 800.0));
  }

  try {
    Wt::WPainter painter(device.get());

    size_t off = 1;
    const uint8_t ops = Data[off++];
    for (uint8_t i = 0; i < ops && off + 4 <= Size; ++i) {
      const uint8_t op = Data[off++];
      if (off + 4 > Size)
        break;
      const double a = d4(Data + off); off += 4;
      double b = a;
      double c = a;
      if (off + 4 <= Size) { b = d4(Data + off); off += 4; }
      if (off + 4 <= Size) { c = d4(Data + off); off += 4; }

      const Wt::WRectF rect(a, b,
                            (c - a) < 1.0 ? 10.0 : (c - a),
                            (b - a) < 1.0 ? 10.0 : (b - a));
      const Wt::WString text = Wt::WString::fromUTF8(
        std::string(reinterpret_cast<const char *>(Data + 1),
                    std::min(Size - 1, size_t(32))));

      switch (op % 14) {
      case 0:
        painter.drawLine(a, b, c, a);
        break;
      case 1:
        painter.drawRect(rect);
        break;
      case 2:
        painter.drawEllipse(rect);
        break;
      case 3:
        painter.drawArc(rect, static_cast<int>(a) % 360,
                        static_cast<int>(b) % 360);
        break;
      case 4: {
        Wt::WPainterPath path(Wt::WPointF(a, b));
        path.lineTo(c, b);
        path.lineTo(c, rect.bottom());
        path.cubicTo(Wt::WPointF(a, b), Wt::WPointF(c, rect.bottom()),
                     Wt::WPointF(b, a));
        path.closeSubPath();
        painter.drawPath(path);
        break;
      }
      case 5:
        painter.drawText(rect,
                         Wt::AlignmentFlag::Left | Wt::AlignmentFlag::Top,
                         Wt::TextFlag::WordWrap, Wt::WTextF(text));
        break;
      case 6: {
        Wt::WPainterPath stencil;
        stencil.moveTo(a, b);
        stencil.lineTo(c, rect.bottom());
        std::vector<Wt::WString> texts;
        texts.push_back(text);
        painter.drawTextOnPath(rect,
                               Wt::AlignmentFlag::Left,
                               texts,
                               Wt::WTransform(),
                               stencil,
                               a < 0 ? -a : a,
                               1.0,
                               false);
        break;
      }
      case 7: {
        Wt::WPen pen(color4(Data + off - 4));
        pen.setWidth(Wt::WLength(a < 0 ? -a : a + 0.1));
        pen.setCapStyle(static_cast<Wt::PenCapStyle>(op % 3));
        pen.setJoinStyle(static_cast<Wt::PenJoinStyle>(op % 3));
        pen.setStyle(static_cast<Wt::PenStyle>(op % 5));
        painter.setPen(pen);
        break;
      }
      case 8: {
        Wt::WBrush brush(color4(Data + off - 4));
        brush.setStyle(static_cast<Wt::BrushStyle>(op % 6));
        painter.setBrush(brush);
        break;
      }
      case 9: {
        Wt::WFont font(static_cast<Wt::FontFamily>(op % 6));
        font.setSize(Wt::WLength(a < 0 ? -a : a + 1.0));
        font.setWeight(static_cast<Wt::FontWeight>(op % 4));
        font.setStyle(static_cast<Wt::FontStyle>(op % 3));
        font.setVariant(static_cast<Wt::FontVariant>(op % 3));
        painter.setFont(font);
        break;
      }
      case 10:
        painter.rotate(a);
        break;
      case 11:
        painter.translate(Wt::WPointF(a, b));
        painter.scale(c == 0.0 ? 1.0 : c, b == 0.0 ? 1.0 : b);
        break;
      case 12: {
        Wt::WPainterPath clipPath;
        clipPath.addRect(rect);
        painter.save();
        painter.setClipping((op & 1) != 0);
        painter.setClipPath(clipPath);
        break;
      }
      default:
        painter.restore();
        break;
      }
    }

    painter.end();
  } catch (...) {
  }

  if (svg) {
    absorb(svg->rendered());
  } else if (vml) {
    absorb(vml->rendered());
  }

  return 0;
}
