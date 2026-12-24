/*
 * Copyright (C) 2023 Emweb bv, Herent, Belgium.
 *
 * See the LICENSE file for terms of use.
 */

#include <stdint.h>
#include <stddef.h>
#include <string>

#include "Wt/Exception/WInvalidFormatException.h"
#include "Wt/Exception/WInvalidOperationException.h"

#include <Wt/WMessageResources.h>

#define kMinInputLength 13
#define kMaxInputLength 5120

namespace {
  int eval(std::string expression, ::uint64_t n)
  {
    try {
      return Wt::WMessageResources::evalPluralCase(expression, n);
    } catch (Wt::WInvalidFormatException& ife) {
    } catch (Wt::WInvalidOperationException& ioe) {
    }
    return 0;
  }
}

/*
 * The plural-case evaluator branches on BOTH the expression and the
 * numeric argument (n % 10 / n % 100 style conditions, division guards).
 * The previous harness pinned n to 0, so every value-dependent branch was
 * dark. The last 8 bytes of the input now select n, and two derived
 * values (n % 100, n % 10) hit the typical plural-form boundaries on the
 * same expression.
 */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size) {

    if (Size < kMinInputLength || Size > kMaxInputLength) {
        return 1;
    }

    std::string input(reinterpret_cast<const char *>(Data), Size - 8);
    ::uint64_t n = 0;
    for (int i = 0; i < 8; ++i) {
        n = (n << 8) | Data[Size - 8 + i];
    }

    eval(input, n);
    eval(input, n % 100);
    eval(input, n % 10);

    return 0;
}
