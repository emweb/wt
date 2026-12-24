/*
 * Copyright (C) 2023 Emweb bv, Herent, Belgium.
 *
 * See the LICENSE file for terms of use.
 */

#include <stdint.h>
#include <stddef.h>
#include <iterator>
#include <string>

#include "web/WebUtils.h"
#include "thirdparty/rapidxml/rapidxml.hpp"
#include "thirdparty/rapidxml/rapidxml_print.hpp"
#include <vector>

#define kMaxInputLength 5120

namespace {
  volatile std::size_t sink;

  void absorb(const std::string &s)
  {
    sink += std::hash<std::string>()(s);
  }
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size) {

    if (Size < 2 || Size > kMaxInputLength) {
        return 1;
    }

    /* The LAST byte is the option selector, the leading bytes stay the
     * XML document: this keeps the pre-existing corpus valid (old seeds
     * remain complete, parseable XML documents) while one trailing byte
     * cheaply sweeps the flag matrix. */
    const unsigned combo = Data[Size - 1] & 0x0F;
    const bool noIndenting = (Data[Size - 1] & 0x10) != 0;
    std::string data(Data, Data + Size - 1);
    std::vector<char> text(data.begin(), data.end());
    text.push_back('\0');

    const int printFlags = noIndenting
      ? Wt::rapidxml::print_no_indenting : 0;

    Wt::rapidxml::xml_document<> doc;
    try {
        switch (combo) {
        case 0:
            doc.parse<0>(&text[0]);
            break;
        case 1:
            doc.parse<Wt::rapidxml::parse_full>(&text[0]);
            break;
        case 2:
            doc.parse<Wt::rapidxml::parse_full
                      | Wt::rapidxml::parse_trim_whitespace
                      | Wt::rapidxml::parse_normalize_whitespace>(&text[0]);
            break;
        case 3:
            doc.parse<Wt::rapidxml::parse_validate_closing_tags
                      | Wt::rapidxml::parse_validate_utf8>(&text[0]);
            break;
        case 4:
            doc.parse<Wt::rapidxml::parse_validate_closing_tags
                      | Wt::rapidxml::parse_trim_whitespace
                      | Wt::rapidxml::parse_normalize_whitespace
                      | Wt::rapidxml::parse_validate_utf8>(&text[0]);
            break;
        case 5:
            doc.parse<Wt::rapidxml::parse_non_destructive
                      | Wt::rapidxml::parse_validate_utf8
                      | Wt::rapidxml::parse_validate_closing_tags>(&text[0]);
            break;
        case 6:
            doc.parse<Wt::rapidxml::parse_no_entity_translation
                      | Wt::rapidxml::parse_validate_utf8>(&text[0]);
            break;
        case 7:
            doc.parse<Wt::rapidxml::parse_no_utf8
                      | Wt::rapidxml::parse_no_data_nodes
                      | Wt::rapidxml::parse_no_element_values
                      | Wt::rapidxml::parse_full>(&text[0]);
            break;
        case 8:
            doc.parse<Wt::rapidxml::parse_fastest
                      | Wt::rapidxml::parse_validate_utf8>(&text[0]);
            break;
        case 9:
            doc.parse<Wt::rapidxml::parse_full
                      | Wt::rapidxml::parse_no_data_nodes>(&text[0]);
            break;
        case 10:
            doc.parse<Wt::rapidxml::parse_declaration_node
                      | Wt::rapidxml::parse_doctype_node
                      | Wt::rapidxml::parse_pi_nodes
                      | Wt::rapidxml::parse_comment_nodes
                      | Wt::rapidxml::parse_validate_closing_tags
                      | Wt::rapidxml::parse_validate_utf8
                      | Wt::rapidxml::parse_normalize_whitespace>(&text[0]);
            break;
        default:
            doc.parse<Wt::rapidxml::parse_no_element_values
                      | Wt::rapidxml::parse_trim_whitespace
                      | Wt::rapidxml::parse_no_entity_translation
                      | Wt::rapidxml::parse_no_utf8
                      | Wt::rapidxml::parse_full>(&text[0]);
            break;
        }

        Wt::Utils::fixSelfClosingTags(&doc);
    } catch( ... ) {/*...*/}

    /* Serialization in its own scope so that a parse/fix failure does not
     * hide the printer from the corpus. */
    try {
        std::string out;
        Wt::rapidxml::print(std::back_inserter(out), doc, printFlags);
        absorb(out);
    } catch (...) {}

    return 0;
}
