
#include "animate/animate.h"
#include"protocol.h"
#include"queue.h"
#include"obj_store.h"
#include"rpc_handlers.h"
#include "thread_pool.h"
#include "server.h"
#include "respond_store.h"

#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>
#include <string.h>
#include <limits.h>
#include <fcntl.h>
#include <sys/epoll.h>
#include <errno.h>
#include <time.h>
pthread_mutex_t client_lock =
    PTHREAD_MUTEX_INITIALIZER;

static volatile sig_atomic_t pending_client = 0;
static int epfd; // epoll file descriptor

static client_conn clients[MAX_CLIENTS]; // Array to store client connections
static int client_count = 0; // Counter for the number of connected clients
struct epoll_event ev; // Event structure for epoll

static long long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void sigusr1_handler(int sig, siginfo_t *info, void *ucontext) {
    (void)sig;
    (void)ucontext;
    pending_client = info->si_pid; // Store the PID of the client that sent the signal
}

static void setup_signal_handler(){
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = sigusr1_handler;
    sa.sa_flags = SA_SIGINFO;
    sigaddset(&sa.sa_mask, SIGINT);

    if (sigaction(SIGUSR1, &sa, NULL) == -1) {
        perror("sigaction");
        exit(EXIT_FAILURE);
    }   
}

static client_conn create_client_fifo(pid_t client_pid){
    char FIFO_C2S[PATH_MAX];
    char FIFO_S2C[PATH_MAX];
    snprintf(FIFO_C2S, sizeof(FIFO_C2S), "./FIFO_C2S_%d", client_pid);
    snprintf(FIFO_S2C, sizeof(FIFO_S2C), "./FIFO_S2C_%d", client_pid);
    
    unlink(FIFO_C2S); // Remove existing FIFO if it exists
    unlink(FIFO_S2C); // Remove existing FIFO if it exists

    if (mkfifo(FIFO_C2S, 0666) == -1) {
        perror("mkfifo C2S");
        exit(EXIT_FAILURE);
    }
    if (mkfifo(FIFO_S2C, 0666) == -1) {
        perror("mkfifo S2C");
        unlink(FIFO_C2S);  // Clean up the first FIFO if the second one fails
        exit(EXIT_FAILURE);
    }
    printf("Creating FIFO: %s\n", FIFO_C2S);
    printf("Creating FIFO: %s\n", FIFO_S2C);
    fflush(stdout);

    if(kill(client_pid, SIGUSR2) == -1) {
        perror("kill SIGUSR2");
        }
    
    

    int fd_c2s = open(FIFO_C2S, O_RDWR);  //read only
    if (fd_c2s == -1) {
        perror("open C2S");
        unlink(FIFO_C2S);
        unlink(FIFO_S2C);
        exit(EXIT_FAILURE); 
    }
    int fd_s2c = open(FIFO_S2C, O_RDWR);  //write only
    if (fd_s2c == -1) {
        perror("open S2C");
        close(fd_c2s); // Clean up the first FIFO if the second one fails
        unlink(FIFO_C2S);
        unlink(FIFO_S2C);
        exit(EXIT_FAILURE);
    }

    // Return the file descriptor for the client-to-server FIFO to be monitored by epoll
    client_conn client;
    memset(&client, 0, sizeof(client));
    client.pid = client_pid;
    client.fd_c2s = fd_c2s;
    client.fd_s2c = fd_s2c;
    strcpy(client.FIFO_C2S, FIFO_C2S);
    strcpy(client.FIFO_S2C, FIFO_S2C);
    return client;
}

static void add_client_to_epoll(client_conn *client) {
    ev.events = EPOLLIN; // Monitor for input events
    ev.data.fd = client->fd_c2s; // Store the client's FIFO file descriptor in the event data
    if (epoll_ctl(epfd, EPOLL_CTL_ADD, client->fd_c2s, &ev) == -1) {
        perror("epoll_ctl");
        close(client->fd_c2s);
        close(client->fd_s2c);
        exit(EXIT_FAILURE);
    }
}

