
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>
#include <string.h>
#include <limits.h>
#include <fcntl.h>

typedef struct client_conn {
    pid_t pid;
    int fd_c2s; 
    int fd_s2c;

    int authorized; // Flag to indicate if the client is authorized

    char username[100]; // Store the username
}client_conn;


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

static void open_fifos(client_conn *client) {
    char FIFO_C2S[PATH_MAX];
    char FIFO_S2C[PATH_MAX];
    snprintf(FIFO_C2S, sizeof(FIFO_C2S), "./FIFO_C2S_%d", client->pid);
    snprintf(FIFO_S2C, sizeof(FIFO_S2C), "./FIFO_S2C_%d", client->pid);

    client->fd_c2s = open(FIFO_C2S, O_RDWR);  // write only
    if (client->fd_c2s == -1) {
        perror("open C2S");
        exit(EXIT_FAILURE);
    }
    client->fd_s2c = open(FIFO_S2C, O_RDWR);  // read only
    if (client->fd_s2c == -1) {
        perror("open S2C");
        close(client->fd_c2s); // Clean up the first FIFO if the second one fails
        exit(EXIT_FAILURE);
    }
}

static void user_balance(client_conn *client, char* buffer){
    if (strncmp(buffer, "Reject BALANCE", strlen("Reject BALANCE")) == 0) {
        
        printf("Reject BALANCE\n");
        fflush(stdout);
        close(client->fd_c2s);
        close(client->fd_s2c);
        exit(EXIT_FAILURE);
    } else if(strncmp(buffer,"Reject UNAUTHORISED",strlen("Reject UNAUTHORISED")) == 0){
        printf("Reject UNAUTHORISED\n");
        fflush(stdout);
        close(client->fd_c2s);
        close(client->fd_s2c);
        exit(EXIT_FAILURE);
    }else {
        int balance = atoi(buffer);
        client->authorized = 1; // Mark the client as authorized
        printf(
            "Welcome %s. "
            "Your balance is %d\n",
            client->username,
            balance
        );

        fflush(stdout);
    }
}

int handle_response(client_conn *client, char *buffer) {

    // error cases
    if (strcmp(buffer, "-1\n") == 0) {
        printf("RPC Failed\n");
        fflush(stdout);
        return 1;
    }

    if (strcmp(buffer, "-2\n") == 0) {
        printf("Value error\n");
        fflush(stdout);
        return 1;
    }

    if (strcmp(buffer, "-3\n") == 0) {
        printf("Internal error\n");
        fflush(stdout);
        return 1;
    }

    // success numeric
    long long val;
    if (sscanf(buffer, "%lld", &val) == 1) {
        printf("Success %lld\n", val);
    } else {
        printf("Success\n");
    }

    fflush(stdout);
    return 1;
}

static void main_loop(client_conn *client) {
    char input[256];
    char buffer[256];

    while (1) {

        if (fgets(input, sizeof(input), stdin) == NULL)
            break;

        if (write(client->fd_c2s, input, strlen(input)) == -1)
            break;
        
        if (strncmp(input, "Disconnect", strlen("Disconnect")) == 0) {
        break;
    }

        ssize_t n = read(client->fd_s2c, buffer, sizeof(buffer) - 1);
        if (n <= 0)
            break;

        buffer[n] = '\0';

        if (!handle_response(client, buffer))
            break;
    }
    return;
}


int main(int argc, char** argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <server pid>\n", argv[0]);
        return EXIT_FAILURE;
    }

    pid_t server_pid = atoi(argv[1]);

    setup_signal_handler();

    client_conn client;
    memset(&client, 0, sizeof(client));

    client.pid = getpid();


    // client -> server handshake: create FIFOs and signal server
    if (kill(server_pid, SIGUSR1) == -1) {
        perror("kill SIGUSR1");
        exit(EXIT_FAILURE);
    }

    // Wait for the server to signal that the FIFOs are ready
    while (!file) {
        pause();
    }  
    
    open_fifos(&client);

    // Enter Username
    char login_msg[256];
    memset(login_msg, 0, sizeof(login_msg));

    if (fgets(login_msg, sizeof(login_msg), stdin) == NULL) {
        perror("fgets");
        close(client.fd_c2s);
        close(client.fd_s2c);
        exit(EXIT_FAILURE);
    }
    // Remove newline character from the end of the username if present
    size_t len = strlen(login_msg);
    if (len > 0 && login_msg[len - 1] == '\n') {
        login_msg[len - 1] = '\0';
    }
    char cmd[32];
    memset(cmd, 0, sizeof(cmd));

    if (sscanf(login_msg, "%31s %99s", cmd, client.username) != 2) {
        fprintf(stderr, "Invalid input format. Expected: Login <username>\n");
        close(client.fd_c2s);
        close(client.fd_s2c);
        exit(EXIT_FAILURE);
    }
    
    if (strcmp(cmd, "Login") != 0) {
        printf("Not logged in\n");
        fflush(stdout);

        close(client.fd_c2s);
        close(client.fd_s2c);
        exit(EXIT_FAILURE);
    }
    strcat(login_msg, "\n"); // Add newline character to the end of the login message
    ssize_t bytes_write = write(client.fd_c2s, login_msg, strlen(login_msg)); // Send login message to server
    if (bytes_write == -1) {
        perror("write username");   
        close(client.fd_c2s);
        close(client.fd_s2c);
        exit(EXIT_FAILURE);
    }

    char buffer[256];
    ssize_t n = read(client.fd_s2c, buffer, sizeof(buffer) - 1); // Wait for server's response to login
    if (n <= 0) {
        perror("read login response");
        close(client.fd_c2s);
        close(client.fd_s2c);
        exit(EXIT_FAILURE);
    }   
    buffer[n] = '\0';
    user_balance(&client, buffer);
     // Wait for the server's response to the login attempt


        

    main_loop(&client);

    close(client.fd_c2s);
    close(client.fd_s2c);
    exit(EXIT_FAILURE);
    
}
