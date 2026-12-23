/*
 * Copyright (C) 2011 Emweb bv, Herent, Belgium.
 *
 * See the LICENSE file for terms of use.
 */
#include <Wt/WConfig.h>

#include <boost/test/unit_test.hpp>

#include <Wt/WApplication.h>
#include <Wt/WConfig.h>
#include <Wt/WContainerWidget.h>
#include <Wt/WJavaScript.h>
#include <Wt/WLink.h>
#include <Wt/WResource.h>
#include <Wt/WServer.h>
#include <Wt/WIOService.h>
#include <Wt/Http/Client.h>
#include <Wt/Http/Response.h>
#include <Wt/Http/ResponseContinuation.h>
#include <Wt/Http/Request.h>

#include <web/Configuration.h>

#include "Wt/cpp17/filesystem.hpp"

#include <chrono>
#include <condition_variable>
#include <fstream>
#include <future>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

using namespace Wt;

namespace {

  enum class TestType {
    Simple,
    Continuation,
    ClientAddress,
    Exception,
  };

  constexpr auto SimulatedWorkTime = std::chrono::milliseconds{500};

  class TestResource : public WResource
  {
  public:
    TestResource()
      : delaySendingBody_(false),
        haveEverMoreData_(false),
        haveRandomMoreData_(false),
        simulateWork_(false),
        aborted_(0)
    { }

    virtual ~TestResource() {
      beingDeleted();
    }

    void setType(const TestType type) {
      type_ = type;
    }

    void delaySendingBody() {
      delaySendingBody_ = true;
    }

    void haveEverMoreData() {
      haveEverMoreData_ = true;
    }

    void haveRandomMoreData() {
      haveRandomMoreData_ = true;
    }

    int abortedCount() const {
      return aborted_;
    }

    void simulateWork() {
      simulateWork_ = true;
    }

    virtual void handleRequest(const Http::Request& request,
                               Http::Response& response) override
    {
      if (simulateWork_) {
        std::this_thread::sleep_for(SimulatedWorkTime);
      }

      switch (type_) {
      case TestType::Simple:
        return handleSimple(request, response);
      case TestType::Continuation:
        return handleWithContinuation(request, response);
      case TestType::ClientAddress:
        return handleClientAddress(request, response);
      case TestType::Exception:
        throw Wt::WException("Test exception");
      }
    }

    virtual void handleAbort(WT_MAYBE_UNUSED const Http::Request& request) override
    {
      ++aborted_;
    }

  private:
    bool delaySendingBody_;
    bool haveEverMoreData_;
    bool haveRandomMoreData_;
    bool simulateWork_;
    int aborted_;
    TestType type_ = TestType::Simple;

    void handleSimple(WT_MAYBE_UNUSED const Http::Request& request,
                      Http::Response& response)
    {
      response.setStatus(200);
      response.out() << "Hello";
    }

    void handleClientAddress(const Http::Request& request,
                             Http::Response &response)
    {
      response.setStatus(200);
      response.out() << request.clientAddress();
    }

    void handleWithContinuation(const Http::Request& request,
                                Http::Response& response)
    {
      if (request.continuation()) {
        response.out() << "Hello";
        if (haveEverMoreData_ ||
            (haveRandomMoreData_ && (rand() % 10 != 0)))
          response.createContinuation();
      } else {
        response.setStatus(200);
        Http::ResponseContinuation *c = response.createContinuation();
        if (delaySendingBody_)
          c->waitForMoreData();
      }
    }
  };

  class Server : public WServer
  {
  public:
    Server() {
      int argc = 7;
      const char *argv[]
        = { "test",
            "--http-address", "127.0.0.1",
            "--http-port", "0",
            "--docroot", "."
          };
      setServerConfiguration(argc, (char **)argv);
      resource_ = std::make_shared<TestResource>();
      addResource(resource_, "/test");
    }

    std::string address()
    {
      return "127.0.0.1:" + std::to_string(httpPort());
    }

    TestResource& resource() { return *resource_; }

  private:
    std::shared_ptr<TestResource> resource_;
  };

