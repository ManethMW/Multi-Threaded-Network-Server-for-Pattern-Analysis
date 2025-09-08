#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <getopt.h>
#include <errno.h>
#include <fcntl.h>

// Define a structure for linked list nodes
struct Node {
    char message[1024];
    struct Node* next;
    struct Node* book_next;
};


// Global variables
struct Node* books[100]; // An array to keep track of book heads

struct Node* shared_message_list = NULL;
int book_index = 1; // Index to keep track of the current book
pthread_mutex_t list_mutex[100]; // An array of mutexes for each book

// Function adds messages to the linked lists, including adding explicit links between books through the heads stored in the books array
void addMessage(int book_number, char* message) {
    printf("reading %s", books[book_number]->message);
    // create new node
    struct Node* new_node = (struct Node*)malloc(sizeof(struct Node));
    strncpy(new_node->message, message, sizeof(new_node->message));
    new_node->next = NULL;
    new_node->book_next = NULL;
    
    pthread_mutex_lock(&list_mutex[book_number]);

    if (books[book_number] == NULL) {
        books[book_number] = new_node; // Initialize the linked list for the book
    } else {
        struct Node* current_book = books[book_number];
        while (current_book->book_next != NULL) {
            current_book = current_book->book_next;
        }
        current_book->book_next = new_node;
    }

    if (shared_message_list == NULL) {
        shared_message_list = new_node;
    } else {
        struct Node* current = shared_message_list;
        while (current->next != NULL) {
            current = current->next;
        } 
        current->next = new_node;
    }

    pthread_mutex_unlock(&list_mutex[book_number]);

}

// Function to save a book to a file
void saveBook(int book_number) {
    printf("Saving %s", books[book_number]->message);
    char filename[100];
    snprintf(filename, sizeof(filename), "book_%02d.txt", book_number);

    FILE* book_file = fopen(filename, "w");
    if (book_file == NULL) {
        perror("Error opening book file");
        return;
    }

    // Lock the mutex for the specific book
    pthread_mutex_lock(&list_mutex[book_number]);

    struct Node* current = books[book_number];
    while (current != NULL) {
        fprintf(book_file, "%s\n", current->message);
        current = current->book_next;
    }

    // Unlock the mutex
    pthread_mutex_unlock(&list_mutex[book_number]);

    fclose(book_file);
}



void* handleClient(void* client_socket) {
    int client_sock = *((int*)client_socket);
    free(client_socket);

    int client_book_index = book_index;
    book_index = (book_index + 1) % 100; // Cycle through the array of books

    // Set the socket to non-blocking mode
    // int flags = fcntl(client_sock, F_GETFL, 0);
    // fcntl(client_sock, F_SETFL, flags | O_NONBLOCK);

    // Handle client communication
    char buffer[1024];
    ssize_t bytes_received;

    while ((bytes_received = recv(client_sock, buffer, sizeof(buffer), 0)) > 0) {
        buffer[bytes_received] = '\0';

        addMessage(client_book_index, buffer);
        
        //printf("Received from the client: %s", buffer);
    }

    if (bytes_received == 0) {
        // Save the received book 
        saveBook(client_book_index);
        close(client_sock);
    }

    

    return NULL;
}



int main(int argc, char *argv[]) {
    // Initialize the array of mutexes
    for (int i = 0; i < 100; i++) {
        pthread_mutex_init(&list_mutex[i], NULL);
    }

    for (int i = 0; i < 100; i++) {
    books[i] = NULL;
    }

    int opt;
    int port = 12345; // Default value, set to 12345
    char pattern[256] = ""; // Default pattern

    while ((opt = getopt(argc, argv, "l:p:")) != -1) {
        switch (opt) {
            case 'l':
                port = atoi(optarg);
                break;
            case 'p':
                strncpy(pattern, optarg, sizeof(pattern));
                break;
            default:
                fprintf(stderr, "Usage: %s -l <port> -p <pattern>\n", argv[0]);
                exit(EXIT_FAILURE);
        }
    }

    int server_sock, client_sock;
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_len = sizeof(client_addr);
    pthread_t thread_id;

    if (port <= 1024) {
        fprintf(stderr, "Error: Port number must be greater than 1024.\n");
        return 1;
    }

    server_sock = socket(AF_INET, SOCK_STREAM, 0);
    if (server_sock < 0) {
        perror("Error opening socket");
        return 1;
    }

    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);

    if (bind(server_sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("Error binding socket");
        return 1;
    }

    listen(server_sock, 5);

    printf("Server listening on port %d...\n", port);

    while (1) {
        client_sock = accept(server_sock, (struct sockaddr *)&client_addr, &client_len);
        if (client_sock < 0) {
            perror("Error accepting client connection");
            continue;
        }

        int *client_sock_ptr = malloc(sizeof(int));
        *client_sock_ptr = client_sock;

        if (pthread_create(&thread_id, NULL, handleClient, client_sock_ptr) != 0) {
            perror("Error creating thread");
            return 1;
        }
    }

    close(server_sock);

    return 0;
}
