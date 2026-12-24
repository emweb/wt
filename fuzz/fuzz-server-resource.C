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
#include <cstring>
#include <memory>
#include <string>

#include <Wt/WServer.h>
#include <Wt/WResource.h>
#include <Wt/Http/Request.h>
#include <Wt/Http/Response.h>
#include <Wt/Http/ResponseContinuation.h>

#define kMaxInputLength 16384

/*
 * Threat model: every wthttp deployment accepts fully attacker-controlled
 * HTTP requests: request line, headers, transfer encoding and bodies.
 * Deployed session-less WResources receive these requests through the
 * wthttp Connection -> RequestParser -> WtReply -> WebController ->
 * WResource pipeline, including request parameter parsing (urlencoded and
 * multipart bodies via CgiParser) and the Wt::Http::Request/Response API
 * surface (headers, parameters, continuations, mime types).
 *
 * Coverage gap being fixed: no harness drove the server request
 * pipeline. WtReply.C (523), Reply.C (288), HTTPRequest.C (253),
 * Wt/Http/Request.C (263), Wt/Http/Response.C (88),
 * ResponseContinuation.C (103) and most of WebController.C (723/745)
 * were 0%-covered. The websocket harness reaches only the (disabled)
 * upgrade path; this harness covers the plain HTTP/resource side.
 *
 * Shape: stateful socket harness like fuzz-websocket: one in-process
 * wthttp WServer with a session-less fuzz WResource deployed on /r; the
 * fuzz bytes are the raw HTTP request written verbatim to the socket.
 * The resource reads parameters/headers and echoes a body through the
 * response API. Replies are drained with bounded timeouts, the socket is
 * closed per iteration.
 *
 * No seed corpus: the wire format is the fuzz input itself; plain
 * mutation reaches the parse paths within seconds — seeds would be
 * zero-value.
 */

namespace {

class FuzzResource : public Wt::WResource {
public:
  FuzzResource() = default;

  ~FuzzResource() override { }

  void handleRequest(WT_MAYBE_UNUSED const Wt::Http::Request &request,
                     Wt::Http::Response &response) override
  {
    /* Exercise the Wt::Http::Request API surface on attacker data. */
    std::string out = "fuzz:";
    for (const std::string &name : { "Content-Type", "Content-Length",
                                     "X-Fuzz", "Connection", "Transfer-Encoding",
                                     "Expect", "Accept", "Range" }) {
      const std::string v = request.headerValue(name);
      if (!v.empty()) {
        out += " " + name + "=" + v;
      }
    }
    out += " method=" + std::string(request.method());
    out += " path=" + request.pathInfo();
    out += " query=" + request.queryString();

    const auto params = request.getParameterMap();
    for (const auto &kv : params) {
      out += " p:" + kv.first;
      if (!kv.second.empty()) {
        out += "=" + kv.second[0];
      }
    }
    const auto files = request.uploadedFiles();
    out += " files=" + std::to_string(files.size());

    response.setMimeType("text/plain");
    response.out() << out;
    response.setContentLength(out.size());
  }
};

struct Server {
  Wt::WServer server;
  FuzzResource resource;
  bool ok = false;
  unsigned short port = 0;

  Server()
    : server("", {"--docroot=/", "--http-address=127.0.0.1",
                  "--http-port=0", "--threads=2"})
  {
    try {
      server.addResource(
        std::shared_ptr<Wt::WResource>(&resource,
                                       [](Wt::WResource *) {}),
        "/r");
      if (!server.start()) {
        return;
      }
      port = static_cast<unsigned short>(server.httpPort());
      ok = port != 0;
    } catch (...) {
      ok = false;
    }
  }
};

Server &resourceServer()
{
  /* Deliberately leaked: WServer::stop() must not run from a static
   * destructor (it logs timestamps through Wt locale singletons whose
   * static storage is already gone during exit) — same rationale as the
   * websocket harness. */
  static Server *server = new Server();
  return *server;
}

bool sendAll(int fd, const char *data, size_t size)
{
  size_t off = 0;
  while (off < size) {
    pollfd pfd{fd, POLLOUT, 0};
    if (::poll(&pfd, 1, 200) <= 0) {
      return false;
    }
    ssize_t n = ::send(fd, data + off, size - off, MSG_NOSIGNAL);
    if (n <= 0) {
      return false;
    }
    off += static_cast<size_t>(n);
  }
  return true;
}

void drain(int fd, int budgetMs)
{
  char buf[1024];
  while (budgetMs > 0) {
    pollfd pfd{fd, POLLIN, 0};
    if (::poll(&pfd, 1, 50) <= 0) {
      budgetMs -= 50;
      continue;
    }
    ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
    if (n <= 0) {
      return;
    }
    budgetMs -= 10;
  }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size)
{
  if (Size < 1 || Size > kMaxInputLength) {
    return 1;
  }

  Server &srv = resourceServer();
  if (!srv.ok) {
    return 0;
  }

  int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    return 0;
  }

  sockaddr_in addr;
  std::memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = htons(srv.port);

  if (::connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) == 0) {
    size_t off = 0;
    while (off < Size) {
      size_t chunk = Size - off > 2048 ? 2048 : Size - off;
      if (!sendAll(fd, reinterpret_cast<const char *>(Data + off), chunk)) {
        break;
      }
      off += chunk;
    }
    ::shutdown(fd, SHUT_WR); /* signal end of request body */

    drain(fd, 400); /* collect the reply */
  }

  ::close(fd);
  return 0;
}
