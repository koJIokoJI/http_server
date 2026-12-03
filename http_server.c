#include <netdb.h>
#include <stdio.h>
#include <string.h>

#define DEFAULT_ADDRESS "127.0.0.1"
#define DEFAULT_PORT "42069"

int main(int argc, char *argv[]) {
  char *address = DEFAULT_ADDRESS;
  char *port = DEFAULT_PORT;

  if (argc > 3) {
    fprintf(stderr, "usage: %s <address> <port>\n", argv[0]);
    return 1;
  }
  if (argc == 3) {
    address = argv[1];
    port = argv[2];
  }
  if (argc == 2) {
    address = argv[1];
  }

  struct addrinfo hints;
  struct addrinfo *server_addr;

  memset(&hints, 0, sizeof(hints));

  hints.ai_family   = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_protocol = 0;
  hints.ai_addr     = NULL;
  hints.ai_next     = NULL;

  int c = getaddrinfo(address, port, &hints, &server_addr);
  char host_buf[NI_MAXHOST];
  char port_buf[NI_MAXSERV];
  getnameinfo(
    server_addr->ai_addr,
    server_addr->ai_addrlen,
    host_buf,
    sizeof(host_buf),
    NULL, 0, NI_NUMERICHOST
  );
  getnameinfo(
    server_addr->ai_addr,
    server_addr->ai_addrlen,
    NULL, 0,
    port_buf, sizeof port_buf,
    NI_NUMERICSERV
  );
  printf("server address: %s\n", host_buf);
  printf("server port: %s\n", port_buf);

  return 0;
}
