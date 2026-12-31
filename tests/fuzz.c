// The fuzzer: sends the broker random and broken packets, as fast as it can.
//   make fuzz                 one minute
//   make fuzz SECONDS=3600    one hour
//   make fuzz SEED=7          the same packets as another run with SEED=7
//
// It runs the real broker code from main.c, without the network. It stops when:
//   - AddressSanitizer or UBSan finds a memory bug or a bad calculation
//   - the broker breaks one of our rules (see broke_rule)
//   - a normal client can't send and receive a message anymore

#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sanitizer/common_interface_defs.h>

// The broker prints every packet. That is far too slow here, so its printf does nothing.
static int no_print(const char *text, ...){
    (void)text;
    return 0;
}

// main.c has its own main and handle_packet. Give them other names, so we can add ours.
#define main broker_main
#define handle_packet real_handle_packet
#define printf no_print
#include "../src/main.c"
#undef main
#undef handle_packet
#undef printf

#define CONNS 12       // how many fake clients at once

// One fake client. The broker has one end of the socket, we have the other.
struct conn {
    int in_use;
    struct client *c;  // its slot in the broker
    int fd;            // the broker's end
    int peer;          // our end
};

static struct conn conns[CONNS];

static unsigned int seed;
static long packets = 0;                 // complete packets the broker looked at
static long refused = 0;                 // how many of them it refused

static unsigned char last[BUF_SIZE];     // the packet the broker is looking at right now
static int last_len = 0;


// ---- When something goes wrong ----

static void show_last(void){
    fprintf(stderr, "\nThe last packet (%d bytes): ", last_len);
    for(int i=0; i<last_len && i<200; i++){
        fprintf(stderr, "%02x ", last[i]);
    }
    fprintf(stderr, "\nPacket number %ld. To see it again: make fuzz SEED=%u\n", packets, seed);
}

static void broke_rule(const char *rule){
    fprintf(stderr, "\nBUG FOUND: %s\n", rule);
    show_last();
    _exit(1);
}


// ---- Random things ----

static int rnd(int n){
    return rand() % n;     // 0 to n-1
}

// Topics that are likely to meet each other, and some broken ones.
static const char *topics[] = {
    "a", "b", "a/b", "a/b/c", "a/+", "+/b", "a/#", "#", "+", "+/+/c", "/", "//", "a//b",
    "a/", "/a", "", "a+", "#/a", "a/b#", "+/#", "$SYS/x", "okul/sinif1/sicaklik", "okul/+/sicaklik",
};

static int put_text(unsigned char *out, const char *text, int length){
    out[0] = length / 256;
    out[1] = length % 256;
    memcpy(out + 2, text, length);
    return 2 + length;
}

static int put_topic(unsigned char *out){
    // sometimes a long one
    if(rnd(20) == 0){
        char text[400];
        int length = rnd(400);
        for(int i=0; i<length; i++){
            text[i] = "ab/+#"[rnd(100) < 90 ? rnd(3) : rnd(5)];
        }
        return put_text(out, text, length);
    }
    const char *t = topics[rnd(sizeof(topics) / sizeof(topics[0]))];
    return put_text(out, t, strlen(t));
}

// Builds a correct packet of the given type. Returns how long it is.
static int build(unsigned char *out, int type){
    static unsigned char body[BUF_SIZE * 2];
    int n = 0;
    int flags = 0;

    if(type == 1){
        char id[200];
        int id_length = rnd(30) == 0 ? rnd(200) : 1;
        memset(id, 'A' + rnd(6), sizeof(id));     // few names, so clients often share one
        n = put_text(body, "MQTT", 4);
        body[n++] = 4;
        body[n++] = rnd(2) * 2;                   // clean session or not
        body[n++] = 0;
        body[n++] = rnd(3) * 30;                  // keep-alive
        n = n + put_text(body + n, id, id_length);
    }
    if(type == 3){
        int qos = rnd(2);
        flags = qos * 2;
        n = put_topic(body);
        if(qos == 1){
            body[n++] = rnd(256);
            body[n++] = 1 + rnd(255);
        }
        int msg = rnd(20) == 0 ? rnd(3600) : rnd(20);
        memset(body + n, 'x', msg);
        n = n + msg;
    }
    if(type == 4){
        body[n++] = 0;
        body[n++] = rnd(40);
    }
    if(type == 8 || type == 10){
        flags = 2;
        body[n++] = rnd(256);
        body[n++] = 1 + rnd(255);
        int count = rnd(30) == 0 ? 95 + rnd(10) : 1 + rnd(3);
        for(int i=0; i<count && n < 3500; i++){
            n = n + put_topic(body + n);
            if(type == 8){
                body[n++] = rnd(3);
            }
        }
    }

    int pos = 0;
    int left = n;
    out[pos++] = type * 16 + flags;
    do{
        out[pos] = left % 128;
        left = left / 128;
        if(left > 0){
            out[pos] = out[pos] | 0x80;
        }
        pos++;
    }while(left > 0);
    memcpy(out + pos, body, n);
    return pos + n;
}

