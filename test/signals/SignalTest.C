// This may look like C code, but it's really -*- C++ -*-
/*
 * Copyright (C) 2016 Emweb bv, Herent, Belgium.
 *
 * See the LICENSE file for terms of use.
 */
#include <boost/test/unit_test.hpp>

#include <Wt/Test/WTestEnvironment.h>
#include <Wt/WApplication.h>
#include <Wt/WContainerWidget.h>
#include <Wt/WJavaScript.h>
#include <Wt/WObject.h>
#include <Wt/WSignal.h>
#include <Wt/WSslInfo.h>

#include "web/CgiParser.h"
#include "web/WebSession.h"

#include <iostream>
#include <functional>
#include <sstream>

namespace {

class SignalRequest : public Wt::WebResponse
{
public:
  void flush(ResponseState, const WriteCallback&) override { }
  bool supportsTransferWebSocketResourceSocket() override { return false; }
  std::istream& in() override { return input; }
  std::ostream& out() override { return output; }
  std::ostream& err() override { return errors; }
  void setRedirect(const std::string&) override { }
  void setStatus(int status) override { status_ = status; }
  int status() override { return status_; }
  void setContentType(const std::string&) override { }
  void setContentLength(std::int64_t) override { }
  void addHeader(const std::string&, const std::string&) override { }
  void insertHeader(const std::string&, const std::string&) override { }
  const char *envValue(const char *) const override { return nullptr; }
  const std::string& serverName() const override { return empty_; }
  const std::string& serverPort() const override { return empty_; }
  const std::string& scriptName() const override { return empty_; }
  const char *requestMethod() const override { return "POST"; }
  const std::string& queryString() const override { return empty_; }
  const std::string& pathInfo() const override { return empty_; }
  const std::string& remoteAddr() const override { return empty_; }
  const char *urlScheme() const override { return "http"; }
  const char *headerValue(const char *) const override { return nullptr; }
  std::vector<Wt::Http::Message::Header> headers() const override { return {}; }
  std::unique_ptr<Wt::WSslInfo> sslInfo(const Wt::Configuration&) const override { return nullptr; }
  const char *contentType() const override { return "application/x-www-form-urlencoded"; }
  std::int64_t contentLength() const override { return length; }

  std::istringstream input;
  std::ostringstream output, errors;
  std::int64_t length = 0;

private:
  const std::string empty_;
  int status_ = 200;
};

}

BOOST_AUTO_TEST_CASE( javascript_signal_can_outlive_its_widget )
{
  Wt::Test::WTestEnvironment environment;
  Wt::WApplication app(environment);

  auto widget = std::make_unique<Wt::WContainerWidget>();
  Wt::JSignal<> signal(widget.get(), "changed");
  signal.connect([] { });

  BOOST_REQUIRE(signal.isExposedSignal());

  widget.reset();

  BOOST_CHECK(signal.owner() == nullptr);
  BOOST_CHECK(!signal.isExposedSignal());
  BOOST_CHECK(signal.createCall({}).empty());
}

