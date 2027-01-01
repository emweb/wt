#include "Wt/Json/Serializer.h"

#include "Wt/Json/Object.h"
#include "Wt/Json/Array.h"
#include "Wt/Json/Value.h"
#include "EscapeOStream.h"
#include "WebUtils.h"

#include <cmath>
#include <cstdio>
#include <limits>

namespace Wt {
  namespace Json {

void appendEscaped(const std::string& val, EscapeOStream& result)
{
  // Escape by length, not through EscapeOStream: its put() works on
  // c_str(), so a string containing a NUL byte was truncated there,
  // and control characters other than \n, \r and \t were written
  // out raw, which is not valid JSON.
  result << "\"";
  for (char ch : val) {
    unsigned char c = static_cast<unsigned char>(ch);
    switch (c) {
    case '"':  result << "\\\""; break;
    case '\\': result << "\\\\"; break;
    case '\b': result << "\\b"; break;
    case '\f': result << "\\f"; break;
    case '\n': result << "\\n"; break;
    case '\r': result << "\\r"; break;
    case '\t': result << "\\t"; break;
    default:
      if (c < 0x20) {
        char buf[7];
        std::snprintf(buf, sizeof(buf), "\\u%04x", c);
        result << buf;
      } else {
        result << ch;
      }
      break;
    }
  }
  result << "\"";
}

void serialize(const Value& val, int indentation, EscapeOStream &result)
{
  char buf[30];
  switch (val.type()) {
  case Type::Null:
    result << ("null");
    break;
  case Type::String:
    appendEscaped(val, result);
    return;
    break;
  case Type::Bool:
    if ((bool)val)
      result << ("true");
    else
      result << ("false");
    return;
    break;
  case Type::Number:
    {
      double intpart;
      if (fabs(std::modf(val, &intpart)) == 0.0 && fabs(intpart) < 9.22E18)
        result << (long long)intpart;
      else {
        double d = val;
        if (Utils::isNaN(d) || fabs(d) == std::numeric_limits<double>::infinity())
          result << ("null");
        else
          result << Utils::round_js_str(d, 16, buf);
      }
      return;
    }
    break;
  case Type::Object:
    serialize((const Object&)val, indentation + 1, result);
    return;
    break;
  case Type::Array:
    serialize((const Array&)val, indentation + 1, result);
    return;
    break;
  }
}


std::string serialize(const Object& obj, int indentation)
{
  EscapeOStream result;
  serialize(obj, indentation, result);
  return result.str();
}

void serialize(const Object& obj, int indentation, EscapeOStream& result)
{
  result << ("{\n");

  for( Object::const_iterator it = obj.begin(); it != obj.end(); ++it) {

    // indent values
    for (int i=0; i<indentation; ++i)
      result << ("\t");

    // key (= string-type)
    appendEscaped(it->first, result);

    // name-separator
    result << (" : ");

    // value
    const Value& val = obj.get(it->first);
    serialize(val, indentation, result);

    // value-separator
    if (it != --obj.end())
      result << (",\n");
    else
      result << ("\n");
  }

  for (int i=0; i<indentation-1; ++i)
      result << ("\t");
  result << ("}");

}

std::string serialize(const Array& arr, int indentation)
{
  EscapeOStream result;
  serialize(arr, indentation, result);
  return result.str();
}

void serialize(const Array& arr, int indentation, EscapeOStream& result)
{
  result << ("[\n");

  for (unsigned i = 0; i < arr.size(); ++i) {
    // indent values
    for (int j = 0; j < indentation; ++j)
      result << ("\t");

    // value
    const Value& val = arr[i];
    serialize(val, indentation, result);

    // value-separator
    if (i < arr.size() - 1)
      result << (",\n");
    else
      result << ("\n");
  }

  for (int i = 0; i < indentation - 1; ++i)
    result << ("\t");

  result << ("]");
}
}
}