  class Client : public Wt::WObject {
  public:
    Client()
      : done_(true),
        abortAfterHeaders_(false)
    {
      impl_.done().connect(this, &Client::onDone);
      impl_.headersReceived().connect(this, &Client::onHeadersReceived);
      impl_.bodyDataReceived().connect(this, &Client::onDataReceived);
    }

    bool get(const std::string &url)
    {
      done_ = false;
      return impl_.get(url);
    }

    bool get(const std::string &url,
             const std::vector<Http::Message::Header> &headers)
    {
      done_ = false;
      return impl_.get(url, headers);
    }

    bool post(const std::string &url,
              const Http::Message &message)
    {
      done_ = false;
      return impl_.post(url, message);
    }

    void abort()
    {
      impl_.abort();
    }

    void abortAfterHeaders()
    {
      abortAfterHeaders_ = true;
    }

    void waitDone()
    {
      std::unique_lock<std::mutex> guard(doneMutex_);

      while (!done_)
        doneCondition_.wait(guard);
    }

    bool isDone()
    {
      std::unique_lock<std::mutex> guard(doneMutex_);

      return done_;
    }

    void onDone(Wt::AsioWrapper::error_code err, const Http::Message& m)
    {
      std::unique_lock<std::mutex> guard(doneMutex_);

      err_ = err;
      message_ = m;

      done_ = true;
      doneCondition_.notify_one();
    }

    void onHeadersReceived(WT_MAYBE_UNUSED const Http::Message& m)
    {
      if (abortAfterHeaders_)
        abort();
    }

    void onDataReceived(WT_MAYBE_UNUSED const std::string& d)
    {
    }

    Wt::AsioWrapper::error_code err() { return err_; }
    const Http::Message& message() { return message_; }

  private:
    Http::Client impl_;
    bool done_;
    bool abortAfterHeaders_;
    std::condition_variable doneCondition_;
    std::mutex doneMutex_;

    Wt::AsioWrapper::error_code err_;
    Http::Message message_;
  };

}

BOOST_AUTO_TEST_CASE( http_client_server_test1 )
{
  Server server;

  if (server.start()) {
    Client client;
    client.get("http://" + server.address() + "/test");
    client.waitDone();

    BOOST_REQUIRE(!client.err());
    BOOST_REQUIRE(client.message().status() == 200);
    BOOST_REQUIRE(client.message().body() == "Hello");
  }
}

BOOST_AUTO_TEST_CASE( http_client_server_test2 )
{
  Server server;

  server.resource().setType(TestType::Continuation);

  if (server.start()) {
    Client client;
    client.get("http://" + server.address() + "/test");
    client.waitDone();

    BOOST_REQUIRE(!client.err());
    BOOST_REQUIRE(client.message().status() == 200);
    BOOST_REQUIRE(client.message().body() == "Hello");
  }
}

BOOST_AUTO_TEST_CASE( http_client_server_test3 )
{
  Server server;

  server.resource().setType(TestType::Continuation);
  server.resource().delaySendingBody();
  server.resource().haveEverMoreData();

  if (server.start()) {
    Client client;
    client.abortAfterHeaders();
    client.get("http://" + server.address() + "/test");
    client.waitDone();

    BOOST_REQUIRE(client.err() == Wt::AsioWrapper::asio::error::bad_descriptor ||
                  client.err() == Wt::AsioWrapper::asio::error::operation_aborted);
  }

  server.resource().haveMoreData();
  std::this_thread::sleep_for(std::chrono::milliseconds{50});
  BOOST_REQUIRE(server.resource().abortedCount() == 1);
}

BOOST_AUTO_TEST_CASE( http_client_server_test4 )
{
  Server server;

  server.resource().setType(TestType::Continuation);
  server.resource().delaySendingBody();
  server.resource().haveRandomMoreData();

  if (server.start()) {
    std::vector<Client *> clients;

    for (unsigned i = 0; i < 1000; ++i) {
      Client *client = new Client();
      client->get("http://" + server.address() + "/test");
      clients.push_back(client);
    }

    for (;;) {
      bool alldone = true;

      for (unsigned i = 0; i < clients.size(); ++i) {
        if (!clients[i]->isDone()) {
          if (i % 100 == 0) {
            clients[i]->abort();
          }
          alldone = false;
          break;
        }
      }

      if (!alldone)
        server.resource().haveMoreData();
      else
        break;
    }

    for (unsigned i = 0; i < 1000; ++i) {
      clients[i]->waitDone();
      delete clients[i];
    }
  }
}

