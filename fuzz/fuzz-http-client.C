/*
 * Copyright (C) 2026 Emweb bv, Herent, Belgium.
 *
 * See the LICENSE file for terms of use.
 */

#include <stdint.h>
#include <stddef.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>
#include <unistd.h>
#include <atomic>
#include <chrono>
#include <cstring>
#include <string>
#include <thread>

#include <Wt/AsioWrapper/asio.hpp>
#include <Wt/AsioWrapper/steady_timer.hpp>
#include <Wt/AsioWrapper/system_error.hpp>
#include <Wt/Http/Client.h>
#include <Wt/Http/Message.h>

#define kMinInputLength 10
#define kMaxInputLength 5120

/*
 * Threat model: Wt::Http::Client fetches URLs on behalf of a Wt
 * application (proxied resources, web hooks, service integration). The
 * remote server's response is fully attacker-controllable whenever an
 * application fetches an attacker-influenced URL: status line, headers,
 * transfer encoding, chunk framing and redirect targets all flow into
 * Wt's response parser (Client::Impl state machine).
 *
 * The fuzz bytes are the raw HTTP response served by a loopback server;
 * Wt::Http::Client connects to it and parses. Expected bug classes:
 * memory safety in the Size/Data/Complete/Error state machine and the
 * chunked decoder, logic errors in redirect handling and response size
 * limits, hangs on crafted framing, leaks.
 */

namespace {

/*
 * Loopback HTTP server: accepts one connection at a time, drains the
 * request head (bounded, best-effort), serves the current fuzz response,
 * then closes. One instance for the whole fuzzer process; the fuzzed
 * response is swapped per iteration.
 */
class FuzzServer {
public:
  FuzzServer()
  {
    fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd_ < 0) {
      return;
    }
    int one = 1;
    ::setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    if (::bind(fd_, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0 ||
        ::listen(fd_, 8) < 0) {
      ::close(fd_);
      fd_ = -1;
      return;
    }

    sockaddr_in bound;
    socklen_t len = sizeof(bound);
    if (::getsockname(fd_, reinterpret_cast<sockaddr *>(&bound), &len) < 0) {
      ::close(fd_);
      fd_ = -1;
      return;
    }
    port_ = ntohs(bound.sin_port);

    thread_ = std::thread([this] { acceptLoop(); });
  }

  ~FuzzServer()
  {
    stop_ = true;
    if (fd_ >= 0) {
      ::shutdown(fd_, SHUT_RDWR);
      ::close(fd_);
    }
    /* thread exits on poll failure; never joined (libFuzzer exit) */
    thread_.detach();
  }

  bool ok() const { return fd_ >= 0; }
  std::string url() const { return "http://127.0.0.1:" + std::to_string(port_) + "/fuzz"; }

  void setResponse(const uint8_t *data, size_t size)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    response_.assign(reinterpret_cast<const char *>(data), size);
  }

private:
  void acceptLoop()
  {
    while (!stop_) {
      pollfd pfd{fd_, POLLIN, 0};
      int r = ::poll(&pfd, 1, 100);
      if (r <= 0 || stop_) {
        continue;
      }
      int cfd = ::accept(fd_, nullptr, nullptr);
      if (cfd < 0) {
        continue;
      }
      serve(cfd);
      ::close(cfd);
    }
  }

  void serve(int cfd)
  {
    std::string response;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      response = response_;
    }

    /* drain the request head (best-effort, bounded) */
    std::string req;
    char buf[512];
    for (int i = 0; i < 16; ++i) {
      pollfd pfd{cfd, POLLIN, 0};
      if (::poll(&pfd, 1, 50) <= 0) {
        break;
      }
      ssize_t n = ::recv(cfd, buf, sizeof(buf), 0);
      if (n <= 0) {
        break;
      }
      req.append(buf, static_cast<size_t>(n));
      if (req.find("\r\n\r\n") != std::string::npos ||
          req.size() > 4096) {
        break;
      }
    }

    size_t off = 0;
    while (off < response.size()) {
      pollfd pfd{cfd, POLLOUT, 0};
      if (::poll(&pfd, 1, 50) <= 0) {
        return;
      }
      ssize_t n = ::send(cfd, response.data() + off, response.size() - off,
                         MSG_NOSIGNAL);
      if (n <= 0) {
        return;
      }
      off += static_cast<size_t>(n);
    }
  }

  int fd_ = -1;
  unsigned short port_ = 0;
  std::atomic<bool> stop_{false};
  std::mutex mutex_;
  std::string response_;
  std::thread thread_;
};

FuzzServer &fuzzServer()
{
  static FuzzServer server;
  return server;
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size)
{
  if (Size < kMinInputLength || Size > kMaxInputLength) {
    return 1;
  }

  FuzzServer &server = fuzzServer();
  if (!server.ok()) {
    return 0;
  }

  /* bit 0: follow redirects; remaining bytes are the raw HTTP response */
  const bool followRedirect = (Data[0] & 1) != 0;
  server.setResponse(Data + 1, Size - 1);

  Wt::AsioWrapper::asio::io_service io;

  Wt::Http::Client client(io);
  client.setFollowRedirect(followRedirect);
  client.setMaxRedirects(4);
  client.setTimeout(std::chrono::milliseconds(800));

  std::atomic<bool> done{false};
  client.done().connect([&done, &io](Wt::AsioWrapper::error_code,
                                     const Wt::Http::Message &) {
    done = true;
    io.stop();
  });

  /* watchdog: bounds every iteration even when the server stalls */
  Wt::AsioWrapper::asio::steady_timer watchdog(io, std::chrono::milliseconds(1500));
  watchdog.async_wait([&io](const Wt::AsioWrapper::error_code &) {
    io.stop();
  });

  client.get(server.url());
  io.run();

  return 0;
}
