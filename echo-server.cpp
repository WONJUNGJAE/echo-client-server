#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __linux__
#include <arpa/inet.h>
#include <sys/socket.h>
#endif
#ifdef WIN32
#include <ws2tcpip.h>
#endif
#include <thread>
#include <mutex>
#include <vector>
#include <algorithm>

#ifdef WIN32
void myerror(const char* msg) { fprintf(stderr, "%s %lu\n", msg, GetLastError()); }
#else
void myerror(const char* msg) { fprintf(stderr, "%s %s %d\n", msg, strerror(errno), errno); }
#endif

void usage() {
    printf("echo-server\n\n");
    printf("syntax: echo-server <port> [-e] [-b]\n");
    printf("  -e : echo (only send client)\n");
    printf("  -b : broadcast (all client)\n");
    printf("sample: echo-server 1234 -e -b\n");
}




std::vector<int> clients;   
std::mutex clientsMutex;    

struct Param {
    bool echo{false};
    bool broadcast{false};
    uint16_t port{0};

    bool parse(int argc, char* argv[]) {
        for (int i = 1; i < argc;) {
            if (strcmp(argv[i], "-e") == 0) { echo = true; i++; continue; }
            if (strcmp(argv[i], "-b") == 0) { broadcast = true; i++; continue; }
            if (i < argc) port = atoi(argv[i++]);
        }
        return port != 0;
    }
} param;





void broadcastMsg(const char* buf, ssize_t len) {
    std::lock_guard<std::mutex> lock(clientsMutex); 
    for (int sd : clients) {
        ssize_t res = ::send(sd, buf, len, 0);
        if (res <= 0) {
            
            fprintf(stderr, "broadcast send failed sd=%d\n", sd);
        }
    }
}




void recvThread(int sd) {
    printf("connected: sd=%d\n", sd);
    fflush(stdout);

    static const int BUFSIZE = 65536;
    char buf[BUFSIZE];

    while (true) {
        ssize_t res = ::recv(sd, buf, BUFSIZE - 1, 0);
        if (res == 0 || res == -1) {
            
            fprintf(stderr, "recv return %zd sd=%d", res, sd);
            myerror(" ");
            break;
        }
        buf[res] = '\0';
        printf("sd=%d: %s", sd, buf);
        fflush(stdout);

        if (param.broadcast) {
            
            broadcastMsg(buf, res);
        } else if (param.echo) {
            
            res = ::send(sd, buf, res, 0);
            if (res == 0 || res == -1) {
                fprintf(stderr, "send return %zd", res);
                myerror(" ");
                break;
            }
        }
    }

   
    
    {
        std::lock_guard<std::mutex> lock(clientsMutex);
        clients.erase(std::remove(clients.begin(), clients.end(), sd), clients.end());
    }

    printf("disconnected: sd=%d\n", sd);
    fflush(stdout);
    ::close(sd);
}

int main(int argc, char* argv[]) {
    if (!param.parse(argc, argv)) {
        usage();
        return -1;
    }

#ifdef WIN32
    WSAData wsaData;
    WSAStartup(0x0202, &wsaData);
#endif

    // socket
    int sd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (sd == -1) { myerror("socket"); return -1; }

#ifdef __linux__
    // setsockopt: SO_REUSEADDR
    {
        int optval = 1;
        int res = ::setsockopt(sd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(int));
        if (res == -1) { myerror("setsockopt"); return -1; }
    }
#endif

    // bind
    {
        struct sockaddr_in addr;
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY); 
        addr.sin_port = htons(param.port);
        ssize_t res = ::bind(sd, (struct sockaddr*)&addr, sizeof(addr));
        if (res == -1) { myerror("bind"); return -1; }
    }

    // listen
    {
        int res = ::listen(sd, 5);
        if (res == -1) { myerror("listen"); return -1; }
    }

    printf("echo-server listening on port %d\n", param.port);
    if (param.echo)      printf("  -e (echo) ON\n");
    if (param.broadcast) printf("  -b (broadcast) ON\n");
    fflush(stdout);

    
    while (true) {
        struct sockaddr_in addr;
        socklen_t len = sizeof(addr);
        int newsd = ::accept(sd, (struct sockaddr*)&addr, &len);
        if (newsd == -1) { myerror("accept"); break; }

        
        
        {
            std::lock_guard<std::mutex> lock(clientsMutex);
            clients.push_back(newsd);
        }

        
        std::thread* t = new std::thread(recvThread, newsd);
        t->detach(); 
    }

    ::close(sd);
    return 0;
}
