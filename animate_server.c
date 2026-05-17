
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

static volatile sig_atomic_t pending_client = 0;
static int epfd; // epoll file descriptor
struct epoll_event ev;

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

static int create_client_fifo(pid_t client_pid){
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

    if(kill(pending_client, SIGUSR2) == -1) {
        perror("kill");
        }

    int fd_c2s = open(FIFO_C2S, O_RDONLY | O_NONBLOCK);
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
    return fd_c2s; 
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

    epoll_event events[10]; // Buffer for epoll events  
    while(1){ 
        // Check if there's a pending client connection request
        if (pending_client != 0) {
            int fd_c2s = create_client_fifo(pending_client);
            ev.events = EPOLLIN; // Monitor for input events
            // Store the client's FIFO file descriptor in the event data 
            ev.data.fd = fd_c2s; 
            if (epoll_ctl(epfd, EPOLL_CTL_ADD, fd_c2s, &ev) == -1) {
                perror("epoll_ctl");
                close(fd_c2s);
                exit(EXIT_FAILURE);
            }
            // Reset pending client after setting up the FIFO and epoll monitoring
            pending_client = 0; 
        }
        
        // Wait for events with a timeout to allow checking for new client connections
        int nfds = epoll_wait(epfd, events, 10, 100); 
            perror("epoll_wait");
            exit(EXIT_FAILURE);
        }
        for (int i = 0; i < nfds; i++) {
            if (events[i].data.fd == -1) { // Check for signal event (using -1 as a marker)
                continue; // Skip signal events in this loop
            }
            int fd = events[i].data.fd; // Get the file descriptor for the client FIFO
            char buffer[256];
            ssize_t bytes_read = read(fd, buffer, sizeof(buffer) - 1);
            if (bytes_read > 0) {
                buffer[bytes_read] = '\0'; // Null-terminate the buffer
                printf("Received from client (fd %d): %s\n", fd, buffer);
          
            pending_client = 0; // Reset after handling the client
        
        

    }
        }
   
    
    
    return 0;
}

