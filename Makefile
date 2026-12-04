app: http_server.c
	gcc http_server.c -o http_server -Wall -Wextra -DLOG_USE_COLOR

clean:
	rm -rf http_server
