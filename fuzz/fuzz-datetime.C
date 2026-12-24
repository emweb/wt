/*
 * Copyright (C) 2026 Emweb bv, Herent, Belgium.
 *
 * See the LICENSE file for terms of use.
 */

#include <stdint.h>
#include <stddef.h>
#include <string>

#include "Wt/WString.h"
#include "Wt/WDate.h"
#include "Wt/WTime.h"
#include "Wt/WDateTime.h"

namespace {
  volatile std::size_t sink;

  void absorb(const Wt::WString &s)
  {
    const std::string utf8 = s.toUTF8();
    sink += std::hash<std::string>()(utf8);
  }

  void absorb(long long v)
  {
    sink += static_cast<std::size_t>(v & 0xff);
  }
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
  if (size < 1)
    return 0;

  // First byte splits the remaining bytes into a format string and a value
  // string, so both the format parser and the value parser get fuzzed.
  std::size_t formatLen = data[0] % size;
  std::string format(reinterpret_cast<const char*>(data + 1), formatLen);
  std::string value(reinterpret_cast<const char*>(data + 1 + formatLen),
                    size - 1 - formatLen);

  Wt::WString f = Wt::WString::fromUTF8(format);
  Wt::WString v = Wt::WString::fromUTF8(value);

  try { Wt::WDateTime::fromString(v, f); } catch (...) {}
  try { Wt::WDate::fromString(v, f); } catch (...) {}
  try { Wt::WTime::fromString(v, f); } catch (...) {}
  try { Wt::WDateTime::fromString(v); } catch (...) {}

  /*
   * Serialization and arithmetic were unreachable from the parse-only
   * harness (WDate.C/WTime.C/WDateTime.C toString()/add*() branches sat
   * dark). The parsed results are round-tripped through the fuzz-chosen
   * format, and a hash of the value drives deterministic builder values
   * for the arithmetic API — the input format is unchanged, so the
   * existing corpus stays valid.
   */
  std::size_t h = 2166136261u;
  for (char c : value) {
    h ^= static_cast<unsigned char>(c);
    h *= 16777619u;
  }

  try {
    Wt::WDate d = Wt::WDate::fromString(v, f);
    Wt::WTime t = Wt::WTime::fromString(v, f);
    Wt::WDateTime dt = Wt::WDateTime::fromString(v, f);

    if (!d.isValid())
      d = Wt::WDate(1900 + static_cast<int>(h % 200),
                    1 + static_cast<int>(h % 12),
                    1 + static_cast<int>(h % 28));
    if (!t.isValid())
      t = Wt::WTime(static_cast<int>(h % 24), static_cast<int>(h % 60),
                    static_cast<int>((h / 60) % 60),
                    static_cast<int>(h % 1000));
    if (!dt.isValid())
      dt = Wt::WDateTime(d, t);

    absorb(d.toString(f));
    absorb(d.toString());
    absorb(t.toString(f));
    absorb(t.toString());
    absorb(dt.toString(f));
    absorb(dt.toString());

    absorb(d.addDays(static_cast<int>(h % 400) - 200).toString());
    absorb(d.addMonths(static_cast<int>(h % 24) - 12).toString());
    absorb(d.addYears(static_cast<int>(h % 8) - 4).toString());

    absorb(t.addSecs(static_cast<int>(h % 100000) - 50000).toString());
    absorb(t.addMSecs(static_cast<int>(h % 7200000) - 3600000).toString());

    absorb(dt.addDays(static_cast<int>(h % 400) - 200).toString(f));
    absorb(dt.addMonths(static_cast<int>(h % 24) - 12).toString(f));
    absorb(dt.addYears(static_cast<int>(h % 8) - 4).toString(f));
    absorb(dt.addSecs(static_cast<int>(h % 100000) - 50000).toString(f));
    absorb(dt.addMSecs(static_cast<int>(h % 7200000) - 3600000).toString(f));

    absorb(Wt::WDateTime(d, t).toString(f));
    absorb(dt.secsTo(dt.addSecs(60)));

    const int jd = d.toJulianDay();
    absorb(Wt::WDate::fromJulianDay(jd).toString());
  } catch (...) {}

  return 0;
}
