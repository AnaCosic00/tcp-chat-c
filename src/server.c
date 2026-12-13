#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>

#define PORT 8080
#define MAX_CLIENTS 32
#define BUF_SIZE 1024

int main(void) {
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) { perror("socket"); return 1; }

    int opt = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(PORT);

    if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind"); return 1;
    }
    if (listen(listen_fd, 10) < 0) { perror("listen"); return 1; }

    printf("Server listening on port %d\n", PORT);

    struct pollfd fds[MAX_CLIENTS + 1] = {0};
    int nfds = 1;
    fds[0].fd = listen_fd;
    fds[0].events = POLLIN;

    while (1) {
        if (poll(fds, nfds, -1) < 0) { perror("poll"); break; }

        /* novi klijent */
        if (fds[0].revents & POLLIN) {
            int cfd = accept(listen_fd, NULL, NULL);
            if (cfd < 0) {
                perror("accept");
            } else if (nfds > MAX_CLIENTS) {
                printf("Server full, rejecting client\n");
                close(cfd);
            } else {
                fds[nfds].fd = cfd;
                fds[nfds].events = POLLIN;
                fds[nfds].revents = 0;
                nfds++;
                printf("Client connected (fd=%d), total: %d\n", cfd, nfds - 1);
            }
        }

        /* podaci od postojećih klijenata */
        for (int i = 1; i < nfds; i++) {
            if (fds[i].revents & (POLLIN | POLLHUP | POLLERR)) {
                char buf[BUF_SIZE];
                ssize_t n = recv(fds[i].fd, buf, sizeof(buf), 0);
                if (n <= 0) {
                    printf("Client disconnected (fd=%d)\n", fds[i].fd);
                    close(fds[i].fd);
                    fds[i] = fds[nfds - 1];  /* zadnji preuzima mjesto */
                    nfds--;
                    i--;                     /* provjeri taj indeks ponovno */
                } else {
                    send(fds[i].fd, buf, n, 0);  /* echo */
                }
            }
        }
    }

    close(listen_fd);
    return 0;
}