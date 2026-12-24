/*
 * Copyright (C) 2026 Emweb bv, Herent, Belgium.
 *
 * See the LICENSE file for terms of use.
 */

#include <stdint.h>
#include <stddef.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <poll.h>
#include <unistd.h>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>

#include <Wt/WServer.h>
#include <Wt/WWebSocketResource.h>
#include <Wt/WWebSocketConnection.h>

#define kMaxInputLength 5120

/*
 * Threat model: Wt applications expose WebSocket endpoints
 * (WWebSocketResource deployed on a WServer path, or session-private
 * endpoints behind the session controller). A remote peer controls the
 * entire WebSocket byte stream after the HTTP upgrade: frame headers
 * (FIN/RSV/opcode/mask/extended-length arithmetic), masking keys,
 * fragmentation and continuation sequences, close status codes, ping /
 * pong payloads — all parsed by WWebSocketConnection and its
 * WebSocketFrameHeader logic.
 *
 * The harness starts one in-process wthttp WServer with a
 * WWebSocketResource bound to a loopback ephemeral port. Each iteration
 * performs a fixed RFC-6455 upgrade handshake (harness-controlled, not
 * fuzzed) and then writes the fuzz bytes verbatim as WebSocket frames.
 * Replies are drained with bounded timeouts; the socket is closed at the
 * end of the iteration. Expected bug classes: memory safety in frame
 * header parsing and message reassembly, protocol-logic errors,
 * pathological blowups on crafted framing, leaks on connection churn.
 *
 * Wt disables WebSockets in its default configuration
 * (src/web/Configuration.C resets webSockets_ to false; the `web-sockets`
 * property is the only switch — wthttp itself supports WebSockets, only
 * the fcgi/isapi connectors force them off). A WWebSocketResource
 * deployed on a server with the property unset is *unreachable*
 * (WServer::addResource logs a warning and every upgrade is answered
 * with 400 bad_request in Connection::handleReadRequest0). The harness
 * therefore enables the property through a server configuration file
 * before start(), mirroring a production deployment that turns
 * WebSockets on.
 *
 * No seed corpus: the post-handshake bytes are the wire format itself,
 * so plain mutation reaches every frame-parse path within seconds —
 * seeds would be zero-value.
 */

namespace {

/* One-shot server configuration enabling the `web-sockets` property
 * (<application-settings> requires the `location` attribute). Consumed
 * through the `--config=` server argument: the connector passes it to
 * WServer::setConfiguration(), and the Wt configuration (created eagerly
 * inside the wthttp WServer constructor) parses this XML. The connector
 * itself never opens the file. */
const char *const kConfigPath = "/tmp/wt-fuzz-websocket-config.xml";
const char *const kConfigXml =
  "<server>\n"
  "  <application-settings location=\"*\">\n"
  "    <web-sockets>true</web-sockets>\n"
  "  </application-settings>\n"
  "</server>\n";

/* Writes the configuration file *before* the WServer member below is
 * constructed: the wthttp constructor consumes the configuration
 * eagerly (setServerConfiguration() -> configuration()), so writing it
 * in the Server constructor body would be too late. Member-declaration
 * order guarantees this runs first. WT_CONFIG_XML is set as well so the
 * locateConfigFile() fallback resolves the same file. */
struct WsConfigWriter {
  WsConfigWriter()
  {
    std::ofstream cfg(kConfigPath, std::ios::binary | std::ios::trunc);
    cfg << kConfigXml;
    ::setenv("WT_CONFIG_XML", kConfigPath, 1);
  }
};

class FuzzWebSocketResource : public Wt::WWebSocketResource {
public:
  std::unique_ptr<Wt::WWebSocketConnection>
  handleConnect(WT_MAYBE_UNUSED const Wt::Http::Request &request) override
  {
    return std::make_unique<Wt::WWebSocketConnection>(
      this, Wt::WServer::instance()->ioService());
  }
};

/*
 * One server for the whole fuzzer process; the resource is bound to /ws.
 */
struct Server {
  /* Must be declared before `server`: initialization order makes the
   * config file exist before the WServer constructor reads it. */
  WsConfigWriter wsConfig_;
  Wt::WServer server;
  FuzzWebSocketResource resource;
  bool ok = false;
  unsigned short port = 0;

  Server()
    : server("", {"--docroot=/", "--http-address=127.0.0.1",
                  "--http-port=0", "--threads=2",
                  std::string("--config=") + kConfigPath})
  {
    try {
      server.addResource(
        std::shared_ptr<Wt::WWebSocketResource>(&resource,
                                                [](Wt::WWebSocketResource *) {}),
        "/ws");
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

Server &websocketServer()
{
  /* Deliberately leaked: WServer::stop() must not run from a static
   * destructor (it logs timestamps through Wt locale singletons whose
   * static storage is already gone during exit). Production code stops
   * the server inside main(), so this exit-ordering hazard is an
   * artifact of harness teardown, not an upstream bug. */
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

/* Fixed RFC-6455 upgrade request (the RFC's example key). */
const char *const kHandshake =
  "GET /ws HTTP/1.1\r\n"
  "Host: 127.0.0.1\r\n"
  "Upgrade: websocket\r\n"
  "Connection: Upgrade\r\n"
  "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
  "Sec-WebSocket-Version: 13\r\n\r\n";

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size)
{
  if (Size < 1 || Size > kMaxInputLength) {
    return 1;
  }

  Server &srv = websocketServer();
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
    /* complete the upgrade, then the fuzz bytes are the raw wire stream */
    if (sendAll(fd, kHandshake, std::strlen(kHandshake))) {
      drain(fd, 300); /* read past the 101 response */

      size_t off = 0;
      while (off < Size) {
        size_t chunk = Size - off > 1024 ? 1024 : Size - off;
        if (!sendAll(fd, reinterpret_cast<const char *>(Data + off), chunk)) {
          break;
        }
        off += chunk;
      }

      drain(fd, 200); /* collect any replies (pong/close/echo) */
    }
  }

  ::close(fd);
  return 0;
}