// Damages a packet a little. Returns its new length.
static int damage(unsigned char *p, int n){
    int times = 1 + rnd(3);
    for(int i=0; i<times && n > 0; i++){
        // most of the interesting numbers are at the front
        int at = rnd(3) == 0 ? rnd(n) : rnd(n < 20 ? n : 20);
        int how = rnd(6);

        if(how == 0) p[at] = p[at] ^ (1 << rnd(8));   // flip one bit
        if(how == 1) p[at] = rnd(256);                // any byte
        if(how == 2) p[at] = rnd(2) * 255;            // 0 or 255
        if(how == 3) p[at] = p[at] + rnd(5) - 2;      // a bit too big or too small
        if(how == 4) n = 1 + rnd(n);                  // cut the end off
        if(how == 5 && n >= 2 && n < 128){            // cut it, but with a matching length
            n = 2 + rnd(n - 1);
            p[1] = n - 2;
        }
    }
    return n;
}


// ---- Between the fuzzer and the broker ----

// buffer.c calls this for every complete packet. We check, then call the real one.
int handle_packet(struct client *c, const unsigned char *pkt, int pkt_len){
    memcpy(last, pkt, pkt_len);
    last_len = pkt_len;
    packets++;

    int type = pkt[0] >> 4;
    int was_connected = c->connected;

    // Give the broker a copy that is exactly as big as the packet.
    // Then AddressSanitizer notices when it reads even one byte too far.
    unsigned char *copy = malloc(pkt_len);
    memcpy(copy, pkt, pkt_len);
    int result = real_handle_packet(c, copy, pkt_len);
    free(copy);

    if(result == -1){
        refused++;
    }

    if(was_connected == 0 && type != 1 && result == 0){
        broke_rule("the broker accepted a packet from a client that never sent a CONNECT");
    }
    return result;
}

static int alive(struct conn *k){
    return k->in_use == 1 && k->c->in_use == 1 && k->c->away == 0 && k->c->fd == k->fd;
}

// Throws away what the broker sent, and forgets the clients it closed.
static void tidy(void){
    unsigned char junk[8192];
    for(int i=0; i<CONNS; i++){
        if(conns[i].in_use == 0){
            continue;
        }
        while(read(conns[i].peer, junk, sizeof(junk)) > 0){
        }
        if(alive(&conns[i]) == 0){
            close(conns[i].peer);
            conns[i].in_use = 0;
        }
    }
}

static void open_conn(struct conn *k){
    int pair[2];
    struct client *c = find_slot();
    if(c == NULL || socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == -1){
        broke_rule("no room for a new client");
    }
    set_nonblocking(pair[0]);
    set_nonblocking(pair[1]);

    // the same start as in accept_clients
    c->in_use = 1;
    c->fd = pair[0];
    c->len = 0;
    c->last_seen = time(NULL);
    c->keepalive = 0;
    c->last_id = 0;
    c->connected = 0;
    c->id_length = 0;
    c->clean = 1;
    c->away = 0;

    k->in_use = 1;
    k->c = c;
    k->fd = pair[0];
    k->peer = pair[1];
}

// Sends bytes to the broker and lets it read them.
static void send_bytes(struct conn *k, const unsigned char *p, int n){
    int sent = 0;
    while(sent < n && alive(k)){
        int w = write(k->peer, p + sent, n - sent);
        if(w <= 0){
            break;
        }
        sent = sent + w;

        int waiting = 1;
        while(alive(k) && waiting > 0){
            read_client(k->c);
            if(alive(k) == 0 || ioctl(k->fd, FIONREAD, &waiting) == -1){
                break;
            }
        }
    }
    tidy();
}

static void hang_up(struct conn *k){
    if(alive(k)){
        close_client(k->c);
    }
    tidy();
}


// ---- Is the broker still fine? ----