BOOST_AUTO_TEST_CASE( notify_ignores_javascript_signal_after_widget_destruction )
{
  SignalRequest firstRequest, staleRequest;
  Wt::Test::WTestEnvironment environment;
  Wt::WApplication app(environment);

  auto *widget = app.root()->addNew<Wt::WContainerWidget>();
  const auto widgetId = widget->id();
  int calls = 0;
  // Enable stateless slot learning so the renderer inspects the signal's owner.
  Wt::JSignal<> signal(widget, "changed", true);
  signal.connect([&calls, widget] {
    if (++calls == 1)
      widget->removeFromParent().reset();
  });

  BOOST_REQUIRE(signal.isExposedSignal());

  auto *handler = Wt::WebSession::Handler::instance();
  auto *session = handler->session();
  session->setLoaded();

  // Simulate a notify call, with a JS update
  // We parse the incoming request, and then pass that on as a WEvent
  auto notify = [&](SignalRequest& request, unsigned ackId) {
    const std::string body = "request=jsupdate&signal=user&id=" + widgetId + "&name=changed&an=0&ackId=" + std::to_string(ackId);
    request.input.str(body);
    request.length = static_cast<std::int64_t>(body.size());

    Wt::CgiParser parser{1024, 1024};
    parser.parse(request, Wt::CgiParser::ReadDefault);

    request.setResponseType(Wt::WebResponse::ResponseType::Update);
    handler->setRequest(&request, &request);
    session->externalNotify(Wt::WEvent::Impl(handler));

    BOOST_REQUIRE_EQUAL(request.status(), 200);
    BOOST_REQUIRE(request.output.str().find("._p_.response(") != std::string::npos);
  };

  // The first update renders after the slot has destroyed the signal's widget.
  notify(firstRequest, 0);
  BOOST_REQUIRE_EQUAL(calls, 1);
  // The widget will have destructed itself.
  BOOST_CHECK(signal.owner() == nullptr);

  notify(staleRequest, 1);
  BOOST_CHECK_EQUAL(calls, 1);
  BOOST_CHECK(signal.owner() == nullptr);
}

BOOST_AUTO_TEST_CASE( test_signals1 )
{
  Wt::Signal<> signal;

  bool success = false;

  signal.connect(std::bind([&](){
    success = true;
  }));

  signal();

  BOOST_REQUIRE(success);
}

BOOST_AUTO_TEST_CASE( test_signals2 )
{
  Wt::Signals::connection connection;

  {
    Wt::Signal<> signal;
    connection = signal.connect([](){
      std::cout << "What this does does not matter" << std::endl;
    });
  }

  Wt::Signal<> signal2;
  signal2.connect([](){
    std::cout << "What this does also does not matter" << std::endl;
  });

  // signal2 will normally take the memory location of signal
  // If the connection ring is incorrectly implemented, this could
  // cause the check below to fail. In that case, valgrind will also
  // detect an invalid read.

  BOOST_REQUIRE(!connection.isConnected());

  connection.disconnect();

  BOOST_REQUIRE(!connection.isConnected());
}

BOOST_AUTO_TEST_CASE( test_signals3 )
{
  Wt::Signal<> signal;

  bool executed = false;

  auto connection = signal.connect([&](){
    executed = true;
  });

  Wt::Signals::connection connectionCopy = connection;

  BOOST_REQUIRE(connection.isConnected());
  BOOST_REQUIRE(connectionCopy.isConnected());
  BOOST_REQUIRE(signal.isConnected());

  signal();

  BOOST_REQUIRE(executed);

  connectionCopy.disconnect();

  BOOST_REQUIRE(!connection.isConnected());
  BOOST_REQUIRE(!connectionCopy.isConnected());
  BOOST_REQUIRE(!signal.isConnected());

  executed = false;

  signal();

  BOOST_REQUIRE(!executed);
}

BOOST_AUTO_TEST_CASE( test_signals4 )
{
  Wt::Signal<> signal;
  Wt::Signals::connection connection;

  connection = signal.connect([&](){
    connection.disconnect();
  });

  signal();

  BOOST_REQUIRE(!signal.isConnected());
  BOOST_REQUIRE(!connection.isConnected());
}

class DeleteMe : public Wt::WObject
{
public:
  Wt::Signal<> signal;
  void doDelete() {
    delete this;
  }
};

BOOST_AUTO_TEST_CASE( test_signals5 )
{
  auto dm = new DeleteMe();

  bool before = false;
  bool after = false;

  Wt::Signal<> signal;
  signal.connect([&](){
    before = true;
  });
  auto connection = signal.connect(dm, &DeleteMe::doDelete);
  signal.connect([&](){
    after = true;
  });

  signal();

  BOOST_REQUIRE(signal.isConnected());
  BOOST_REQUIRE(before);
  BOOST_REQUIRE(after);
  BOOST_REQUIRE(!connection.isConnected());

  before = false;
  after = false;

  signal();

  BOOST_REQUIRE(before);
  BOOST_REQUIRE(after);
}

