
default: animate_server animate_client

libanimate:
	@if [ ! -d $@ ]; then \
		echo "ERROR: libanimate not found" > /dev/stderr; \
		echo "Download and unzip libanimate.zip from P2 resources" > /dev/stderr; \
		false; \
	fi

SERVER_SRC = SERVER_SRC = animate_server.c \
             protocol.c \
             rpc_handlers.c \
             obj_store.c \
             queue.c \
             thread_pool.c \
             respond_store.c

CLIENT_SRC = animate_client.c protocol.c

CFLAGS = -I libanimate/include \
		  -fno-sanitize=all \
		  -fPIC \
		  -Wvla \
		  -Werror \
		  -fsanitize=address \
		  -g

LDFLAGS = -Llibanimate/lib -lanimate -pthread

animate_server: $(SERVER_SRC) | libanimate
	gcc $^ $(CFLAGS) $(LDFLAGS) -o $@

animate_client: $(CLIENT_SRC)
	gcc $^ $(CFLAGS) -o $@

clean:
	rm -f animate_server animate_client