// Two normal clients: one subscribes, the other sends it a message.
static void check_still_works(void){
    static const unsigned char hello1[] = {0x10,14, 0,4,'M','Q','T','T',4,2,0,0, 0,2,'o','k'};
    static const unsigned char hello2[] = {0x10,14, 0,4,'M','Q','T','T',4,2,0,0, 0,2,'o','2'};
    static const unsigned char want[] = {0x82,9, 0,1, 0,4,'t','e','s','t', 0};
    static const unsigned char msg[] = {0x30,8, 0,4,'t','e','s','t','h','i'};
    struct conn a, b;
    unsigned char got[64];

    open_conn(&a);
    open_conn(&b);
    send_bytes(&a, hello1, sizeof(hello1));
    send_bytes(&a, want, sizeof(want));
    send_bytes(&b, hello2, sizeof(hello2));
    if(alive(&a) == 0 || alive(&b) == 0){
        broke_rule("the broker dropped a normal client");
    }
    while(read(a.peer, got, sizeof(got)) > 0){
    }
    send_bytes(&b, msg, sizeof(msg));

    int n = read(a.peer, got, sizeof(got));
    if(n != (int)sizeof(msg) || memcmp(got, msg, n) != 0){
        broke_rule("a normal client didn't get its message");
    }
    close_client(a.c);
    close_client(b.c);
    close(a.peer);
    close(b.peer);
}

// Everyone leaves for good: nothing may be left in the lists or in the tree.
static void check_nothing_left(void){
    for(int i=0; i<CONNS; i++){
        hang_up(&conns[i]);
    }
    for(int i=0; i<MAX_CLIENTS; i++){
        if(clients[i].in_use == 1){
            log_client(&clients[i], 'F', NULL, 0);
            forget_client(&clients[i]);
        }
    }
    for(int i=0; i<MAX_SUBS; i++){
        if(subs[i].in_use == 1) broke_rule("a subscription was left behind");
    }
    for(int i=0; i<MAX_PENDING; i++){
        if(pendings[i].in_use == 1) broke_rule("a waiting message was left behind");
    }
    for(int i=1; i<MAX_NODES; i++){
        if(nodes[i].in_use == 1) broke_rule("a node was left behind in the tree");
    }
}


int main(int argc, char **argv){
    int seconds = argc > 1 ? atoi(argv[1]) : 60;
    seed = argc > 2 ? strtoul(argv[2], NULL, 10) : (unsigned int)time(NULL);
    srand(seed);
    printf("Fuzzing for %d seconds, seed %u\n", seconds, seed);
    fflush(stdout);

    signal(SIGPIPE, SIG_IGN);
    __sanitizer_set_death_callback(show_last);

    // the log goes in a temp folder in memory, never on your real broker.wal
    char dir[] = "/dev/shm/fuzzXXXXXX";
    if(mkdtemp(dir) == NULL || chdir(dir) == -1){
        perror("No temp folder");
        return 1;
    }
    epfd = epoll_create1(0);
    if(epfd == -1 || restore_log() == -1){
        perror("Could not start");
        return 1;
    }

    static unsigned char p[BUF_SIZE * 3];
    static const int types[] = {1, 3, 3, 3, 4, 8, 8, 10, 12};
    time_t end = time(NULL) + seconds;
    long steps = 0;

    while(time(NULL) < end){
        struct conn *k = &conns[rnd(CONNS)];
        steps++;

        if(k->in_use == 0){
            open_conn(k);
            // most clients say hello properly, or we'd never get past the door
            if(rnd(10) < 8){
                int n = build(p, 1);
                send_bytes(k, p, n);
            }
            continue;
        }

        // a packet: usually a known type, sometimes any type
        int n = build(p, rnd(20) == 0 ? rnd(16) : types[rnd(9)]);
        if(rnd(3) == 0){
            n = damage(p, n);
        }
        if(rnd(200) == 0){
            n = rnd(sizeof(p));          // pure noise
            for(int i=0; i<n; i++){
                p[i] = rnd(256);
            }
        }

        // all at once, or in two pieces
        int cut = rnd(4) == 0 ? rnd(n + 1) : n;
        send_bytes(k, p, cut);
        send_bytes(k, p + cut, n - cut);

        if(rnd(50) == 0){
            hang_up(k);
        }

        // what the main loop does after every round
        if(steps % 100 == 0){
            drop_silent_clients();
            keep_slots_free();
            clean_log();
            resend_late();
            drop_slow_clients();
            tidy();
        }
        if(steps % 5000 == 0){
            check_nothing_left();
            check_still_works();
        }
    }

    check_nothing_left();
    check_still_works();
    wal_close();
    unlink(LOG_FILE);
    if(chdir("/") == 0){
        rmdir(dir);
    }
    printf("%ld packets, %ld refused, no bugs found\n", packets, refused);
    return 0;
}
