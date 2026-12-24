/*
 * Copyright (C) 2026 Emweb bv, Herent, Belgium.
 *
 * See the LICENSE file for terms of use.
 */

#include <stdint.h>
#include <stddef.h>
#include <locale>
#include <string>

#include <Wt/WString.h>
#include <Wt/WStringUtil.h>

#define kMaxInputLength 4096

namespace {
  volatile std::size_t sink;

  template <typename T> void absorb(const T &value)
  {
    sink += value.length();
  }
}

/*
 * Threat model: Wt's text pipeline converts attacker-controlled strings
 * between encodings everywhere: HTTP parameter values (wthttp decodes in
 * the request locale), database and template content, JSON and XHTML
 * text, and the UTF-8/16/32 transcoding behind WString::toUTF8/toUTF16/
 * toUTF32 and the Wt::widen/narrow/toUTF32 free functions. Invalid
 * sequences, lone surrogates, and truncated multi-byte units are all
 * attacker-selectable.
 *
 * Coverage gap being fixed: src/Wt/WStringUtil.C (306 lines: the
 * codecvt-style widen/narrow wrappers and the UTF-8/16/32 conversion
 * templates incl. surrogate and error branches) and large parts of
 * WString.C (literal/arg machinery) were 0%-covered — no harness touched
 * the encoding pipeline.
 *
 * Shape: the first byte splits the input into two payloads; every
 * conversion entry is driven on both. Expected bug classes: out-of-bounds
 * reads on truncated multi-byte sequences, wrong-length arithmetic in
 * transcoding, logic errors in surrogate/exception handling.
 */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size) {
  if (Size < 1 || Size > kMaxInputLength) {
    return 1;
  }

  const std::locale classic = std::locale::classic();
  std::size_t split = (Data[0] % Size);
  std::string a(reinterpret_cast<const char *>(Data + 1), split);
  std::string b(reinterpret_cast<const char *>(Data + 1 + split),
                Size - 1 - split);

  const std::u16string u16 = Wt::utf8ToUTF16(a);
  const std::u32string u32 = Wt::utf8ToUTF32(a);
  absorb(u16);
  absorb(u32);

  try { absorb(Wt::toUTF16(a, classic)); } catch (...) {}
  try { absorb(Wt::toUTF32(a, classic)); } catch (...) {}
  absorb(Wt::widen(a, classic));
  absorb(Wt::widen(b, classic));
  try { absorb(Wt::narrow(u16, classic)); } catch (...) {}
  try { absorb(Wt::narrow(u32, classic)); } catch (...) {}
  try { absorb(Wt::narrow(Wt::widen(b, classic), classic)); } catch (...) {}
  try { absorb(Wt::fromUTF8(b, classic)); } catch (...) {}
  absorb(Wt::fromUTF8(b));
  absorb(Wt::toUTF8(u16));
  absorb(Wt::toUTF8(u32));
  absorb(Wt::toUTF8(Wt::widen(b, classic)));

  Wt::WString sa = Wt::WString::fromUTF8(a);
  Wt::WString sb = Wt::WString::fromUTF8(b);
  absorb(sa.toUTF8());
  absorb(sb.toUTF16());
  absorb(sb.toUTF32());

  Wt::WString formatted = sb.arg(sa).arg(static_cast<int>(a.size()))
                            .arg(static_cast<double>(b.size()));
  absorb(formatted.toUTF8());
  absorb(sa.arg(b, Wt::CharEncoding::UTF8).toUTF8());

  return 0;
}
