// The speed test. It talks to any MQTT broker on this computer, so we can
// measure ours and Mosquitto in exactly the same way.
//   ./bench 1883               every test
//   ./bench 1883 10000         fewer messages, for a quick try
//
// It measures:
//   - throughput:  how many messages per second get through (QoS 0 and QoS 1)
//   - latency:     how long one message takes, at a calm 1000 messages per second
//   - connections: how many clients can be connected at once
//
// Every message starts with its number and the time it was sent.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <pthread.h>
#include <signal.h>
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/resource.h>

#define MSG_SIZE 100       // bytes in every message
#define WINDOW 20          // QoS 1: how many messages may wait for a PUBACK at once
#define MAX_CONNS 5000     // where the connection test stops

static int port;


// ---- Small helpers ----

static long long now_ns(void){
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

static void stop(const char *why){
    printf("Speed test failed: %s\n", why);
    exit(1);
}

// One connection, with a buffer so we don't call read for every packet.
struct link {
    int fd;
    unsigned char buf[65536];
    int from;       // first byte we haven't used yet
    int to;         // end of the bytes we have
};

static int get_byte(struct link *l){
    if(l->from == l->to){
        int n = read(l->fd, l->buf, sizeof(l->buf));
        if(n <= 0){
            return -1;      // closed, or nothing came for 5 seconds
        }
        l->from = 0;
        l->to = n;
    }
    return l->buf[l->from++];
}

// Reads one packet. Returns its first byte, or -1. The rest goes in body.
static int read_packet(struct link *l, unsigned char *body, int max, int *length){
    int first = get_byte(l);
    if(first == -1){
        return -1;
    }
    int n = 0, shift = 0, b;
    do{
        b = get_byte(l);
        if(b == -1){
            return -1;
        }
        n = n | (b & 127) << shift;
        shift = shift + 7;
    }while((b & 128) != 0 && shift < 28);

    if(n > max){
        return -1;
    }
    for(int i=0; i<n; i++){
        b = get_byte(l);
        if(b == -1){
            return -1;
        }
        body[i] = b;
    }
    *length = n;
    return first;
}

static int write_all(int fd, const unsigned char *p, int n){
    while(n > 0){
        int w = write(fd, p, n);
        if(w <= 0){
            return -1;
        }
        p = p + w;
        n = n - w;
    }
    return 0;
}

// Connects and says hello. Returns 0 if the broker said welcome, -1 if not.
static int try_connect(struct link *l, const char *id){
    l->from = 0;
    l->to = 0;
    l->fd = socket(AF_INET, SOCK_STREAM, 0);
    if(l->fd == -1){
        return -1;
    }

    struct timeval limit = {5, 0};      // never wait longer than 5 seconds
    setsockopt(l->fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));
    int on = 1;
    setsockopt(l->fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));

    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    unsigned char p[64] = {0x10, 0, 0, 4, 'M', 'Q', 'T', 'T', 4, 2, 0, 0, 0, 0};
    int id_length = strlen(id);
    p[1] = 12 + id_length;
    p[13] = id_length;
    memcpy(p + 14, id, id_length);

    unsigned char body[16];
    int n;
    if(connect(l->fd, (struct sockaddr *)&a, sizeof(a)) == -1
       || write_all(l->fd, p, 14 + id_length) == -1
       || read_packet(l, body, sizeof(body), &n) != 0x20 || n != 2 || body[1] != 0){
        close(l->fd);
        return -1;
    }
    return 0;
}


// ---- Sending and receiving messages ----

struct job {
    int qos;
    int count;               // how many messages
    int per_second;          // 0 = as fast as possible
    long long *took;         // how long each message took, in nanoseconds
    int received;
    long long first_sent;
    long long last_received;
    struct link sub;
    struct link pub;
};

static void *receive(void *arg){
    struct job *j = arg;
    static unsigned char body[1024];
    int n;

    while(j->received < j->count){
        int first = read_packet(&j->sub, body, sizeof(body), &n);
        if(first == -1){
            break;
        }
        if(first >> 4 != 3){
            continue;
        }

        int at = 2 + body[0] * 256 + body[1];
        if(((first >> 1) & 3) == 1){
            unsigned char ack[4] = {0x40, 2, body[at], body[at + 1]};
            if(write_all(j->sub.fd, ack, 4) == -1){
                break;
            }
            at = at + 2;
        }

        // the message: its number (4 bytes) + when it was sent (8 bytes)
        int number;
        long long sent;
        memcpy(&number, body + at, 4);
        memcpy(&sent, body + at + 4, 8);

        // count each message once, even if the broker sends it twice
        long long now = now_ns();
        if(number >= 0 && number < j->count && j->took[number] == 0){
            j->took[number] = now - sent;
            j->received++;
            j->last_received = now;
        }
    }
    return NULL;
}

static void wait_for_ack(struct link *l){
    unsigned char body[16];
    int n;
    if(read_packet(l, body, sizeof(body), &n) != 0x40){
        stop("no PUBACK");
    }
}

