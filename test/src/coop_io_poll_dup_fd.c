#include "test.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define TEST(c)                                                                \
  do {                                                                         \
    errno = 0;                                                                 \
    if (!(c))                                                                  \
      t_error("%s failed (errno = %d)\n", #c, errno);                          \
  } while (0)

static void tcp_loopback_pair(int *server_conn, int *client) {
  int lfd = socket(AF_INET, SOCK_STREAM, 0);
  TEST(lfd >= 0);

  struct sockaddr_in addr;
  socklen_t addr_len = sizeof(addr);
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = 0;
  TEST(bind(lfd, (struct sockaddr *)&addr, sizeof(addr)) == 0);
  TEST(getsockname(lfd, (struct sockaddr *)&addr, &addr_len) == 0);
  TEST(listen(lfd, 1) == 0);

  int cfd = socket(AF_INET, SOCK_STREAM, 0);
  TEST(cfd >= 0);
  TEST(connect(cfd, (struct sockaddr *)&addr, sizeof(addr)) == 0);

  int sfd = accept(lfd, NULL, NULL);
  TEST(sfd >= 0);

  // Force both sockets into a state where they know there's no data to read,
  // otherwise `poll` may spuriously report them as readable.
  char c;
  TEST(recv(sfd, &c, 1, MSG_DONTWAIT) == -1 && errno == EWOULDBLOCK);
  TEST(recv(cfd, &c, 1, MSG_DONTWAIT) == -1 && errno == EWOULDBLOCK);

  TEST(close(lfd) == 0);
  *server_conn = sfd;
  *client = cfd;
}

int main(void) {
  int server, client;
  tcp_loopback_pair(&server, &client);

  // Both entries register one wait and time out together.
  struct pollfd pfds[2] = {
      {.fd = server, .events = POLLRDNORM, .revents = 0},
      {.fd = server, .events = POLLRDNORM, .revents = 0},
  };
  TEST(poll(pfds, 2, 0) == 0);
  TEST(pfds[0].revents == 0 && pfds[1].revents == 0);

  TEST(write(client, "x", 1) == 1);
  TEST(poll(pfds, 2, -1) == 2);
  TEST(pfds[0].revents == POLLRDNORM);
  TEST(pfds[1].revents == POLLRDNORM);

  char buf[4];
  TEST(read(server, buf, sizeof(buf)) == 1);

  TEST(close(client) == 0);
  TEST(close(server) == 0);
  return t_status;
}
