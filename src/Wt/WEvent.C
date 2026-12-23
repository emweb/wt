/*
 * Copyright (C) 2008 Emweb bv, Herent, Belgium.
 *
 * See the LICENSE file for terms of use.
 */

#include <boost/algorithm/string.hpp>

#include "Wt/WLogger.h"
#include "Wt/WEvent.h"

#include "WebRequest.h"
#include "WebSession.h"
#include "WebUtils.h"

#include "thirdparty/rapidxml/rapidxml.hpp"

namespace Wt {
  LOGGER("WEvent");
}

namespace {
  using namespace Wt;

#ifndef WT_TARGET_JAVA
  const std::string& concat(std::string& prefix, int prefixLength, const char *s2)
  {
    prefix.resize(prefixLength);
    prefix += s2;
    return prefix;
  }
#else
  std::string concat(const std::string& prefix, int prefixLength, const char *s2)
  {
    return prefix + s2;
  }
#endif

  int asInt(const std::string& v) {
    return Utils::stoi(v);
  }

  long long asLongLong(const std::string& v) {
    return Utils::stoll(v);
  }

  int parseIntParameter(const WebRequest& request, const std::string& name,
                        int ifMissing) {
    const std::string *p;

    if ((p = request.getParameter(name))) {
      try {
        return asInt(*p);
      } catch (const std::exception& ee) {
        LOG_ERROR("Could not cast event property '" << name
                  << ": " << *p << "' to int");
        return ifMissing;
      }
    } else
      return ifMissing;
  }

  std::string getStringParameter(const WebRequest& request,
                                 const std::string& name) {
    const std::string *p;

    if ((p = request.getParameter(name))) {
      return *p;
    } else
      return std::string();
  }

  void decodeTouches(std::string str, std::vector<Touch>& result) {
    if (str.empty())
      return;

    std::vector<std::string> s;
    boost::split(s, str, boost::is_any_of(";"));

    if (s.size() % 9) {
      LOG_ERROR("Could not parse touches array '" << str << "'");
      return;
    }

    try {
      for (unsigned i = 0; i < s.size(); i += 9) {
        result.push_back(Touch(asLongLong(s[i + 0]),
                               asInt(s[i + 1]), asInt(s[i + 2]),
                               asInt(s[i + 3]), asInt(s[i + 4]),
                               asInt(s[i + 5]), asInt(s[i + 6]),
                               asInt(s[i + 7]), asInt(s[i + 8])));
      }
    } catch (const std::exception& ee) {
      LOG_ERROR("Could not parse touches array '" << str << "'");
      return;
    }
  }
}

