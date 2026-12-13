#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>

#define PORT 8080
#define MAX_CLIENTS 32
#define BUF_SIZE 1024

typedef struct {
    char nick[32];
    int has_nick;
} client_t;

/* šalje poruku svima osim klijentu na indeksu skip_idx */
static void broadcast(struct pollfd *fds, int nfds, int skip_idx,
                      const char *msg, size_t len) {
    for (int i = 1; i < nfds; i++) {
        if (i != skip_idx) send(fds[i].fd, msg, len, 0);
    }
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);  /* da server ne padne ako pošaljemo mrtvom klijentu */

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
    client_t clients[MAX_CLIENTS + 1] = {0};  /* clients[i] pripada fds[i] */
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
                memset(&clients[nfds], 0, sizeof(client_t));
                nfds++;
                printf("Client connected (fd=%d), total: %d\n", cfd, nfds - 1);
            }
        }

        /* podaci od postojećih klijenata */
        for (int i = 1; i < nfds; i++) {
            if (!(fds[i].revents & (POLLIN | POLLHUP | POLLERR))) continue;

            char buf[BUF_SIZE + 1];
            ssize_t n = recv(fds[i].fd, buf, BUF_SIZE, 0);

            if (n <= 0) {
                /* klijent je otišao */
                printf("Client disconnected (fd=%d)\n", fds[i].fd);
                if (clients[i].has_nick) {
                    char out[BUF_SIZE];
                    int len = snprintf(out, sizeof(out),
                                       "* %s je otišao/la\n", clients[i].nick);
                    broadcast(fds, nfds, i, out, (size_t)len);
                }
                close(fds[i].fd);
                fds[i] = fds[nfds - 1];        /* zadnji preuzima mjesto */
                clients[i] = clients[nfds - 1];
                nfds--;
                i--;                           /* provjeri taj indeks ponovno */
                continue;
            }

            buf[n] = '\0';
            buf[strcspn(buf, "\r\n")] = '\0';  /* odreži novi red */
            if (buf[0] == '\0') continue;      /* prazna linija, ignoriraj */

            char out[BUF_SIZE + 64];
            int len;

            if (!clients[i].has_nick) {
                /* prva poruka je nadimak */
                snprintf(clients[i].nick, sizeof(clients[i].nick), "%s", buf);
                clients[i].has_nick = 1;
                len = snprintf(out, sizeof(out),
                               "* %s se pridružio/la\n", clients[i].nick);
            } else {
                len = snprintf(out, sizeof(out),
                               "[%s] %s\n", clients[i].nick, buf);
            }
            broadcast(fds, nfds, i, out, (size_t)len);
        }
    }

    close(listen_fd);
    return 0;
}