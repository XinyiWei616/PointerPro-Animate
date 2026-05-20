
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
#include <time.h>

#define MAX_EVENTS 10
#define MAX_CLIENTS 100
#define MAX_CANVASES 1024
#define MAX_SPRITES 4096
#define MAX_PLACEMENTS 8192
// sprite handler
typedef struct {
    uint64_t id;
    struct sprite *sprite;
    pid_t owner;
    int in_use;
} sprite_entry;

// canvas handler
typedef struct {
    uint64_t id;
    struct canvas *canvas;
    pid_t owner;
    int in_use;

} canvas_entry;

// placement handler
typedef struct {
    uint64_t id;
    struct sprite_placement *placement;
    pid_t owner;
    int in_use;
} placement_entry;

typedef struct client_conn {
    pid_t pid;
    int fd_c2s; 
    int fd_s2c;
    
    char FIFO_C2S[PATH_MAX];
    char FIFO_S2C[PATH_MAX];

    time_t disconnect_time; // Time when the client disconnected
    int disconnected; // Flag to indicate if the client is disconnected
}client_conn;

typedef struct user_info {
    char username[100];
    int balance;
} user_info;

static uint64_t next_id = 1; // Global variable to generate unique IDs for sprites, canvases, and placements
static canvas_entry canvases[MAX_CANVASES];
static sprite_entry sprites[MAX_SPRITES];
static placement_entry placements[MAX_PLACEMENTS];

static volatile sig_atomic_t pending_client = 0;
static int epfd; // epoll file descriptor

static client_conn clients[MAX_CLIENTS]; // Array to store client connections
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
    for (int i = 0; i < client_count; i++) {
        if (clients[i].fd_c2s == fd) {
            return &clients[i];
        }
    }
    return NULL;
}

static int check_user(char *username) 
{   
    FILE *file = fopen("users.txt", "r");
    if (file == NULL) {
        perror("fopen");
        return 0;
    }
    char line[256];
    int found = 0;
    user_info users;
    memset(&users, 0, sizeof(users)); // Initialize the user_info structure

    while (fgets(line, sizeof(line), file)) {
        line[strcspn(line, "\n")] = '\0'; // Remove trailing newline
        if (sscanf(line, "%s %d", users.username, &users.balance) != 2) {
            fprintf(stderr, "Invalid line in users.txt: %s\n", line);
            continue;
        }else{
        if (strcmp(users.username, username) == 0 && users.balance >0) {
 
            found = users.balance; // User found with a positive balance
            break;
        }
        else if (strcmp(users.username, username) == 0 && users.balance <= 0) {
            found = -1; // User found but balance is zero or negative
            break;
        }
        else if (strcmp(users.username, username)!= 0){
            found = 0; // User not found
        }
        }
    }

    fclose(file);
    return found;
}

static void handle_create_canvas(client_conn *client, char *buffer) {
        size_t width, height;
        unsigned color;

        if (sscanf(buffer, "create_canvas %zu %zu %u", &width, &height, &color) != 3) {
            write(client->fd_s2c, "-1\n", 3);
            return;
        }

        struct canvas *new_canvas = animate_create_canvas(width, height, color);
        if (new_canvas == NULL) {
            write(client->fd_s2c, "-3\n", 3);
            return;
        }

        uint64_t handle = next_id++;

        int slot = -1;
        for (int i = 0; i < MAX_CANVASES; i++) {
            if (!canvases[i].in_use) {
                slot = i;
                break;
            }
        }
        if (slot == -1) {
            write(client->fd_s2c, "-3\n", 3);
            return;
            }
        
        canvases[slot].in_use = 1;
        canvases[slot].id = handle;
        canvases[slot].canvas = new_canvas;
        canvases[slot].owner = client->pid;

        char response[64];
        snprintf(response, sizeof(response), "%lu\n", handle);
        write(client->fd_s2c, response, strlen(response)); // Send the canvas handle back to the client
}