BOOST_AUTO_TEST_CASE( test_signals6 )
{
  auto dm = new DeleteMe();

  bool before = false;
  bool after = false;

  auto conn1 = dm->signal.connect([&](){
    before = true;
  });
  auto conn2 = dm->signal.connect([dm](){
    delete dm;
  });
  auto conn3 = dm->signal.connect([&](){
    after = true;
  });

  dm->signal();

  BOOST_REQUIRE(before);
  BOOST_REQUIRE(after);
  BOOST_REQUIRE(!conn1.isConnected());
  BOOST_REQUIRE(!conn2.isConnected());
  BOOST_REQUIRE(!conn3.isConnected());
}

BOOST_AUTO_TEST_CASE( test_signals7 )
{
  auto dm = new DeleteMe();

  bool before = false;
  bool after = false;

  auto conn1 = dm->signal.connect([&](){
    before = true;
  });
  auto conn2 = dm->signal.connect(dm, &DeleteMe::doDelete);
  auto conn3 = dm->signal.connect([&](){
    after = true;
  });

  dm->signal();

  BOOST_REQUIRE(before);
  BOOST_REQUIRE(after);
  BOOST_REQUIRE(!conn1.isConnected());
  BOOST_REQUIRE(!conn2.isConnected());
  BOOST_REQUIRE(!conn3.isConnected());
}

BOOST_AUTO_TEST_CASE( test_signals8 )
{
  int before = 0;
  int after = 0;
  int i = 0;

  auto dm = new DeleteMe();

  dm->signal.connect([&](){
    ++before;
  });
  dm->signal.connect([&,dm](){
    ++i;
    if (i == 1) {
      dm->signal();
    } else if (i == 2) {
      delete dm;
    }
  });
  dm->signal.connect([&](){
    ++after;
  });

  dm->signal();

  BOOST_REQUIRE(before == 2);
  BOOST_REQUIRE(after == 2);
  BOOST_REQUIRE(i == 2);
}

// This test should not leak
BOOST_AUTO_TEST_CASE( test_signals9 )
{
  Wt::Signal<> signal;

  signal.connect([](){
    throw 4;
  });

  try {
    signal();
  } catch (int i) {
    BOOST_REQUIRE(i == 4);
  }
}

BOOST_AUTO_TEST_CASE( test_signals10 )
{
  int i = 0;

  Wt::Signal<> signal;
  signal.connect([&i,&signal]{
    signal.connect([&i]{
      ++i;
    });
  });

  signal();
  BOOST_REQUIRE(i == 0); // Still one (++i is a slot once)
  signal();
  BOOST_REQUIRE(i == 1); // ++i called once, ++i is a slot twice now
  signal();
  BOOST_REQUIRE(i == 3); // ++i called twice. ++i is a slot three times
}

BOOST_AUTO_TEST_CASE( test_signals11 )
{
  int i = 0;

  Wt::Signal<> signal;
  signal.connect([&i,&signal]{
    ++i;
    signal.connect([&i]{
      ++i;
    });
    if (i == 1)
      signal();
  });

  signal();
  // Sequence of events:
  // - ++i is called (-> i == 1)
  // - ++i slot is connected (once now)
  // - i == 1, so signal is emitted again
  //   - ++i is called (-> i == 2)
  //   - ++i slot is connected (twice now)
  //   - i != 1, so signal is NOT emitted again
  //   - first ++i slot is executed (-> i == 3)
  BOOST_REQUIRE_EQUAL(i, 3);
  i = 0;
  signal();
  // Sequence of events:
  // - ++i is called (-> i == 1)
  // - ++i slot is connected (three times now)
  // - i == 1, so signal is emitted again
  //   - ++i is called (-> i == 2)
  //   - ++i slot is connected (four times now)
  //   - i != 1, so signal is NOT emitted again
  //   - first i++ slot is executed (-> i == 3)
  //   - second i++ slot is executed (-> i == 4)
  //   - third i++ slot is executed (-> i == 5)
  // - first i++ slot is executed (-> i == 6)
  // - second i++ slot is executed (-> i == 7)
  BOOST_REQUIRE_EQUAL(i, 7);
}

