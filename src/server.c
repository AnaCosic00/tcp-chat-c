#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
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

static volatile sig_atomic_t running = 1;

static void handle_sigint(int sig) {
    (void)sig;
    running = 0;
}

/* šalje poruku svima osim klijentu na indeksu skip_idx */
static void broadcast(struct pollfd *fds, int nfds, int skip_idx,
                      const char *msg, size_t len) {
    for (int i = 1; i < nfds; i++) {
        if (i == skip_idx) continue;
        if (send(fds[i].fd, msg, len, 0) < 0 &&
            errno != EPIPE && errno != ECONNRESET) {
            perror("send");
        }
        /* EPIPE/ECONNRESET: klijent je otišao, poll() će to uskoro javiti */
    }
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);       /* pisanje na zatvoreni socket ne ruši server */
    signal(SIGINT, handle_sigint);  /* Ctrl+C = uredno gašenje */

    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) { perror("socket"); return 1; }

    int opt = 1;
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt");
        close(listen_fd);
        return 1;
    }

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(PORT);

    if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(listen_fd);
        return 1;
    }
    if (listen(listen_fd, 10) < 0) {
        perror("listen");
        close(listen_fd);
        return 1;
    }

    printf("Server listening on port %d (Ctrl+C to stop)\n", PORT);

    struct pollfd fds[MAX_CLIENTS + 1] = {0};
    client_t clients[MAX_CLIENTS + 1] = {0};   /* clients[i] pripada fds[i] */
    int nfds = 1;
    fds[0].fd = listen_fd;
    fds[0].events = POLLIN;

    while (running) {
        if (poll(fds, nfds, -1) < 0) {
            if (errno == EINTR) continue;      /* prekinuto signalom, provjeri running */
            perror("poll");
            break;
        }

        /* novi klijent */
        if (fds[0].revents & POLLIN) {
            int cfd = accept(listen_fd, NULL, NULL);
            if (cfd < 0) {
                if (errno != EINTR) perror("accept");
            } else if (nfds > MAX_CLIENTS) {
                printf("Server full, rejecting client\n");
                const char *msg = "Server full\n";
                send(cfd, msg, strlen(msg), 0);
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

            if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;

            if (n <= 0) {
                /* 0 = uredan prekid, <0 = greška: u oba slučaja ga uklanjamo */
                if (n < 0) perror("recv");
                printf("Client disconnected (fd=%d)\n", fds[i].fd);
                if (clients[i].has_nick) {
                    char out[BUF_SIZE];
                    int len = snprintf(out, sizeof(out),
                                       "* %s je otišao/la\n", clients[i].nick);
                    broadcast(fds, nfds, i, out, (size_t)len);
                }
                close(fds[i].fd);
                fds[i] = fds[nfds - 1];         /* zadnji preuzima mjesto */
                clients[i] = clients[nfds - 1];
                nfds--;
                i--;                            /* provjeri taj indeks ponovno */
                continue;
            }

            buf[n] = '\0';
            buf[strcspn(buf, "\r\n")] = '\0';   /* odreži novi red */
            if (buf[0] == '\0') continue;       /* prazna linija, ignoriraj */

            char out[BUF_SIZE + 64];
            int len;

            if (!clients[i].has_nick) {
                /* prva poruka je nadimak (skraćuje se na 31 znak) */
                snprintf(clients[i].nick, sizeof(clients[i].nick), "%.*s",
         (int)sizeof(clients[i].nick) - 1, buf);
                clients[i].has_nick = 1;
                len = snprintf(out, sizeof(out),
                               "* %s se pridružio/la\n", clients[i].nick);
            } else {
                len = snprintf(out, sizeof(out),
                               "[%s] %s\n", clients[i].nick, buf);
            }
            if (len < 0) continue;
            if ((size_t)len >= sizeof(out)) len = (int)sizeof(out) - 1;
            broadcast(fds, nfds, i, out, (size_t)len);
        }
    }

    printf("\nShutting down...\n");
    for (int i = 0; i < nfds; i++) close(fds[i].fd);
    return 0;
}