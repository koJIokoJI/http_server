#include <sys/socket.h>
#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define DEFAULT_ADDRESS "127.0.0.1"
#define DEFAULT_PORT "42069"

void print_addr_info(struct sockaddr *addr, socklen_t addr_len) {
  char addr_buf[NI_MAXHOST];
  char port_buf[NI_MAXSERV];
  getnameinfo(
    addr,
    addr_len,
    addr_buf, NI_MAXHOST,
    port_buf, NI_MAXSERV,
    NI_NUMERICHOST | NI_NUMERICSERV
  );
  printf("client address: %s\n", addr_buf);
  printf("client port: %s\n", port_buf);
}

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
  print_addr_info(
    server_addr->ai_addr,
    server_addr->ai_addrlen
  );

  int server_sock, max_sock;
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

  fd_set sockets;
  FD_ZERO(&sockets);
  FD_SET(server_sock, &sockets);
  max_sock = server_sock;

  while (1) {
    struct timeval timeout = {1, 0};
    fd_set reads = sockets;
    int ready = select(max_sock + 1, &reads, 0, 0, &timeout);
    if (ready < 0) {
      break;
    }
    for (int i = 0; i <= max_sock; i++) {
      if (FD_ISSET(i, &reads)) {
        if (i == server_sock) {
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
          printf("\nnew connection:\n");
          print_addr_info(
            (struct sockaddr*)&client_addr,
            client_addr_len
          );
        } else {
          char request_buf[1024];
          int recv_bytes = recv(
            i, request_buf,
            sizeof(request_buf), 0
          );
          if (recv_bytes < 0) {
            FD_CLR(i, &sockets);
            printf("\nclosing client socket (%d)...\n", i);
            shutdown(i, SHUT_RDWR);
            close(i);
            continue;
          }
        }
      }
    }
  }

  printf("\nclosing server socket (%d)...\n", server_sock);
  shutdown(server_sock, SHUT_RDWR);
  close(server_sock);

  return 0;
}