static void send_messages(struct job *j){
    int waiting = 0;        // QoS 1: sent, but no PUBACK yet
    j->first_sent = now_ns();

    for(int i=0; i<j->count; i++){
        // calm test: wait until it's this message's turn
        if(j->per_second > 0){
            long long turn = j->first_sent + i * (1000000000LL / j->per_second);
            long long left = turn - now_ns();
            if(left > 0){
                struct timespec t = {left / 1000000000LL, left % 1000000000LL};
                nanosleep(&t, NULL);
            }
        }

        unsigned char p[2 + 7 + 2 + MSG_SIZE];
        int n = 0;
        p[n++] = 0x30 | j->qos << 1;
        n++;                                     // the length, filled in below
        memcpy(p + n, "\0\5speed", 7);
        n = n + 7;
        if(j->qos == 1){
            int id = i % 65535 + 1;
            p[n++] = id / 256;
            p[n++] = id % 256;
        }
        long long now = now_ns();
        memset(p + n, 'x', MSG_SIZE);
        memcpy(p + n, &i, 4);
        memcpy(p + n + 4, &now, 8);
        n = n + MSG_SIZE;
        p[1] = n - 2;

        if(write_all(j->pub.fd, p, n) == -1){
            stop("the broker closed the sender");
        }

        if(j->qos == 1){
            waiting++;
            if(waiting == WINDOW){
                wait_for_ack(&j->pub);
                waiting--;
            }
        }
    }
    while(waiting > 0){
        wait_for_ack(&j->pub);
        waiting--;
    }
}

static int compare(const void *a, const void *b){
    long long x = *(const long long *)a, y = *(const long long *)b;
    return (x > y) - (x < y);
}

static void run(int qos, int count, int per_second){
    static struct job j;
    memset(&j, 0, sizeof(j));
    j.qos = qos;
    j.count = count;
    j.per_second = per_second;
    j.took = calloc(count, sizeof(long long));

    if(j.took == NULL || try_connect(&j.sub, "bench-sub") == -1 || try_connect(&j.pub, "bench-pub") == -1){
        stop("can't connect");
    }
    unsigned char want[] = {0x82, 10, 0, 1, 0, 5, 's', 'p', 'e', 'e', 'd', qos};
    unsigned char body[16];
    int n;
    if(write_all(j.sub.fd, want, sizeof(want)) == -1 || read_packet(&j.sub, body, sizeof(body), &n) != 0x90){
        stop("no SUBACK");
    }

    pthread_t t;
    pthread_create(&t, NULL, receive, &j);
    send_messages(&j);
    pthread_join(t, NULL);
    close(j.sub.fd);
    close(j.pub.fd);

    if(per_second == 0){
        double seconds = (j.last_received - j.first_sent) / 1e9;
        printf("throughput QoS %d:  %8.0f messages per second   (%d of %d arrived)\n",
               qos, j.received > 0 ? j.received / seconds : 0, j.received, count);
    }else{
        // sort from fastest to slowest; the ones that never came are 0, at the front
        qsort(j.took, count, sizeof(long long), compare);
        long long *took = j.took + (count - j.received);
        if(j.received == 0){
            stop("no messages arrived");
        }
        printf("latency QoS %d:     p50 %.3f ms, p99 %.3f ms   (%d of %d arrived)\n",
               qos, took[j.received / 2] / 1e6, took[(long long)j.received * 99 / 100] / 1e6, j.received, count);
    }
    fflush(stdout);
    free(j.took);
}


// ---- Connections ----

static void connections(void){
    static int fds[MAX_CONNS];
    static struct link l;
    int count = 0;

    while(count < MAX_CONNS){
        char id[20];
        snprintf(id, sizeof(id), "c%d", count);
        if(try_connect(&l, id) == -1){
            break;
        }
        fds[count++] = l.fd;
    }

    // are they all really still there?
    int answered = 0;
    for(int i=0; i<count; i++){
        unsigned char ping[2] = {0xC0, 0}, body[16];
        int n;
        l.fd = fds[i];
        l.from = 0;
        l.to = 0;
        if(write_all(l.fd, ping, 2) == 0 && read_packet(&l, body, sizeof(body), &n) == 0xD0){
            answered++;
        }
    }
    for(int i=0; i<count; i++){
        close(fds[i]);
    }
    printf("connections:       %d at once%s\n", answered, count == MAX_CONNS ? " (we stopped there)" : "");
}


int main(int argc, char **argv){
    port = argc > 1 ? atoi(argv[1]) : 1883;
    int count = argc > 2 ? atoi(argv[2]) : 100000;
    if(count < 100){
        count = 100;
    }
    signal(SIGPIPE, SIG_IGN);

    int calm = count / 20;     // 5000 messages at 1000 per second = 5 seconds
    run(0, count, 0);
    run(1, count / 5, 0);
    run(0, calm, 1000);
    run(1, calm, 1000);
    connections();
    return 0;
}
