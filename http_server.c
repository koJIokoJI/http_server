#include <sys/socket.h>
#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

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
  char server_addr_buf[NI_MAXHOST];
  char server_port_buf[NI_MAXSERV];
  getnameinfo(
    server_addr->ai_addr,
    server_addr->ai_addrlen,
    server_addr_buf,
    sizeof(server_addr_buf),
    NULL, 0, NI_NUMERICHOST
  );
  getnameinfo(
    server_addr->ai_addr,
    server_addr->ai_addrlen,
    NULL, 0,
    server_port_buf, sizeof server_port_buf,
    NI_NUMERICSERV
  );
  printf("server address: %s\n", server_addr_buf);
  printf("server port: %s\n", server_port_buf);

  int server_sock;
  int yes = 1;

  server_sock = socket(
    server_addr->ai_family,
    server_addr->ai_socktype,
    server_addr->ai_protocol
  );
  // allows a socket to be rebound to an address
  setsockopt(
    server_sock,
    SOL_SOCKET,
    SO_REUSEADDR,
    &yes, sizeof(yes)
  );
  printf("server socket: %d\n", server_sock);

  printf("binding socket...\n");
  if(bind(
    server_sock,
    server_addr->ai_addr,
    server_addr->ai_addrlen
  ) != 0) {
    fprintf(stderr, "bind() failed (%d)\n", errno);
    return 1;
  }

  freeaddrinfo(server_addr);

  printf("listening...\n");
  if (listen(server_sock, 10) < 0) {
    fprintf(stderr, "listen() failed (%d)\n", errno);
    return 1;
  }

  while (1) {
    struct sockaddr_storage client_addr;
    socklen_t client_addr_len = sizeof(client_addr);
    int client_sock = accept(
      server_sock,
      (struct sockaddr*)&client_addr,
      &client_addr_len
    );
    if (client_sock < 0) {
      fprintf(stderr, "accept() failed (%d)\n", errno);
      return 1;
    }
    char client_addr_buf[NI_MAXHOST];
    char client_port_buf[NI_MAXSERV];
    getnameinfo(
      (struct sockaddr*)&client_addr,
      client_addr_len,
      client_addr_buf,
      sizeof(client_addr_buf),
      NULL, 0, NI_NUMERICHOST
    );
    getnameinfo(
      (struct sockaddr*)&client_addr,
      client_addr_len,
      NULL, 0,
      client_port_buf, sizeof server_port_buf,
      NI_NUMERICSERV
    );
    printf("\nnew connection:\n");
    printf("client address: %s\n", client_addr_buf);
    printf("client port: %s\n", client_port_buf);

  printf("\nclosing client socket (%d)...\n", client_sock);
    shutdown(client_sock, SHUT_RDWR);
    close(client_sock);

    break;
  }

  printf("\nclosing server socket (%d)...\n", server_sock);
  shutdown(server_sock, SHUT_RDWR);
  close(server_sock);

  return 0;
}
