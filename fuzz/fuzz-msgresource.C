/*
 * Copyright (C) 2026 Emweb bv, Herent, Belgium.
 *
 * See the LICENSE file for terms of use.
 */

#include <stdint.h>
#include <stddef.h>
#include <cstdio>
#include <string>

#include <Wt/WLocale.h>
#include <Wt/WMessageResourceBundle.h>
#include <Wt/WString.h>

#define kMaxInputLength 4096

namespace {
  volatile std::size_t sink;
}

/*
 * Threat model: Wt applications load XML message resource bundles for
 * localisation; Wt parses them with its in-tree rapidxml and extracts
 * message ids, plural expressions and per-form texts. Bundle files are
 * application-trusted in a normal deployment, but WString::tr() result
 * rendering and the plural-case evaluator process the extracted content,
 * and the parsing itself shares the rapidxml attack surface used for
 * untrusted text. The XML here is fully fuzz-controlled.
 *
 * Coverage gap being fixed: WMessageResources.C (310 lines: bundle XML
 * loading, message-id/plural extraction, caching and merge logic) was
 * ~2/3 dark — only evalPluralCase() was reachable from the eval harness.
 *
 * Shape: the fuzz bytes are the complete bundle XML, written to the
 * base resource path and loaded through the public
 * WMessageResourceBundle::use() API; keys are then resolved (plain and
 * plural, with an amount derived from the input) to drive the
 * lookup/cache/merge logic. Expected bug classes: memory safety in XML
 * extraction, plural-expression evaluation, caching/merge logic errors.
 *
 * Seeds: the XML root element <messages> is a required magic keyword the
 * mutator would have to produce exactly, so a small structured corpus is
 * justified (multi-byte tokens traceable to source constructs: the
 * <messages>/<message>/<plural> element names and the nplurals/plural
 * attributes from WMessageResources.C).
 */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size)
{
  if (Size < 1 || Size > kMaxInputLength)
    return 1;

  const char *const basePath = "/tmp/wt-fuzz-msgres";
  {
    FILE *f = std::fopen((std::string(basePath) + ".xml").c_str(), "wb");
    if (!f)
      return 0;
    std::fwrite(Data, 1, Size, f);
    std::fclose(f);
  }

  try {
    Wt::WMessageResourceBundle bundle;
    bundle.use(basePath, true);

    const Wt::WLocale locale("");

    const Wt::LocalizedString plain = bundle.resolveKey(locale, "fuzzkey");
    if (plain) {
      sink += std::hash<std::string>()(plain.value);
    }

    ::uint64_t amount = 0;
    for (size_t i = 0; i < Size && i < 8; ++i) {
      amount = (amount << 8) | Data[Size - 1 - i];
    }
    const Wt::LocalizedString plural =
      bundle.resolvePluralKey(locale, "fuzzkey", amount);
    if (plural) {
      sink += std::hash<std::string>()(plural.value);
    }

    /* Re-resolving exercises the per-bundle cache paths. */
    const Wt::LocalizedString again = bundle.resolvePluralKey(locale, "fuzzkey", amount + 1);
    if (again) {
      sink += std::hash<std::string>()(again.value);
    }
  } catch (...) {
  }

  return 0;
}
