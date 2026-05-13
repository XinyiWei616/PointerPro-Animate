
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>
#include <string.h>
#include <limits.h>
#include <fcntl.h>

static volatile sig_atomic_t file = 0;
static void sigusr2_handler(int sig, siginfo_t *info, void *ucontext) {
    (void)sig;
    (void)ucontext;
    (void)info;
    file = 1; // Set the flag to indicate that the signal was received
}

static void setup_signal_handler(){
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = sigusr2_handler;
    sa.sa_flags = SA_SIGINFO;
    sigaddset(&sa.sa_mask, SIGINT);

    if (sigaction(SIGUSR2, &sa, NULL) == -1) {
        perror("sigaction");
        exit(EXIT_FAILURE);
    }   
}

static void open_fifos(pid_t server_pid){
    char FIFO_C2S[PATH_MAX];
    char FIFO_S2C[PATH_MAX];
    snprintf(FIFO_C2S, sizeof(FIFO_C2S), "/tmp/animate_c2s_%d", server_pid);
    snprintf(FIFO_S2C, sizeof(FIFO_S2C), "/tmp/animate_s2c_%d", server_pid);

    int fd_c2s = open(FIFO_C2S, O_WRONLY);
    if (fd_c2s == -1) {
        perror("open C2S");
        exit(EXIT_FAILURE);
    }
    int fd_s2c = open(FIFO_S2C, O_RDONLY);
    if (fd_s2c == -1) {
        perror("open S2C");
        close(fd_c2s); // Clean up the first FIFO if the second one fails
        exit(EXIT_FAILURE);
    }
}
int main(int argc, char** argv, char** envp) {
    if (argc != 2){
        perror("No number of threads provided");
        return EXIT_FAILURE;
    }
    setup_signal_handler();
    pid_t client_pid = getpid();
    printf("Client PID: %d\n", client_pid);
    if (kill(client_pid, SIGUSR2) == -1) {
        perror("kill");
        exit(EXIT_FAILURE);
    }
    return 0;
}
