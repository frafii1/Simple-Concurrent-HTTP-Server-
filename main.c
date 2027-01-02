#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/wait.h>

// definiuje rozmiar buffera
#define BUFFER_SIZE 1024

// funkcja zapewniająca poprawne wysłanie wszystkich danych z bufora serwera do klienta
int sendAll(int cfd, const char *buf, size_t size) {
    size_t left = size;  // ile bajtów zostało do wysłania

    while (left > 0) {
        ssize_t rc = send(cfd, buf, left, MSG_NOSIGNAL);

        if (rc <= 0) {
            return -1;  // błąd wysyłania
        }

        buf = buf + rc;    
        left = left - rc;  // tyle jeszcze zostało
    }

    return 0;
}

// obsluga metody GET 
void getHTML(int cfd, const char *file) {
    FILE *htmlFILE = fopen(file, "r");
    char buf[BUFFER_SIZE];
    char date[64];
    char header[256];
    size_t bytesRead;
    struct stat fileInfo;

    // pobranie aktualnej daty i czasu
    time_t currentTime = time(NULL);
    strftime(date, sizeof(date), "%a, %d %b %Y %H:%M:%S GMT", gmtime(&currentTime));

    if (htmlFILE == NULL) {
        snprintf(header, sizeof(header), "HTTP/1.1 404 Not Found\r\nDate: %s\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", date);
        sendAll(cfd, header, strlen(header));
        return;
    }

    // pobranie informacji o pliku
    fstat(fileno(htmlFILE), &fileInfo);

    // wysłanie nagłówka HTTP
    snprintf(header, sizeof(header), "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nDate: %s\r\nContent-Length: %ld\r\nConnection: close\r\n\r\n", date, (long)fileInfo.st_size);
    sendAll(cfd, header, strlen(header));
    while ((bytesRead = fread(buf, 1, sizeof(buf), htmlFILE)) > 0) {
        sendAll(cfd, buf, bytesRead);
    }

    fclose(htmlFILE);
}

// obsluga metody POST
void postHTML(int cfd, const char *file, const char *request) {
    char *body = strstr(request, "\r\n\r\n");
    char response[512];
    char date[64];
    FILE *htmlFILE = fopen(file, "ab");

    // pobranie aktualnej daty i czasu
    time_t currentTime = time(NULL);
    strftime(date, sizeof(date), "%a, %d %b %Y %H:%M:%S GMT", gmtime(&currentTime));

    if(!htmlFILE) {
        snprintf(response, sizeof(response),
        "HTTP/1.1 500 Internal Server Error\r\nDate: %s\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", date);
        sendAll(cfd, response, strlen(response));
        return;
    }

    if(body) {
        fwrite(body + 4, 1, strlen(body + 4), htmlFILE);
    }

    snprintf(response, sizeof(response), "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nDate: %s\r\nContent-Length: %ld\r\nConnection: close\r\n\r\n", date);
    sendAll(cfd, response, strlen(response));

    fclose(htmlFILE);
}

// obsluga żądania HTTP klienta
void handleRequest(int cfd) {
    char buf[BUFFER_SIZE];
    char method[16];
    char requestedPath[256];
    char httpVersion[16];
    ssize_t rc;

    // odebranie danych od klienta
    rc = recv(cfd, buf, sizeof(buf) - 1, 0);

    if (rc <= 0) {
        return;
    }

    buf[rc] = '\0';

    // odczytanie pierwszej linii zadania HTTP
    if (sscanf(buf, "%15s %255s %15s", method, requestedPath, httpVersion) != 3) {
        return;
    }

    printf("[PID: %d] %s %s %s\n", getpid(), method, requestedPath, httpVersion);

    // obsluga strony glownej
    if (strcmp(requestedPath, "/") != 0 && strcmp(requestedPath, "/index.html") != 0) {
        const char *notFound = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        sendAll(cfd, notFound, strlen(notFound));
        return;
    }

    // rozpoznanie metody HTTP
    if (strcmp(method, "GET") == 0) {
        getHTML(cfd, "index.html");
    }
    else if (strcmp(method, "POST") == 0) {
        postHTML(cfd, "index.html", buf);
    }
    else {
        const char *error = "HTTP/1.1 405 Method Not Allowed\r\nAllow: GET, POST\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        sendAll(cfd, error, strlen(error));
    }
}

void childend(int signo) { wait(NULL); }

int main (void) {
    int sfd, cfd, on = 1;
    char buf[BUFFER_SIZE];
    pid_t pid;
    socklen_t sl;
    struct sockaddr_in caddr, saddr;

    signal(SIGCHLD, childend);
    memset(&saddr, 0, sizeof(saddr));
    
    saddr.sin_family = AF_INET;
    saddr.sin_port = htons(9090);
    saddr.sin_addr.s_addr = INADDR_ANY;
    sfd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    setsockopt(sfd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));

    bind(sfd, (struct sockaddr*) &saddr, sizeof(saddr));
    listen(sfd, 10);

    while(true) { 
        sl = sizeof(caddr);
        cfd = accept(sfd, (struct sockaddr *)&caddr, &sl);
        pid = fork();
        if (pid == 0) {
            close(sfd);
            printf("[PID: %d] Nowe polaczenie z %s:%d\n", getpid(), inet_ntoa(caddr.sin_addr), ntohs(caddr.sin_port));  

            //odbieranie danych od klienta
            handleRequest(cfd);
            close(cfd);
            return 0;
        }

        close(cfd);
    }

    return 0;
}