BOOST_AUTO_TEST_CASE( http_client_server_test5 )
{
  Server server;
  server.resource().setType(TestType::Continuation);
  server.resource().delaySendingBody();

  Http::Message msg;
  msg.addHeader("connection", "keep-alive");

  if (server.start()) {
    Client client;

    for (int i = 0; i < 1000; ++i) {
      client.post("http://" + server.address() + "/test", msg);

      std::this_thread::sleep_for(std::chrono::milliseconds(i == 0 ? 500 : 100));
      server.resource().haveMoreData();

      client.waitDone();
    }
  }
}

BOOST_AUTO_TEST_CASE( http_client_server_test_incomplete_post_request_closed )
{
  Server server;
  server.resource().setType(TestType::Continuation);
  server.resource().delaySendingBody();

  Http::Message msg;
  msg.addHeader("Content-Type", "application/json");
  msg.addHeader("Content-Length", "36");
  msg.addBodyText("{\"name\": \"fuzz\", \"value\": \"test\"}");

  BOOST_REQUIRE(server.start());

  for (int i = 0; i < 10; ++i) {
    Client client;
    client.post("http://" + server.address() + "/api/data", msg);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    client.abort();
    client.waitDone();
  }
}

// Reserved example IP ranges:
// - 192.0.2.0/24
// - 198.51.100.0/24
// - 203.0.113.0/24
// - 2001:db8::/32

BOOST_AUTO_TEST_CASE( http_client_address_not_behind_reverse_proxy )
{
  Server server;
  server.resource().setType(TestType::ClientAddress);

  if (server.start()) {
    Client client;

    std::vector<Http::Message::Header> headers {
            {"X-Forwarded-For", "198.51.100.1"},
            {"Client-IP", "203.0.113.1"}
    };

    client.get("http://" + server.address() + "/test", headers);
    client.waitDone();

    BOOST_REQUIRE(!client.err());
    BOOST_REQUIRE(client.message().status() == 200);

    // Client-IP and X-Forwarded-For headers are ignored if not behind reverse proxy
    BOOST_REQUIRE(client.message().body() == "127.0.0.1");
  }
}

BOOST_AUTO_TEST_CASE( http_client_address_client_ip )
{
  Server server;
  server.resource().setType(TestType::ClientAddress);
  server.configuration().setBehindReverseProxy(true);

  if (server.start()) {
    Client client;

    std::vector<Http::Message::Header> headers {
            {"X-Forwarded-For", "198.51.100.1"},
            {"Client-IP", "203.0.113.1"}
    };

    client.get("http://" + server.address() + "/test", headers);
    client.waitDone();

    BOOST_REQUIRE(!client.err());
    BOOST_REQUIRE(client.message().status() == 200);

    // Should get IP address from Client-IP
    BOOST_REQUIRE(client.message().body() == "203.0.113.1");
  }
}

BOOST_AUTO_TEST_CASE( http_client_address_forwarded_for )
{
  Server server;
  server.resource().setType(TestType::ClientAddress);
  server.configuration().setOriginalIPHeader("X-Forwarded-For");
  server.configuration().setTrustedProxies({
                                             Configuration::Network::fromString("127.0.0.1"),
                                           });

  if (server.start()) {
    Client client;

    std::vector<Http::Message::Header> headers {
            {"X-Forwarded-For", "198.51.100.1"},
            {"Client-IP", "203.0.113.1"}
    };

    client.get("http://" + server.address() + "/test", headers);
    client.waitDone();

    BOOST_REQUIRE(!client.err());
    BOOST_REQUIRE(client.message().status() == 200);

    // Should get IP address from X-Forwarded-For
    BOOST_REQUIRE(client.message().body() == "198.51.100.1");
  }
}

