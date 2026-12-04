#include <sys/socket.h>
#include <errno.h>
#include <netdb.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>

#define DEFAULT_ADDRESS "127.0.0.1"
#define DEFAULT_PORT "42069"

typedef struct {
  char *method;
  char *target;
  char *version;
} RequestLine;

int find_file(char *dir, char *filename) {
  DIR *d = opendir(dir);
  if (d == NULL) {
    return 1;
  }
  struct dirent *entry;
  while ((entry = readdir(d)) != NULL) {
    char *name = entry->d_name;
    if (strcmp(name, "..") == 0 || strcmp(name, ".") == 0) {
      continue;
    }
    if (strcmp(name, filename) == 0) {
      return 0;
    }
  }
  closedir(d);
  return 1;
}

int sendall(int sfd, char *data, int response_len) {
  size_t sent = 0;
  while (sent < response_len) {
    ssize_t n = send(sfd, data + sent, response_len - sent, 0);
    if (n <= 0) {
      break;
    }
    sent += (size_t)n;
  }
  return sent;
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
  printf("client address: %s\n", addr_buf);
  printf("client port: %s\n", port_buf);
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

int read_file(char *filename, char **out, int *out_len) {
  char _filename[512] = "./";
  strcat(_filename, filename);
  FILE *fp = fopen(_filename, "r");
  if (fp == NULL) {
    fprintf(stderr, "fopen() failed (%d)\n", errno);
    return 1;
  }
  size_t capacity  = 1024;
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
          FD_SET(client_sock, &sockets);
          if (client_sock > max_sock) {
            max_sock = client_sock;
          }
          printf("\nnew connection\n");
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
            printf("\nclosing client socket (%d)...\n", i);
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
                fprintf(stderr, "malloc() failed (%d)\n", errno);
                return 1;
              }
              memcpy(line, req_buf, len);
              line[len] = '\0';
              if (parse_request_line(line, &req_line) != 0) {
                fprintf(stderr, "parse_request_line() failed (%d)\n", errno);
                return 1;
              }
              break;
            }
          }
          printf(
            "%s %s %s\n",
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
            if (find_file(".", req_line.target) == 0) {
              status = "200 OK";
              read_file(req_line.target + 1, &body, &body_len);
            } else {
              status = "404 Not Found";
              if (find_file(".", "404.html") == 0) {
                read_file("404.html", &body, &body_len);
              } else {
                body = "404";
                body_len = strlen(body);
              }
            }
            get_mime_type(req_line.target, &mime_type);
            if (strcmp(mime_type, "js") == 0) {
              mime_type = "javascript";
            }
            char headers[1024];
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

            sendall(i, headers, headers_len);
            sendall(i, body, body_len);
          }
          free(line);
        }
      }
    }
  }

  printf("\nclosing server socket (%d)...\n", server_sock);
  shutdown(server_sock, SHUT_RDWR);
  close(server_sock);

  return 0;
}
