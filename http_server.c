#include <sys/socket.h>
#include <errno.h>
#include <netdb.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include "log.c"
#include "log.h"

#define DEFAULT_ADDRESS "127.0.0.1"
#define DEFAULT_PORT "42069"

typedef struct {
  char *method;
  char *target;
  char *version;
} RequestLine;

ssize_t sendall(int socket, const char *data, size_t len) {
  size_t sent = 0;

  while (sent < len) {
    ssize_t n = send(socket, data + sent, len - sent, MSG_NOSIGNAL);
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      return -1;
    }
    if (n == 0) {
      return -1;
    }
    sent += (size_t)n;
  }
  return (ssize_t)sent;
}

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
  log_debug("client address: %s", addr_buf);
  log_debug("client port: %s", port_buf);
}

int parse_request_line(char *line, RequestLine *out) {
  if (line == NULL || out == NULL || strlen(line) <= 1) {
    return 1;
  }
  char *first_space = strchr(line, ' ');
  if (first_space == NULL || first_space == line) {
    return 1;
  }

  char *target = first_space + 1;
  if (*target == '\0' || *target == ' ') {
    return 1;
  }

  char *second_space = strchr(target, ' ');
  if (second_space == NULL || second_space == target) {
    return 1;
  }

  char *version = second_space + 1;
  if (*version == '\0' || strchr(version, ' ') != NULL) {
    return 1;
  }

  *first_space  = '\0';
  *second_space = '\0';

  char *q_mark = strrchr(target, '?');
  if (q_mark != NULL) {
    *q_mark = '\0';
  }

  out->method  = line;
  out->target  = target;
  out->version = version;

  return 0;
}

int file_exists(const char *path) {
  struct stat info;

  return path != NULL &&
  stat(path, &info) == 0 &&
  S_ISREG(info.st_mode);
}

int read_file(char *filename, char **out, int *out_len) {
  char _filename[512] = "./";
  strcat(_filename, filename);
  FILE *fp = fopen(_filename, "r");
  if (fp == NULL) {
    log_error("fopen() failed (%d)\n", errno);
    return 1;
  }
  size_t capacity  = 4096 * 2;
  size_t len       = 0;
  char   *file_buf = malloc(capacity);
  if (file_buf == NULL) {
    free(file_buf);
    fclose(fp);
    return 1;
  }
  while (1) {
    if (len + 1 >= capacity) {
      size_t new_capacity = capacity * 2;
      char   *new_file_buf = realloc(file_buf, new_capacity);
      if (new_file_buf == NULL) {
        free(file_buf);
        fclose(fp);
        return 1;
      }
      capacity = new_capacity;
      file_buf = new_file_buf;
    }
    size_t available  = capacity - len - 1;
    size_t bytes_read = fread(file_buf + len, 1, available, fp);
    len += bytes_read;
    if (bytes_read < available) {
      if (ferror(fp)) {
        free(file_buf);
        fclose(fp);
        return 1;
      }
      break;
    }
  }
  file_buf[len] = '\0';
  fclose(fp);

  *out     = file_buf;
  *out_len = len;

  return 0;
}

int get_mime_type(char *target, char **out) {
  if (target == NULL || out == NULL || strlen(target) <= 1) {
    return 1;
  }
  char *dot = strrchr(target, '.');
  if (dot == NULL || dot == target) {
    return 1;
  }
  *out = dot + 1;
  return 0;
}

int main(int argc, char *argv[]) {
  log_set_level(LOG_INFO);

  char *address = DEFAULT_ADDRESS;
  char *port    = DEFAULT_PORT;

  if (argc > 3) {
    log_error("usage: %s <address> <port>", argv[0]);
    return 1;
  }
  if (argc == 3) {
    address = argv[1];
    port    = argv[2];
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

  getaddrinfo(address, port, &hints, &server_addr);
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
  log_debug("server socket: %d", server_sock);

  log_debug("binding socket...");
  if(bind(
    server_sock,
    server_addr->ai_addr,
    server_addr->ai_addrlen
  ) != 0) {
    log_error("bind() failed (%d)", errno);
    return 1;
  }

  freeaddrinfo(server_addr);

  log_info("listening...");
  if (listen(server_sock, SOMAXCONN) < 0) {
    log_error("listen() failed (%d)", errno);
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
            log_error("accept() failed (%d)", errno);
            return 1;
          }
          FD_SET(client_sock, &sockets);
          if (client_sock > max_sock) {
            max_sock = client_sock;
          }
          log_debug("new connection");
          print_addr_info(
            (struct sockaddr*)&client_addr,
            client_addr_len
          );
        } else {
          int  buf_size = 1024;
          char req_buf[buf_size];
          int  recv_bytes = recv(
            i, req_buf,
            buf_size, 0
          );
          if (recv_bytes < 1) {
            FD_CLR(i, &sockets);
            log_debug("closing client socket (%d)...", i);
            shutdown(i, SHUT_RDWR);
            close(i);
            continue;
          }

          char        *line;
          RequestLine req_line;
          for (char *p = req_buf; ; p++) {
            if (*p == '\n') {
              size_t len = (size_t)(p - req_buf);
              line = malloc(len + 1);
              if (line == NULL) {
                log_debug("malloc() failed (%d)", errno);
                return 1;
              }
              memcpy(line, req_buf, len);
              line[len] = '\0';
              if (parse_request_line(line, &req_line) != 0) {
                log_debug("parse_request_line() failed (%d)", errno);
                return 1;
              }
              break;
            }
          }
          log_info(
            "%s %s %s",
            req_line.method,
            req_line.target,
            req_line.version
          );

          char *body;
          int  body_len;
          char *status;
          char *mime_type;

          if (strcmp(req_line.method, "GET") == 0) {
            if (strcmp(req_line.target, "/") == 0) {
              req_line.target = "/index.html";
            }
            if (file_exists(req_line.target + 1)) {
              status = "200 OK";
              read_file(req_line.target + 1, &body, &body_len);
            } else {
              status = "404 Not Found";
              if (file_exists("404.html")) {
                read_file("404.html", &body, &body_len);
              } else {
                body = "404";
                body_len = strlen(body);
              }
            }

            log_debug("body_len: %d", body_len);

            get_mime_type(req_line.target, &mime_type);
            if (strcmp(mime_type, "js") == 0) {
              mime_type = "javascript";
            }
            char headers[512];
            int headers_len = snprintf(
              headers, sizeof headers,
              "HTTP/1.1 %s\r\n"
              "Content-Type: text/%s\r\n"
              "Content-Length: %d\r\n"
              "Cache-Control: no-store\r\n"
              "Connection: close\r\n"
              "\r\n",
              status, mime_type, body_len
            );
            log_debug("headers_len: %d", headers_len);

            sendall(i, headers, (size_t)headers_len);
            sendall(i, body, (size_t)body_len);
          }
          free(line);
        }
      }
    }
  }

  log_debug("closing server socket (%d)...", server_sock);
  shutdown(server_sock, SHUT_RDWR);
  close(server_sock);

  return 0;
}