BOOST_AUTO_TEST_CASE( http_multiple_proxies )
{
  Server server;
  server.resource().setType(TestType::ClientAddress);
  server.configuration().setTrustedProxies({
                                                   Configuration::Network::fromString("127.0.0.1"),
                                                   Configuration::Network::fromString("198.51.100.0/24")
                                           });

  if (server.start()) {
    Client client;

    std::vector<Http::Message::Header> headers {
            {"X-Forwarded-For", "192.0.2.1, 203.0.113.1, 198.51.100.1"},
    };

    client.get("http://" + server.address() + "/test", headers);
    client.waitDone();

    BOOST_REQUIRE(!client.err());
    BOOST_REQUIRE(client.message().status() == 200);

    // Should get IP address from X-Forwarded-For
    BOOST_REQUIRE(client.message().body() == "203.0.113.1");
  }
}


BOOST_AUTO_TEST_CASE( http_multiple_proxies2 )
{
  Server server;
  server.resource().setType(TestType::ClientAddress);
  server.configuration().setTrustedProxies({
                                                   Configuration::Network::fromString("127.0.0.1"),
                                                   Configuration::Network::fromString("198.51.100.0/24"),
                                                   Configuration::Network::fromString("203.0.113.0/24")
                                           });

  if (server.start()) {
    Client client;

    std::vector<Http::Message::Header> headers {
            {"X-Forwarded-For", "192.0.2.1, 203.0.113.1, 198.51.100.1"},
    };

    client.get("http://" + server.address() + "/test", headers);
    client.waitDone();

    BOOST_REQUIRE(!client.err());
    BOOST_REQUIRE(client.message().status() == 200);

    // Should get IP address from X-Forwarded-For
    BOOST_REQUIRE(client.message().body() == "192.0.2.1");
  }
}


BOOST_AUTO_TEST_CASE( http_client_address_forward_for_includes_us_on_subnet )
{
  Server server;
  server.resource().setType(TestType::ClientAddress);
  server.configuration().setTrustedProxies({
                                                   Configuration::Network::fromString("127.0.0.0/8"),
                                                   Configuration::Network::fromString("198.51.100.0/24"),
                                                   Configuration::Network::fromString("203.0.113.0/24")
                                           });

  if (server.start()) {
    Client client;

    std::vector<Http::Message::Header> headers {
            {"X-Forwarded-For", "127.0.0.10, 203.0.113.1, 198.51.100.1"},
    };

    client.get("http://" + server.address() + "/test", headers);
    client.waitDone();

    BOOST_REQUIRE(!client.err());
    BOOST_REQUIRE(client.message().status() == 200);

    // Should get IP address from X-Forwarded-For
    BOOST_REQUIRE(client.message().body() == "127.0.0.10");
  }
}

BOOST_AUTO_TEST_CASE( resource_link_after_session_id_change )
{
  Server server;
  server.configuration().setBootstrapMethod(Configuration::Progressive);

  WApplication *app = nullptr;
  server.addEntryPoint(EntryPointType::Application,
                       [&app] (const WEnvironment& env) {
                         auto application = std::make_unique<WApplication>(env);
                         app = application.get();
                         return application;
                       });
  BOOST_REQUIRE(server.start());

  // Complete the initial render so session ID rotation is enabled.
  Client client;
  BOOST_REQUIRE(client.get("http://" + server.address()));
  client.waitDone();
  BOOST_REQUIRE(!client.err());
  BOOST_REQUIRE_EQUAL(client.message().status(), 200);
  BOOST_REQUIRE(app);

  WApplication::UpdateLock lock(app);
  BOOST_REQUIRE(lock);

  auto resource = std::make_shared<TestResource>();
  WLink link(resource);
  const std::string oldSessionId = app->session()->weakSessionId();
  const std::string oldUrl = link.url();
  BOOST_REQUIRE(oldUrl.find("wtd=" + oldSessionId) != std::string::npos);

  int changeCount = 0;
  resource->dataChanged().connect([&changeCount] { ++changeCount; });

  app->changeSessionId();

  const std::string newSessionId = app->session()->weakSessionId();
  BOOST_REQUIRE_NE(newSessionId, oldSessionId);
  BOOST_CHECK_NE(link.url(), oldUrl);
  BOOST_CHECK(link.url().find("wtd=" + newSessionId) != std::string::npos);
  BOOST_CHECK(link.url().find("wtd=" + oldSessionId) == std::string::npos);
  BOOST_CHECK_EQUAL(changeCount, 1);
}