static void handle_login(client_conn *client, char *buffer) {
    char username[100]; 
    if (sscanf(buffer, "Login %99s",username) != 1){
        write(client->fd_s2c, "Reject UNAUTHORISED\n", strlen("Reject UNAUTHORISED\n")); // Send rejection message to client
        return;
    }
        int balance = check_user(username);

        if (balance > 0) {
            char balance_str[64];
            snprintf(balance_str, sizeof(balance_str), "%d\n", balance);
            
            write(client->fd_s2c, balance_str, strlen(balance_str)); // Send balance to client
        }
        else if(balance == -1){
            write(client->fd_s2c, "Reject BALANCE\n", strlen("Reject BALANCE\n")); // Send rejection message to client"));
            client->disconnected = 1; // Mark the client as disconnected
            client->disconnect_time = time(NULL) + 1; // Record the time of disconnection
        }
        else {
            write(client->fd_s2c, "Reject UNAUTHORISED\n", strlen("Reject UNAUTHORISED\n")); // Send rejection message to client
            client->disconnected = 1; // Mark the client as disconnected
            client->disconnect_time = time(NULL) + 1; 
        }
    }
                    
                
    

int main(int argc, char** argv, char** envp) {
    signal(SIGPIPE, SIG_IGN);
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

    struct epoll_event events[MAX_EVENTS]; // Buffer for epoll events  
    
    while(1){ 
        // Check if there's a pending client connection request
        if (pending_client != 0) {

            if (client_count >= MAX_CLIENTS) {

                fprintf(stderr,
                    "too many clients\n");}
            else{
                client_conn client = create_client_fifo(pending_client);
                clients[client_count++] = client; // Store the client connection in the array
                add_client_to_epoll(&clients[client_count - 1]); // Add the client's FIFO to epoll monitoring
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
                
                char cmd[32];
                sscanf(buffer, "%31s", cmd);
                
                // authentication part
                if(strcmp(cmd, "Login") == 0) {
                    handle_login(client, buffer);
                }
                
                else if (strcmp(cmd, "create_canvas") == 0) {
                    handle_create_canvas(client, buffer);
                    }
                
                    
                else if (strcmp(cmd, "Disconnect") == 0) {
                    
                    printf("Client with PID %d disconnected\n", client->pid);
                    fflush(stdout);
                    remove_client_from_epoll(client);

                    unlink(fifo_c2s);
                    unlink(fifo_s2c);

                    // Remove the client from the clients array
                    for (int j = 0; j < client_count; j++) {
                        if (clients[j].pid == client->pid) {
                            clients[j] = clients[client_count - 1]; // Replace with the last client
                            client_count--;
                            break;
                        }
                    }
                }
             } else if (bytes_read == 0) {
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
                for (int j = 0; j < client_count; j++) {
                    if (clients[j].pid == client->pid) {
                        clients[j] = clients[client_count - 1]; // Replace with the last client
                        client_count--;
                        break;
                    }
                }
                continue;

            } else {
                    
                    perror("read");
                    continue;
                }
        }
       
        // Check for clients that have been marked as disconnected and remove them after 1 second
        time_t current_time = time(NULL);
        for (int i = 0; i < client_count; i++) {
            if (clients[i].disconnected && current_time >= clients[i].disconnect_time) {
                printf("Removing disconnected client with PID %d\n", clients[i].pid);
                remove_client_from_epoll(&clients[i]);
                // Remove the client from the clients array
                for (int j = 0; j < client_count; j++) {
                    if (clients[j].pid == clients[i].pid) {
                        clients[j] = clients[client_count - 1]; // Replace with the last client
                        client_count--;
                        break;  
                    }
                }
                // Unlink the FIFOs for the disconnected client
                unlink(clients[i].FIFO_C2S);
                unlink(clients[i].FIFO_S2C);

                clients[i].disconnected = 1; // Reset the disconnected flag

                printf("Unlinked FIFOs for client with PID %d\n", clients[i].pid);
                fflush(stdout);
}
        }

       
    }
    return 0; 
}


    
