/*
 * Copyright (C) 2026 Emweb bv, Herent, Belgium.
 *
 * See the LICENSE file for terms of use.
 */

#include <stdint.h>
#include <stddef.h>
#include <string>

#include <Wt/WString.h>
#include <Wt/WPainter.h>
#include <Wt/WPaintDevice.h>
#include <Wt/WFont.h>
#include <Wt/WFontMetrics.h>
#include <Wt/WRectF.h>
#include <Wt/WLength.h>
#include <Wt/WTextF.h>

#include <Wt/Render/WTextRenderer.h>
#include "web/XSSFilter.h"

#define kMinInputLength 10
#define kMaxInputLength 5120

/*
 * Threat model: Wt applications render attacker-influenced XHTML/CSS
 * server-side. Sources: WText/WTemplate contents (WTextEdit submits
 * user-supplied markup), message resource bundles, database-backed
 * templates, and exports through WTextRenderer (WPdfRenderer for PDF
 * downloads). Before display, Wt can sanitize the markup through
 * XSSFilter (WApplication's xssFiltering option, WText::setText).
 *
 * The fuzz bytes drive that exact pipeline: the first byte splits the
 * input into a stylesheet part and a markup part, the markup is passed
 * through XSSFilterRemoveScript() and then rendered by the
 * Wt::Render::WTextRenderer engine (Block/Line/CssData/LayoutBox) using
 * a paint device that swallows all drawing commands (we target the
 * layout/parsing logic, not SVG generation). Expected bug classes:
 * memory safety in attribute/element handling and layout arithmetic,
 * stack depth on deeply nested markup, pathological blowups, leaks.
 */

namespace {

/*
 * Minimal WPaintDevice: no output, deterministic font metrics so the
 * renderer's layout code is exercised at full speed.
 */
class NoOpPaintDevice : public Wt::WPaintDevice {
public:
  NoOpPaintDevice(double width, double height)
    : width_(width), height_(height), painter_(nullptr), active_(false)
  { }

  Wt::WFlags<Wt::PaintDeviceFeatureFlag> features() const override
  {
    return Wt::PaintDeviceFeatureFlag::FontMetrics;
  }

  Wt::WLength width() const override { return Wt::WLength(width_); }
  Wt::WLength height() const override { return Wt::WLength(height_); }

  void setChanged(WT_MAYBE_UNUSED Wt::WFlags<Wt::PainterChangeFlag> flags) override { }

  void drawArc(WT_MAYBE_UNUSED const Wt::WRectF &rect,
               WT_MAYBE_UNUSED double startAngle,
               WT_MAYBE_UNUSED double spanAngle) override { }
  void drawLine(WT_MAYBE_UNUSED double x1, WT_MAYBE_UNUSED double y1,
                WT_MAYBE_UNUSED double x2, WT_MAYBE_UNUSED double y2) override { }
  void drawPath(WT_MAYBE_UNUSED const Wt::WPainterPath &path) override { }
  void drawRect(WT_MAYBE_UNUSED const Wt::WRectF &rectangle) override { }
  void drawText(WT_MAYBE_UNUSED const Wt::WRectF &rect,
                WT_MAYBE_UNUSED Wt::WFlags<Wt::AlignmentFlag> alignmentFlags,
                WT_MAYBE_UNUSED Wt::TextFlag textFlag,
                WT_MAYBE_UNUSED const Wt::WTextF &text,
                WT_MAYBE_UNUSED const Wt::WPointF *clipPoint) override { }

  Wt::WTextItem measureText(const Wt::WString &text,
                            WT_MAYBE_UNUSED double maxWidth = -1,
                            WT_MAYBE_UNUSED bool wordWrap = false) override
  {
    /* deterministic, length-proportional width keeps layout finite */
    return Wt::WTextItem(text,
                         6.0 + 0.5 * static_cast<double>(text.toUTF8().size()));
  }

  Wt::WFontMetrics fontMetrics() override
  {
    return Wt::WFontMetrics(Wt::WFont(), 2.0, 10.0, 12.0);
  }

  void init() override { active_ = true; }
  void done() override { active_ = false; }
  bool paintActive() const override { return active_; }
  Wt::WPainter *painter() const override { return painter_; }
  void setPainter(Wt::WPainter *painter) override { painter_ = painter; }

private:
  double width_;
  double height_;
  Wt::WPainter *painter_;
  bool active_;
};

/*
 * WTextRenderer subclass with a fixed page geometry; all pages share one
 * device instance recreated per page (mirrors WPdfRenderer's lifecycle).
 */
class FuzzRenderer : public Wt::Render::WTextRenderer {
public:
  FuzzRenderer() : device_(nullptr) { }

  ~FuzzRenderer() override
  {
    /* end the painting BEFORE the device dies: render() may exit via an
     * exception between startPage and endPage, leaving painter_ alive */
    painter_.reset();
    delete device_;
  }

  double pageWidth(WT_MAYBE_UNUSED int page) const override { return 600.0; }
  double pageHeight(WT_MAYBE_UNUSED int page) const override { return 800.0; }
  double margin(WT_MAYBE_UNUSED Wt::Side side) const override { return 10.0; }

  Wt::WPaintDevice *startPage(WT_MAYBE_UNUSED int page) override
  {
    delete device_;
    device_ = new NoOpPaintDevice(600.0, 800.0);
    return device_;
  }

  void endPage(WT_MAYBE_UNUSED Wt::WPaintDevice *device) override
  {
    /* mirror WPdfRenderer: destroy the painter (which ends the painting)
     * BEFORE releasing the device it points at */
    painter_.reset();
    delete device_;
    device_ = nullptr;
  }

  Wt::WPainter *getPainter(Wt::WPaintDevice *device) override
  {
    if (!painter_) {
      painter_ = std::make_unique<Wt::WPainter>(device);
    }
    return painter_.get();
  }

private:
  Wt::WPaintDevice *device_;
  std::unique_ptr<Wt::WPainter> painter_;
};

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size)
{
  if (Size < kMinInputLength || Size > kMaxInputLength) {
    return 1;
  }

  /* First byte splits the remaining bytes into a stylesheet and a markup
   * part, so both the CSS parser and the XHTML renderer get fuzzed with
   * correlated content. */
  std::size_t cssLen = Data[0] % Size;
  std::string css(reinterpret_cast<const char *>(Data + 1), cssLen);
  std::string markup(reinterpret_cast<const char *>(Data + 1 + cssLen),
                     Size - 1 - cssLen);

  try {
    Wt::WString text = Wt::WString::fromUTF8(markup);

    /* Same preprocessing Wt applies to untrusted rich text before display */
    Wt::XSSFilterRemoveScript(text);

    FuzzRenderer renderer;
    if (!css.empty()) {
      renderer.setStyleSheetText(Wt::WString::fromUTF8(css));
    }
    renderer.render(text);
  } catch (std::exception &e) {
    /* malformed markup/CSS is rejected by Wt: parse_error & friends */
  } catch (...) {
  }

  return 0;
}