BOOST_AUTO_TEST_CASE( resource_deleted_after_session_id_change )
{
  Server server;
  server.configuration().setBootstrapMethod(Configuration::Progressive);

  WApplication *app = nullptr;
  server.addEntryPoint(EntryPointType::Application,
                       [&app] (const WEnvironment& env) {
                         auto application = std::make_unique<WApplication>(env);
                         app = application.get();
                         return application;
                       });
  BOOST_REQUIRE(server.start());

  // Complete the initial render so session ID rotation is enabled.
  Client client;
  BOOST_REQUIRE(client.get("http://" + server.address()));
  client.waitDone();
  BOOST_REQUIRE(!client.err());
  BOOST_REQUIRE_EQUAL(client.message().status(), 200);
  BOOST_REQUIRE(app);

  WApplication::UpdateLock lock(app);
  BOOST_REQUIRE(lock);

  // A change callback may destroy another exposed resource.
  auto first = std::make_unique<TestResource>();
  auto second = std::make_unique<TestResource>();
  first->url();
  second->url();

  int deletionCount = 0;
  first->dataChanged().connect([&second, &deletionCount] {
    second.reset();
    ++deletionCount;
  });
  second->dataChanged().connect([&first, &deletionCount] {
    first.reset();
    ++deletionCount;
  });

  app->changeSessionId();

  BOOST_CHECK_EQUAL(deletionCount, 1);
  BOOST_CHECK(static_cast<bool>(first) != static_cast<bool>(second));
}

BOOST_AUTO_TEST_CASE( resource_invalid_after_changed )
{
  Server server;
  server.configuration().setBootstrapMethod(Configuration::Progressive);

  WApplication *app = nullptr;
  server.addEntryPoint(EntryPointType::Application,
                       [&app] (const WEnvironment& env) {
                         auto app_ = std::make_unique<WApplication>(env);
                         app = app_.get();
                         return app_;
                       });
  if (server.start()) {
    // create application
    Client client;
    client.get("http://" + server.address());
    client.waitDone();

    // do resource test
    std::shared_ptr<WResource> resource;
    {
      WApplication::UpdateLock lock(app);
      resource = std::make_shared<TestResource>();
      resource->generateUrl();
    }

    std::string resourceUrl = "http://" + server.address() + "/" + resource->url();

    Client client1;
    client1.get(resourceUrl);
    client1.waitDone();

    BOOST_REQUIRE(!client1.err());
    BOOST_REQUIRE(client1.message().status() == 200);
    BOOST_REQUIRE(client1.message().body() == "Hello");

    {
      WApplication::UpdateLock lock(app);
      resource->setChanged();
    }

    Client client2;
    client2.get(resourceUrl);
    client2.waitDone();

    BOOST_REQUIRE(!client2.err());
    BOOST_REQUIRE(client2.message().status() == 200);

    resource->setInvalidAfterChanged(true);

    Client client3;
    client3.get(resourceUrl);
    client3.waitDone();

    BOOST_REQUIRE(!client3.err());
    BOOST_REQUIRE(client3.message().status() == 404);
  }
}

BOOST_AUTO_TEST_CASE( auto_removable_resources_number_limited )
{
  Server server;
  std::array<std::shared_ptr<WResource>, 1005> resources;

  BOOST_REQUIRE(server.start());

  //create resources
  for (int i = 0; i < 1005; ++i) {
    resources[i] = std::make_shared<TestResource>();
    resources[i]->setAllowAutoRemoval(true);
    server.addResource(resources[i], "/" + std::to_string(i));
  }

  Client client;

  for (int i = 0; i < 1005; ++i) {
    std::string resourceUrl = "http://" + server.address() + "/" + std::to_string(i);

    client.get(resourceUrl);
    client.waitDone();

    BOOST_TEST(!client.err());

    if (i < 5) {
      //first 5 resources should have been removed
      BOOST_TEST(client.message().status() == 404);
    }
    else {
      BOOST_TEST(client.message().status() == 200);
      BOOST_TEST(client.message().body() == "Hello");
    }
  }

}