BOOST_AUTO_TEST_CASE( test_signals12 )
{
  // Test self-assignment
  int i = 0;
  Wt::Signal<> signal;
  Wt::Signals::connection conn = signal.connect([&i]{ ++i; });
  BOOST_REQUIRE(conn.isConnected());
  signal();
  BOOST_REQUIRE_EQUAL(i, 1);

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wself-assign-overloaded"
#endif

  conn = conn;

#ifdef __clang__
#pragma clang diagnostic pop
#endif

  BOOST_REQUIRE(conn.isConnected());

  signal();
  BOOST_REQUIRE_EQUAL(i, 2);
}

BOOST_AUTO_TEST_CASE( test_signals13 )
{
  // Test moved from state
  // Moved from state should be equivalent to default-constructed state
  Wt::Signal<> signal;
  Wt::Signals::connection conn = signal.connect([]{});
  BOOST_REQUIRE(conn.isConnected());
  Wt::Signals::connection conn2 = std::move(conn);
  BOOST_REQUIRE(!conn.isConnected());
  BOOST_REQUIRE(conn2.isConnected());
  conn = std::move(conn2);
  BOOST_REQUIRE(conn.isConnected());
  BOOST_REQUIRE(!conn2.isConnected());
}

BOOST_AUTO_TEST_CASE( test_signals14 )
{
  struct movable_bool_ref {
    movable_bool_ref(bool &b) noexcept
      : b_{&b}
    { }

    ~movable_bool_ref() noexcept
    {
      if (b_)
        *b_ = true;
    }

    movable_bool_ref(const movable_bool_ref& other) noexcept
      : b_{nullptr}
    {
      *this = other;
    }

    movable_bool_ref& operator=(const movable_bool_ref& other) noexcept
    {
      if (this == &other)
        return *this;

      b_ = other.b_;
      other.b_ = nullptr;

      return *this;
    }

    movable_bool_ref(movable_bool_ref&& other) noexcept
      : b_{nullptr}
    {
      *this = std::move(other);
    }

    movable_bool_ref& operator=(movable_bool_ref&& other) noexcept
    {
      if (this == &other)
        return *this;

      b_ = other.b_;
      other.b_ = nullptr;

      return *this;
    }

    mutable bool *b_;
  };

  Wt::Signal<> signal;
  Wt::Signals::connection conn;
  bool destroyed = false;

  conn = signal.connect([&conn, r = movable_bool_ref{destroyed}](){
    conn.disconnect();
  });

  BOOST_REQUIRE(!destroyed);
  BOOST_REQUIRE(signal.isConnected());

  signal();

  BOOST_REQUIRE(destroyed);
  BOOST_REQUIRE(!signal.isConnected());
}

BOOST_AUTO_TEST_CASE( test_signals15 )
{
  Wt::Signal<std::string> signal;

  signal.connect([](const std::string &s) {
    BOOST_REQUIRE(s == "Hello");
  });

  signal.connect([](const std::string &s) {
    BOOST_REQUIRE(s == "Hello");
  });

  signal.emit(std::string("Hello"));
}

BOOST_AUTO_TEST_CASE( test_signals16 )
{
  Wt::Signal<const std::string &> signal;

  signal.connect([](const std::string &s) {
    BOOST_REQUIRE(s == "Hello");
  });

  signal.connect([](const std::string &s) {
    BOOST_REQUIRE(s == "Hello");
  });

  signal.emit(std::string("Hello"));
}