namespace Wt {

EventType WEvent::eventType() const
{
  if (!impl_.handler)
    return EventType::Other;

  return impl_.handler->session()->getEventType(*this);
}

Touch::Touch(long long identifier,
             int clientX, int clientY,
             int documentX, int documentY,
             int screenX, int screenY,
             int widgetX, int widgetY)
  : clientX_(clientX),
    clientY_(clientY),
    documentX_(documentX),
    documentY_(documentY),
    screenX_(screenX),
    screenY_(screenY),
    widgetX_(widgetX),
    widgetY_(widgetY),
    identifier_(identifier)
{ }

JavaScriptEvent::JavaScriptEvent()
{ }

void JavaScriptEvent::get(const WebRequest& request, const std::string& se, int maxArgs)
{
  std::string s = se;
  int seLength = se.length();

  type = getStringParameter(request, concat(s, seLength, "type"));
  boost::to_lower(type);

  clientX = parseIntParameter(request, concat(s, seLength, "clientX"), 0);
  clientY = parseIntParameter(request, concat(s, seLength, "clientY"), 0);
  documentX = parseIntParameter(request, concat(s, seLength, "documentX"), 0);
  documentY = parseIntParameter(request, concat(s, seLength, "documentY"), 0);
  screenX = parseIntParameter(request, concat(s, seLength, "screenX"), 0);
  screenY = parseIntParameter(request, concat(s, seLength, "screenY"), 0);
  widgetX = parseIntParameter(request, concat(s, seLength, "widgetX"), 0);
  widgetY = parseIntParameter(request, concat(s, seLength, "widgetY"), 0);
  dragDX = parseIntParameter(request, concat(s, seLength, "dragdX"), 0);
  dragDY = parseIntParameter(request, concat(s, seLength, "dragdY"), 0);
  wheelDelta = parseIntParameter(request, concat(s, seLength, "wheel"), 0);

  /*
  if (widgetX == 0 && widgetY == 0) {
    const int signalLength = 7 + se.length();
    const Http::ParameterMap& entries = request.getParameterMap();

    for (Http::ParameterMap::const_iterator i = entries.begin();
         i != entries.end(); ++i) {
      std::string name = i->first;

      if (name.substr(0, signalLength) == concat(s, seLength, "signal=") {
        std::string e = name.substr(name.length() - 2);
        if (e == ".x") {
          try {
            widgetX = Utils::stoi(i->second[0]);
          } catch (const std::exception& ee) {
          }
        } else if (e == ".y") {
          try {
            widgetY = Utils::stoi(i->second[0]);
          } catch (const std::exception& ee) {
          }
        }
      }
    }
  }
  */

  modifiers = KeyboardModifier::None;
  if (request.getParameter(concat(s, seLength, "altKey")) != nullptr)
    modifiers |= KeyboardModifier::Alt;

  if (request.getParameter(concat(s, seLength, "ctrlKey")) != nullptr)
    modifiers |= KeyboardModifier::Control;

  if (request.getParameter(concat(s, seLength, "shiftKey")) != nullptr)
    modifiers |= KeyboardModifier::Shift;

  if (request.getParameter(concat(s, seLength, "metaKey")) != nullptr)
    modifiers |= KeyboardModifier::Meta;

  keyCode = parseIntParameter(request, concat(s, seLength, "keyCode"), 0);
  charCode = parseIntParameter(request, concat(s, seLength, "charCode"), 0);
  key = getStringParameter(request, concat(s, seLength, "key"));

  button = parseIntParameter(request, concat(s, seLength, "button"), 0);

  scrollX = parseIntParameter(request, concat(s, seLength, "scrollX"), 0);
  scrollY = parseIntParameter(request, concat(s, seLength, "scrollY"), 0);
  viewportWidth = parseIntParameter(request, concat(s, seLength, "width"), 0);
  viewportHeight = parseIntParameter(request, concat(s, seLength, "height"), 0);

  response = getStringParameter(request, concat(s, seLength, "response"));

  int uean = parseIntParameter(request, concat(s, seLength, "an"), 0);

  int parameterCount = request.getParameterMap().size();
  if (parameterCount < uean) {
    LOG_ERROR("User event argument count (" << uean << ") exceeds parameter count (" << parameterCount << "). Using parameter count instead.");
    uean = parameterCount;
  }
  if (uean > maxArgs) {
    LOG_ERROR("User event argument count (" << uean << ") exceeds the expected argument count (" << maxArgs << "). Only the first " << maxArgs << " arguments will be used.");
    uean = maxArgs;
  }

  userEventArgs.clear();
  for (int i = 0; i < uean; ++i) {
    userEventArgs.push_back
      (getStringParameter(request, se + "a" + std::to_string(i)));
  }

  decodeTouches(getStringParameter(request, concat(s, seLength, "touches")),
                                   touches);
  decodeTouches(getStringParameter(request, concat(s, seLength, "ttouches")),
                                   targetTouches);
  decodeTouches(getStringParameter(request, concat(s, seLength, "ctouches")),
                                   changedTouches);
}

WMouseEvent::WMouseEvent()
{ }

WMouseEvent::WMouseEvent(const JavaScriptEvent& jsEvent)
  : jsEvent_(jsEvent)
{ }

MouseButton WMouseEvent::button() const
{
  switch (jsEvent_.button) {
  case 1: return MouseButton::Left;
  case 2: return MouseButton::Middle;
  case 4: return MouseButton::Right;
  default: return MouseButton::None;
  }
}

#ifdef WT_TARGET_JAVA
WMouseEvent WMouseEvent::templateEvent;
#endif // WT_TARGET_JAVA;

WKeyEvent::WKeyEvent()
{ }

WKeyEvent::WKeyEvent(const JavaScriptEvent& jsEvent)
  : jsEvent_(jsEvent)
{ }

#ifdef WT_TARGET_JAVA
WKeyEvent WKeyEvent::templateEvent;

extern Key keyFromValue(int key);
#endif // WT_TARGET_JAVA

Key WKeyEvent::key() const
{
  int key = jsEvent_.keyCode;

  if (key == 0)
    key = jsEvent_.charCode;

#ifndef WT_TARGET_JAVA
  if ((key >= 'A' && key <= 'Z')
      || (key >= '0' && key <= '9')
      || (key >= 16 && key <= 18) // modifiers
      || (key >= 33 && key <= 40) // cursor
      || (key >= 45 && key <= 46) // Ins, Del
      || (key >= 96 && key <= 123) // Num pad, F1-F12
      || (key >= 186 && key <= 192) // OEM keys 1/3
      || (key >= 219 && key <= 222)) // OEM keys 2/3
    return static_cast<Key>(key);
  switch (key)
  {
    case   8: // Backspace
    case   9: // Tab
    case  12: // Clear
    case  13: // Enter
    case  19: // Pause
    case  27: // Escape
    case  32: // Space
    case  91: // Meta
    case  93: // ContextMenu
    case 226: // OEM keys 3/3
      return static_cast<Key>(key);

    // Chromium
    case  92:  return Key::Meta; // right Windows key

    // Firefox
    case  59:  return Key::OemSemicolon;
    case  60:  return Key::OemBackslash;
    case  63:  return Key::OemOpenBrackets;
    case 160:  return Key::OemPipe;
    case 163:  return Key::OemQuestion;
    case 171:  return Key::OemPlus;
    case 173:  return Key::OemMinus;

    default:   return Key::Unknown;
  }
#else // WT_TARGET_JAVA
  return keyFromValue(key);
#endif // WT_TARGET_JAVA

}

std::string WKeyEvent::keyValue() const
{
  return jsEvent_.key;
}

int WKeyEvent::charCode() const
{
  return jsEvent_.charCode;
}

#ifndef WT_TARGET_JAVA
WString WKeyEvent::text() const
{
  int c = charCode();
  if (c != 0) {
    char buf[10]; // 4 is enough
    char *ptr = buf;
    try {
      Wt::rapidxml::xml_document<>::insert_coded_character<0>(ptr, charCode());
    } catch (Wt::rapidxml::parse_error& e) {
      LOG_ERROR("charcode: " << e.what());
      return WString();
    }
    return WString::fromUTF8(std::string(buf, ptr));
  } else
    return WString();
}
#else // WT_TARGET_JAVA
std::string WKeyEvent::text() const
{
  return std::string() + (char)charCode();
}
#endif // WT_TARGET_JAVA

WDropEvent::WDropEvent(WObject *source, const std::string& mimeType,
                       const WMouseEvent& mouseEvent)
  : dropSource_(source),
    dropMimeType_(mimeType),
#ifndef WT_TARGET_JAVA
    mouseEvent_(new WMouseEvent(mouseEvent)),
#else
    mouseEvent_(&mouseEvent),
#endif
    touchEvent_(nullptr)
{ }

WDropEvent::WDropEvent(WObject *source, const std::string& mimeType,
                       const WTouchEvent& touchEvent)
  : dropSource_(source),
    dropMimeType_(mimeType),
    mouseEvent_(nullptr),
#ifndef WT_TARGET_JAVA
    touchEvent_(new WTouchEvent(touchEvent))
#else
    touchEvent_(&touchEvent)
#endif
{ }

#ifndef WT_TARGET_JAVA
WDropEvent::WDropEvent(const WDropEvent &other)
  : dropSource_(other.dropSource_),
    dropMimeType_(other.dropMimeType_),
    mouseEvent_(other.mouseEvent_ ? new WMouseEvent(*other.mouseEvent_) : nullptr),
    touchEvent_(other.touchEvent_ ? new WTouchEvent(*other.touchEvent_) : nullptr)
{ }

WDropEvent &WDropEvent::operator=(const WDropEvent &other)
{
  if (this != &other) {
    dropSource_ = other.dropSource_;
    dropMimeType_ = other.dropMimeType_;
    mouseEvent_.reset(other.mouseEvent_ ? new WMouseEvent(*other.mouseEvent_) : nullptr);
    touchEvent_.reset(other.touchEvent_ ? new WTouchEvent(*other.touchEvent_) : nullptr);
  }

  return *this;
}
#endif

WScrollEvent::WScrollEvent()
{ }

WScrollEvent::WScrollEvent(const JavaScriptEvent& jsEvent)
  : jsEvent_(jsEvent)
{ }

#ifdef WT_TARGET_JAVA
WScrollEvent WScrollEvent::templateEvent;
#endif // WT_TARGET_JAVA

WTouchEvent::WTouchEvent()
{ }

WTouchEvent::WTouchEvent(const JavaScriptEvent& jsEvent)
  : jsEvent_(jsEvent)
{ }

#ifdef WT_TARGET_JAVA
WTouchEvent WTouchEvent::templateEvent;
#endif // WT_TARGET_JAVA;

WGestureEvent::WGestureEvent()
{ }

WGestureEvent::WGestureEvent(const JavaScriptEvent& jsEvent)
  : jsEvent_(jsEvent)
{ }

#ifdef WT_TARGET_JAVA
WGestureEvent WGestureEvent::templateEvent;
#endif // WT_TARGET_JAVA;

}