BOOST_AUTO_TEST_CASE( application_expired_while_newid )
{
  Server server;
  server.configuration().setBootstrapMethod(Configuration::Progressive);
  auto& conf = server.configuration();
  conf.setSessionTimeout(2);

  WApplication *app = nullptr;
  server.addEntryPoint(EntryPointType::Application,
                       [&app] (const WEnvironment& env) {
                         auto app_ = std::make_unique<WApplication>(env);
                         app = app_.get();
                         return app_;
                       });
  if (server.start()) {
    Client client;
    client.get("http://" + server.address());
    client.waitDone();

    auto webSession = app->session();
    auto controller = webSession->controller();
    std::thread t([app] {
                    WApplication::UpdateLock lock(app);
                    std::this_thread::sleep_for(std::chrono::milliseconds(2200));
                    app->changeSessionId();
                  });
    std::this_thread::sleep_for(std::chrono::milliseconds(2100));
    controller->expireSessions();

    t.join();
  }
}

BOOST_AUTO_TEST_CASE( application_expiration_skips_locked_session )
{
  Server server;
  server.configuration().setBootstrapMethod(Configuration::Progressive);

  std::vector<WApplication *> applications;
  server.addEntryPoint(EntryPointType::Application,
                       [&applications] (const WEnvironment& env) {
                         auto application = std::make_unique<WApplication>(env);
                         applications.push_back(application.get());
                         return application;
                       });

  BOOST_REQUIRE(server.start());

  Client client1;
  client1.get("http://" + server.address());
  client1.waitDone();

  BOOST_REQUIRE(!client1.err());
  BOOST_REQUIRE(client1.message().status() == 200);

  Client client2;
  client2.get("http://" + server.address());
  client2.waitDone();

  BOOST_REQUIRE(!client2.err());
  BOOST_REQUIRE(client2.message().status() == 200);
  BOOST_REQUIRE_EQUAL(applications.size(), 2);

  WebController *controller = applications[0]->session()->controller();
  BOOST_REQUIRE_EQUAL(controller->sessionCount(), 2);

  server.configuration().setSessionTimeout(0);
  {
    WApplication::UpdateLock lock(applications[1]);
    applications[1]->session()->setLoaded();
  }

  WApplication *lockedApplication = applications[0];
  std::promise<void> lockHeldPromise;
  std::future<void> lockHeld = lockHeldPromise.get_future();
  std::promise<void> releaseLockPromise;
  std::future<void> releaseLock = releaseLockPromise.get_future();
  std::thread lockThread([lockedApplication, &lockHeldPromise, &releaseLock] {
    WApplication::UpdateLock lock(lockedApplication);
    lockedApplication->session()->setLoaded();
    lockHeldPromise.set_value();
    releaseLock.wait();
  });

  lockHeld.wait();
  std::future<bool> expiration = std::async(std::launch::async, [controller] {
    return controller->expireSessions();
  });
  const bool expirationReturned =
    expiration.wait_for(std::chrono::seconds(1)) == std::future_status::ready;
  const int remainingSessions = controller->sessionCount();

  releaseLockPromise.set_value();
  lockThread.join();
  expiration.get();

  BOOST_REQUIRE(expirationReturned);
  BOOST_REQUIRE_EQUAL(remainingSessions, 1);

  controller->expireSessions();
  BOOST_REQUIRE_EQUAL(controller->sessionCount(), 0);
}

BOOST_AUTO_TEST_CASE( http_wresource_exception )
{
  Server server;
  server.resource().setType(TestType::Exception);

  if (server.start()) {
    Client client;

    client.get("http://" + server.address() + "/test");
    client.waitDone();

    BOOST_REQUIRE(!client.err());
    BOOST_REQUIRE(client.message().status() == 500);
  }
}

BOOST_AUTO_TEST_CASE( http_client_server_clean_shutdown )
{
  Server server;

  server.resource().setType(TestType::Continuation);
  server.resource().simulateWork();

  if (server.start()) {
    Client client;
    client.get("http://" + server.address() + "/test");

    std::this_thread::sleep_for(SimulatedWorkTime / 2);

    client.abort();
    client.waitDone();
  }
}

