
#include "animate/animate.h"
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

#define MAX_EVENTS 10
#define MAX_CLIENTS 100

struct client_conn {
    pid_t pid;
    int fd_c2s; 
    int fd_s2c;
};

static volatile sig_atomic_t pending_client = 0;
static int epfd; // epoll file descriptor

static struct client_conn clients[MAX_CLIENTS]; // Array to store client connections
static int client_count = 0; // Counter for the number of connected clients
struct epoll_event ev; // Event structure for epoll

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

static struct client_conn create_client_fifo(pid_t client_pid){
    struct client_conn conn;

    char FIFO_C2S[PATH_MAX];
    char FIFO_S2C[PATH_MAX];
    snprintf(FIFO_C2S, sizeof(FIFO_C2S), "/tmp/animate_c2s_%d", client_pid);
    snprintf(FIFO_S2C, sizeof(FIFO_S2C), "/tmp/animate_s2c_%d", client_pid);
    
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
    
    

    int fd_c2s = open(FIFO_C2S, O_RDWR | O_NONBLOCK);
    if (fd_c2s == -1) {
        perror("open C2S");
        unlink(FIFO_C2S);
        unlink(FIFO_S2C);
        exit(EXIT_FAILURE); 
    }
    int fd_s2c = open(FIFO_S2C, O_WRONLY | O_NONBLOCK);
    if (fd_s2c == -1) {
        perror("open S2C");
        close(fd_c2s); // Clean up the first FIFO if the second one fails
        unlink(FIFO_C2S);
        unlink(FIFO_S2C);
        exit(EXIT_FAILURE);
    }

    // Return the file descriptor for the client-to-server FIFO to be monitored by epoll
    struct client_conn client;
    client.pid = client_pid;
    client.fd_c2s = fd_c2s;
    client.fd_s2c = fd_s2c;
    return client;
}

static void add_client_to_epoll(struct client_conn *client) {
    ev.events = EPOLLIN; // Monitor for input events
    ev.data.fd = client->fd_c2s; // Store the client's FIFO file descriptor in the event data
    if (epoll_ctl(epfd, EPOLL_CTL_ADD, client->fd_c2s, &ev) == -1) {
        perror("epoll_ctl");
        close(client->fd_c2s);
        close(client->fd_s2c);
        exit(EXIT_FAILURE);
    }
}

static void remove_client_from_epoll(struct client_conn *client) {
    if (epoll_ctl(epfd, EPOLL_CTL_DEL, client->fd_c2s, NULL) == -1) {
        perror("epoll_ctl DEL");
    }
    close(client->fd_c2s);
    close(client->fd_s2c);

    printf("Removed client with PID %d\n", client->pid);

    fflush(stdout);
}

static client_conn* find_client_by_fd(int fd) {
    for (int i = 0; i < client_count; i++) {
        if (clients[i].fd_c2s == fd) {
            return &clients[i];
        }
    }
    return NULL;
}

int main(int argc, char** argv, char** envp) {
    if (argc != 2){
        perror("No number of threads provided");
        return EXIT_FAILURE;
    }
    setup_signal_handler();

    epfd = epoll_create1(0);
    if (epfd == -1) {
        perror("epoll_create1");
        exit(EXIT_FAILURE);
    }

    printf("Server PID: %d\n", getpid());
    fflush(stdout);

    epoll_event events[MAX_EVENTS]; // Buffer for epoll events  
    while(1){ 
        // Check if there's a pending client connection request
        if (pending_client != 0) {

            if (client_count >= MAX_CLIENTS) {

                fprintf(stderr,
                    "too many clients\n");}
            else{
                struct client_conn client = create_client_fifo(pending_client);
                clients[client_count++] = client; // Store the client connection in the array
                add_client_to_epoll(&client);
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
            conn *client = find_client_by_fd(fd);
            if (client == NULL) {
                fprintf(stderr, "Client not found for fd %d\n", fd);
                continue;
            }
            char buffer[256];
            ssize_t bytes_read = read(fd, buffer, sizeof(buffer) - 1);
            if (bytes_read > 0) {
                buffer[bytes_read] = '\0'; // Null-terminate the buffer
                printf("Received from client (fd %d): %s\n", fd, buffer);
                fflush(stdout);
            }
            remove_client_from_epoll(client);
            printf("Closed connection with client PID %d\n", client->pid);
            fflush(stdout);
        }
        
    }
    return 0;
}

