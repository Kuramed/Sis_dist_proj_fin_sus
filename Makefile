CC = gcc
CFLAGS = -Wall -Wextra -O2
LDFLAGS_SRV = -pthread -lrt

all: estado_es_socket federacao_es_menu

estado_es_socket: estado_es_socket.c
	$(CC) $(CFLAGS) estado_es_socket.c -o estado_es_socket $(LDFLAGS_SRV)

federacao_es_menu: federacao_es_menu.c
	$(CC) $(CFLAGS) federacao_es_menu.c -o federacao_es_menu

clean:
	rm -f estado_es_socket federacao_es_menu

.PHONY: all clean