BOOST_AUTO_TEST_CASE( http_server_clean_close )
{
  constexpr unsigned ClientCount {1000};
  Server server;

  server.resource().setType(TestType::Continuation);
  server.resource().simulateWork();

  if (server.start()) {
    std::vector<Client *> clients;

    for (unsigned i = 0; i < ClientCount; ++i) {
      Client *client = new Client();
      client->get("http://" + server.address() + "/test");
      clients.push_back(client);
    }

    server.stop();

    for (unsigned i = 0; i < ClientCount; ++i) {
      clients[i]->waitDone();
      delete clients[i];
    }
  }
}

namespace {

  const std::string UserArgsOwnerId = "userArgsOwner";
  const std::string UserArgsSignalName = "userArgs";
  // More arguments than the default limit of 1000, so the limit is what
  // determines how many arguments are kept.
  constexpr int SentUserArgCount = 1000;

  // Records the userEventArgs produced by JavaScriptEvent::get(). JSignal<>
  // only unmarshals its declared arguments, so processDynamic is overridden
  // to see the full list.
  class UserArgsSignal : public JSignal<std::string, std::string, std::string, std::string, std::string, std::string> {
  public:
    UserArgsSignal(WObject* owner, const std::string& name,
                   const std::shared_ptr<std::vector<std::string>>& received)
      : JSignal<std::string, std::string, std::string, std::string, std::string, std::string>(owner, name), received_(received) { }

    int argumentCount() const override {
      return JSignal<std::string, std::string, std::string, std::string, std::string, std::string>::argumentCount();
    }

  private:
    void processDynamic(const JavaScriptEvent& e) const override {
      *received_ = e.userEventArgs;
    }

    std::shared_ptr<std::vector<std::string>> received_;
  };

  class UserArgsApp : public WApplication {
  public:
    UserArgsApp(const WEnvironment& env,
                const std::shared_ptr<std::vector<std::string>>& received,
                int& argumentCount)
      : WApplication(env)
    {
      auto owner = root()->addNew<WContainerWidget>();
      owner->setId(UserArgsOwnerId);

      signal_ = std::make_unique<UserArgsSignal>(owner, UserArgsSignalName, received);
      // Connecting exposes the signal so the request can be dispatched to it.
      signal_->connect([]() { });
      argumentCount = signal_->argumentCount();
    }

  private:
    std::unique_ptr<UserArgsSignal> signal_;
  };

}

BOOST_AUTO_TEST_CASE( user_event_ignore_extra_args_sent )
{
  Server server;
  server.configuration().setBootstrapMethod(Configuration::Progressive);

  auto received = std::make_shared<std::vector<std::string>>();
  int argumentCount;
  server.addEntryPoint(EntryPointType::Application,
                       [received, &argumentCount](const WEnvironment& env) {
                         return std::make_unique<UserArgsApp>(env, received, argumentCount);
                       });
  BOOST_REQUIRE(server.start());

  // Initial GET request to establish session
  Client client;
  client.get("http://" + server.address() + "/");
  client.waitDone();
  BOOST_REQUIRE(!client.err());
  BOOST_REQUIRE(client.message().status() == 200);

  BOOST_REQUIRE(!server.sessions().empty());
  std::string sessionId = server.sessions()[0].sessionId;

  // Send a signal with too many arguments
  std::string url = "http://" + server.address() + "/?wtd=" + sessionId
    + "&js=no&signal=user&id=" + UserArgsOwnerId + "&name=" + UserArgsSignalName
    + "&an=" + std::to_string(SentUserArgCount);
  for (int i = 0; i < SentUserArgCount; ++i)
    url += "&a" + std::to_string(i) + "=v" + std::to_string(i);

  client.post(url, Http::Message());
  client.waitDone();
  BOOST_REQUIRE(!client.err());
  BOOST_REQUIRE(client.message().status() == 200);

  // Sanity check
  BOOST_REQUIRE(argumentCount < SentUserArgCount);

  // Check that only the expected number of arguments are used
  BOOST_REQUIRE_EQUAL(received->size(), static_cast<size_t>(argumentCount));
  BOOST_TEST((*received)[0] == "v0");
  BOOST_TEST((*received)[1] == "v1");
  BOOST_TEST((*received)[2] == "v2");
  BOOST_TEST((*received)[3] == "v3");
  BOOST_TEST((*received)[4] == "v4");
  BOOST_TEST((*received)[5] == "v5");
}
