/*
 * Copyright (C) 2023 Emweb bv, Herent, Belgium.
 *
 * See the LICENSE file for terms of use.
 */

#include <stdint.h>
#include <stddef.h>
#include <string>

#include <Wt/Json/Parser.h>
#include <Wt/Json/Object.h>
#include <Wt/Json/Array.h>
#include <Wt/Json/Serializer.h>

#define kMinInputLength 10
#define kMaxInputLength 5120

namespace {
  volatile std::size_t sink;

  void absorb(const std::string &s)
  {
    sink += std::hash<std::string>()(s);
  }
}

using namespace Wt;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size) {

    if (Size < kMinInputLength || Size > kMaxInputLength) {
        return 1;
    }

    std::string data(Data, Data + Size);

    try {
        Json::Object initial;
        Json::parse(data, initial);
    }catch( ... ){ /* ... */}

    {
        Json::Value initial;
        try {
            /* The UTF-8 validation path was compile-time unreached: the
             * harness only ever parsed with validate off. One input bit
             * toggles it. */
            Json::parse(data, initial, (Data[0] & 1) != 0);
        }catch( ... ){ /* ... */}

        /* The Value/Object/Array API and the serializer were never
         * exercised: parsing produced a value that was immediately
         * dropped, so Value.C (type handling, access, comparison) and
         * Serializer.C sat dark. Walk the parsed structure. */
        try {
            const Json::Type t = initial.type();
            sink += static_cast<std::size_t>(static_cast<int>(t) + 1);
            sink += initial.isNull() ? 1 : 0;

            if (t == Json::Type::Object) {
                const Json::Object &o = initial;
                absorb(Json::serialize(o, Data[0] % 4));
                for (const std::string &k : o.names()) {
                    absorb(k);
                    sink += o.contains(k) ? 1 : 0;
                    sink += o.isNull(k) ? 1 : 0;
                    sink += static_cast<std::size_t>(static_cast<int>(o.type(k)) + 1);
                    const Json::Value &m = o.get(k);
                    sink += (m == initial) ? 1 : 0;
                }
            } else if (t == Json::Type::Array) {
                const Json::Array &a = initial;
                absorb(Json::serialize(a, Data[0] % 4));
                for (unsigned i = 0; i < a.size(); ++i) {
                    const Json::Value &m = a[i];
                    sink += static_cast<std::size_t>(static_cast<int>(m.type()) + 1);
                    sink += m.isNull() ? 1 : 0;
                }
            } else if (t == Json::Type::Number) {
                const double d = static_cast<double>(initial);
                const long long l = static_cast<long long>(initial);
                sink += static_cast<std::size_t>(d) + static_cast<std::size_t>(l);
            } else if (t == Json::Type::String) {
                const WT_USTRING s = static_cast<const WT_USTRING &>(initial);
                absorb(s.toUTF8());
            } else if (t == Json::Type::Bool) {
                sink += static_cast<bool>(initial) ? 2 : 1;
            }
        } catch (...) {}
    }

    return 0;
}
