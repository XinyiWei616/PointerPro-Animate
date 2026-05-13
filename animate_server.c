
#include "animate/animate.h"
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>
#include <string.h>
#include <limits.h>
static volatile sig_atomic_t pending_client = 0;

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

static void create_client_fifo(pid_t client_pid){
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
}
int main(int argc, char** argv, char** envp) {
    if (argc != 2){
        perror("No number of threads provided");
        return EXIT_FAILURE;
    }
    setup_signal_handler();

    printf("Server PID: %d\n", getpid());
    fflush(stdout);

    while(1){
        pause(); // Wait for a signal to arrive
        if (pending_client != 0) {
            create_client_fifo(pending_client);
          
            pending_client = 0; // Reset after handling the client
        }
    }
    
    
    return 0;
}

