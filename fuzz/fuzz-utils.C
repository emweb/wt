/*
 * Copyright (C) 2026 Emweb bv, Herent, Belgium.
 *
 * See the LICENSE file for terms of use.
 */

#include <stdint.h>
#include <stddef.h>
#include <cstring>
#include <string>
#include <vector>

#include <Wt/Utils.h>
#include "web/WebUtils.h"

#define kMaxInputLength 5120

/*
 * Threat model: the Wt::Utils encode/decode and digest primitives process
 * attacker-influenced data in every deployment: URL query components
 * (urlDecode), Basic-auth credentials and data: URLs (base64Decode),
 * session tokens (md5/sha1/hmac*), websock extensions (base64/base32),
 * hex cookie payloads, HTML escaping of user text (htmlEncode /
 * htmlAttributeValue). Decoders of attacker-controlled text are classic
 * out-of-bounds read/write sites; the digest implementations are in-tree
 * (src/web/md5.c, src/web/sha1.c) and handle arbitrary lengths.
 *
 * The first fuzz byte selects the primitive family; the remaining bytes
 * are the payload fed to the typed entries. Encoders run both directions
 * where a decoder exists (encode(attacker bytes), decode(attacker bytes)).
 * The results are kept in volatile sinks so the calls cannot be optimised
 * away. No seed corpus and no dictionary: plain mutation crosses every
 * entry check within the quality-gate window (no magic values, no
 * checksums, no length fields gating these APIs), so corpus work would be
 * zero-value.
 *
 * Extension (run 2): op families 8-11 add WebUtils' own numeric/string
 * parsing that no harness reached before (WebUtils.C was ~57% dark):
 * the stol/stoul/stoll/stoull/stoi/stod/stof request-parameter converters
 * (custom prefix/errno handling on attacker text), round_js_str (JS
 * number formatting used in rendered output), eraseWord, and the
 * allowed-chars urlEncode variant.
 */

namespace {

volatile std::size_t sink;

template <typename T> void absorb(const T &value)
{
  sink += std::hash<std::string>()(
    std::string(reinterpret_cast<const char *>(&value), sizeof(value)));
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size)
{
  if (Size < 1 || Size > kMaxInputLength) {
    return 1;
  }

  const uint8_t op = Data[0];
  std::string input(reinterpret_cast<const char *>(Data + 1), Size - 1);
  std::vector<unsigned char> bytes(Data + 1, Data + Size);
  const std::string key = input.substr(0, input.size() / 2);

  switch (op % 12) {
  case 0:
    absorb(Wt::Utils::md5(input));
    absorb(Wt::Utils::sha1(input));
    break;
  case 1:
    absorb(Wt::Utils::hmac_md5(input, key));
    absorb(Wt::Utils::hmac_sha1(input, key));
    break;
  case 2:
    absorb(Wt::Utils::base64Encode(input, (op & 2) != 0));
    absorb(Wt::Utils::base64Decode(input));
    break;
  case 3:
    absorb(Wt::Utils::base32Encode(input, (op & 2) != 0));
    absorb(Wt::Utils::base32Decode(input));
    break;
  case 4:
    absorb(Wt::Utils::hexEncode(input));
    absorb(Wt::Utils::hexDecode(input));
    break;
  case 5:
    try {
      absorb(Wt::Utils::urlEncode(input));
      absorb(Wt::Utils::urlDecode(input));
    } catch (...) {
    }
    break;
  case 6:
    absorb(Wt::Utils::htmlEncode(input));
    absorb(Wt::Utils::htmlAttributeValue(input));
    break;
  case 7:
    try {
      absorb(Wt::Utils::guessImageMimeTypeData(bytes));
      std::vector<unsigned char> payload = bytes;
      absorb(Wt::Utils::createDataUrl(payload, "image/png"));
    } catch (...) {
    }
    break;
  case 8:
    /* request-parameter numeric converters: prefix/errno handling on
     * attacker text; invalid input throws, which is the documented
     * behaviour and out of scope here */
    try { sink += static_cast<std::size_t>(Wt::Utils::stol(input) & 0xff); } catch (...) {}
    try { sink += static_cast<std::size_t>(Wt::Utils::stoul(input) & 0xff); } catch (...) {}
    try { sink += static_cast<std::size_t>(Wt::Utils::stoll(input) & 0xff); } catch (...) {}
    try { sink += static_cast<std::size_t>(Wt::Utils::stoull(input) & 0xff); } catch (...) {}
    try { sink += static_cast<std::size_t>(Wt::Utils::stoi(input) & 0xff); } catch (...) {}
    try { sink += static_cast<std::size_t>(Wt::Utils::stod(input)); } catch (...) {}
    try { sink += static_cast<std::size_t>(Wt::Utils::stof(input)); } catch (...) {}
    break;
  case 9: {
    /* JS number formatting used by rendered output */
    double d = 0.0;
    std::memcpy(&d, bytes.data(), bytes.size() < 8 ? bytes.size() : 8);
    char buf[64];
    const int digits = static_cast<int>(op % 17);
    sink += static_cast<std::size_t>(
      std::string(Wt::Utils::round_js_str(d, digits, buf)) .size());
    break;
  }
  case 10:
    /* word removal used by text processing */
    absorb(Wt::Utils::eraseWord(input, key));
    break;
  case 11:
    try {
      /* WebUtils' allowed-chars urlEncode variant (only the WT_API-marked
       * WebUtils entry points are exported from the library). */
      absorb(Wt::Utils::urlEncode(input, key));
    } catch (...) {
    }
    break;
  }

  return 0;
}