static void remove_client_from_epoll(client_conn *client) {
    if (epoll_ctl(epfd, EPOLL_CTL_DEL, client->fd_c2s, NULL) == -1) {
        perror("epoll_ctl DEL");
    }
    close(client->fd_c2s);
    close(client->fd_s2c);

    printf("Removed client with PID %d\n", client->pid);

    fflush(stdout);
}

static client_conn* find_client_by_fd(int fd) {
    pthread_mutex_lock(&client_lock);
    for (int i = 0; i < client_count; i++) {
        if (clients[i].fd_c2s == fd) {
            pthread_mutex_unlock(&client_lock);
            return &clients[i];
        }
    }
    pthread_mutex_unlock(&client_lock);
    return NULL;
}

static void flush_client_responses(client_conn *client) {

    char response[RESPONSE_SIZE];

    while (fetch_response(client->pid,
                          client->next_response,
                          response,
                          sizeof(response)) == 0) {

        write(client->fd_s2c, response, strlen(response));

        remove_response(client->pid,client->next_response);

        client->next_response++;
    }
}
                    
                
int main(int argc, char** argv, char** envp) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <number_of_threads>\n", argv[0]);
        return EXIT_FAILURE;
    }
    int nthreads = atoi(argv[1]);

    queue task_queue;
    queue_init(&task_queue);

    if (thread_pool_init(nthreads, &task_queue) == -1) {
        fprintf(stderr, "thread pool init failed\n");
        exit(EXIT_FAILURE);
    }
    object_store_init();
    response_store_init();
    signal(SIGPIPE, SIG_IGN);
    
    setup_signal_handler();

    epfd = epoll_create1(0);
    if (epfd == -1) {
        perror("epoll_create1");
        exit(EXIT_FAILURE);
    }

    printf("Server PID: %d\n", getpid());
    fflush(stdout);

    struct epoll_event events[MAX_EVENTS]; // Buffer for epoll events  
    
    while(1){ 
        // Check if there's a pending client connection request
        if (pending_client != 0) {

            if (client_count >= MAX_CLIENTS) {

                fprintf(stderr,
                    "too many clients\n");}
            else{
                client_conn client = create_client_fifo(pending_client);
                client_conn *new_client;

                pthread_mutex_lock(&client_lock);
                
                clients[client_count] = client;
                new_client = &clients[client_count];
                client_count++;
                
                pthread_mutex_unlock(&client_lock);
                
                add_client_to_epoll(new_client); // Add the client's FIFO to epoll monitoring
                printf("Added client with PID %d (fd %d)\n", client.pid, client.fd_c2s);
                fflush(stdout);
                
            }
                // Reset pending client after setting up the FIFO and epoll monitoring
                pending_client = 0;
    }

        // Wait for events with a timeout to allow checking for new client connections
        int nfds = epoll_wait(epfd, events, MAX_EVENTS, 100);
        if (nfds == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("epoll_wait");
            exit(EXIT_FAILURE);
        }

        for (int i = 0; i < nfds; i++) {

            int fd = events[i].data.fd; // Get the file descriptor for the client FIFO
            
            client_conn *client = find_client_by_fd(fd);
            if (client == NULL) {
                fprintf(stderr, "Client not found for fd %d\n", fd);
                continue;
            }
            char buffer[256];
            ssize_t bytes_read = read(fd, buffer, sizeof(buffer) - 1);


            char fifo_c2s[PATH_MAX];
            char fifo_s2c[PATH_MAX];
            strcpy(fifo_c2s, client->FIFO_C2S);
            strcpy(fifo_s2c, client->FIFO_S2C);

            if (bytes_read > 0) {
                buffer[bytes_read] = '\0'; // Null-terminate the buffer
                printf("Received from client (fd %d): %s\n", fd, buffer);
                fflush(stdout);
                
                char *saveptr = NULL;
                char *line = strtok_r(buffer, "\n", &saveptr);
                
                while (line!= NULL){
                    char request[256];
                    snprintf(request, sizeof(request), "%s\n", line);
                
                    rpc_type type = parse_client_request(request);
               
                
                if (client->disconnected) {
                    line = strtok_r(NULL, "\n", &saveptr);
                    continue;
                }

                if (type == RPC_LOGIN) {
                    handle_login_main(client, request);
                    if (client->disconnected) {
                    epoll_ctl(epfd, EPOLL_CTL_DEL, client->fd_c2s, NULL);
                }
                }else if(type == RPC_DISCONNECT) {
                    handle_disconnect_main(client);
                    epoll_ctl(epfd, EPOLL_CTL_DEL, client->fd_c2s, NULL);
                }else{

                task t;

                t.client_pid = client->pid;
                t.fd_s2c = client->fd_s2c;
                t.seq = client->next_seq++;

                strncpy(t.username, client->username, sizeof(t.username) - 1);
                t.username[sizeof(t.username) - 1] = '\0';

                strncpy(t.request, buffer, sizeof(t.request) - 1);
                t.request[sizeof(t.request) - 1] = '\0';

                char response[RESPONSE_SIZE];
                response[0] = '\0';
                 
                execute_rpc(&t, response, sizeof(response));

                if (response[0] != '\0') {
                    store_response(t.client_pid, t.seq, response);
                }
                //enqueue(&task_queue, t);
                
             } 
             line = strtok_r(NULL, "\n", &saveptr);
            }
        }
             
             else if (bytes_read == 0) {
    

                
                if (client->disconnected) {
                    continue;
                }
                // Client has closed the connection
                printf("Client with PID %d closed the connection\n", client->pid);
                fflush(stdout);

                char fifo_c2s[PATH_MAX];
                char fifo_s2c[PATH_MAX];
                strcpy(fifo_c2s, client->FIFO_C2S); 
                strcpy(fifo_s2c, client->FIFO_S2C);

                remove_client_from_epoll(client);

                unlink(fifo_c2s);
                unlink(fifo_s2c);

                // Remove the client from the clients array
                pthread_mutex_lock(&client_lock);
                for (int j = 0; j < client_count; j++) {
                    if (clients[j].pid == client->pid) {
                        clients[j] = clients[client_count - 1]; // Replace with the last client
                        client_count--;
                        break;
                    }
                }
                pthread_mutex_unlock(&client_lock);
                continue;

            } else {
                    
                    perror("read");
                    continue;
                }
        }

        pthread_mutex_lock(&client_lock);
        for (int i = 0; i < client_count; i++) {
            flush_client_responses(&clients[i]);
        }
        pthread_mutex_unlock(&client_lock);
       
        // Check for clients that have been marked as disconnected and remove them after 1 second
        long long current_time = now_ms();
        pthread_mutex_lock(&client_lock);
        for (int i = 0; i < client_count; i++) {
        
        if (clients[i].disconnected &&
            current_time >= clients[i].disconnect_time_ms) {

            pid_t old_pid = clients[i].pid;

            char fifo_c2s[PATH_MAX];
            char fifo_s2c[PATH_MAX];

            strcpy(fifo_c2s, clients[i].FIFO_C2S);
            strcpy(fifo_s2c, clients[i].FIFO_S2C);

            printf("Removing disconnected client with PID %d\n", old_pid);
            fflush(stdout);

            remove_client_from_epoll(&clients[i]);

            unlink(fifo_c2s);
            unlink(fifo_s2c);

            clients[i] = clients[client_count - 1];
            client_count--;
            i--;

            printf("Unlinked FIFOs for client with PID %d\n", old_pid);
            fflush(stdout);
        }
    }
    pthread_mutex_unlock(&client_lock);
        }
    }


