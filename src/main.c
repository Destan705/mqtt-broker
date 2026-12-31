#include <stdio.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <string.h>
#include <signal.h>
#include "parser.h"
#include "client.h"
#include "buffer.h"
#include "subs.h"
#include "tree.h"
#include "qos.h"
#include "wal.h"

#define MAX_EVENTS 64   // how many ready sockets epoll_wait can hand back at once
#define KEEP_FREE  32   // slots we keep free for new clients
#define LOG_FILE "broker.wal"   // where we write down what we must not forget
#define CLEAN_AT (1024 * 1024)   // clean up the log when it's bigger than this (1 MB)


static volatile sig_atomic_t running = 1;

static int verbose = 0;     // 1 = print every packet, 0 = stay quiet (./hello -v turns it on)

void handle_sigint(int sig) {
    (void)sig;
    running = 0;
}

// Every client slot. Free slots have in_use = 0.
static struct client clients[MAX_CLIENTS];

static int epfd; // the epoll watch list


// Makes a socket non-blocking: read/accept/write return right away instead of waiting.
static int set_nonblocking(int fd){
    int flags = fcntl(fd, F_GETFL, 0);
    if(flags == -1){
        return -1;
    }
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}


// Writes one line in the log about a client, but only if it asked to be remembered.
// Returns 0 if it's written (or not needed), -1 if the log failed.
//   'C' = new client    'F' = forget it        'S' = subscribed    'U' = unsubscribed
//   'M' = a message waits for it               'A' = it confirmed a message
static int log_client(struct client *c, int type, const unsigned char *data, int data_length){
    if(c->connected == 0 || c->clean == 1){
        return 0;
    }
    return wal_add(type, c->id, c->id_length, data, data_length);
}


// Writes one waiting message in the log: packet ID (2) + the packet.
static int log_message(struct client *c, int packet_id, const unsigned char *pkt, int pkt_len){
    static unsigned char line[2 + BUF_SIZE];
    line[0] = packet_id / 256;
    line[1] = packet_id % 256;
    memcpy(line + 2, pkt, pkt_len);
    return log_client(c, 'M', line, 2 + pkt_len);
}


// Writes one subscription in the log: QoS (1) + the topic.
static int log_subscription(struct client *c, int qos, const unsigned char *topic, int topic_length){
    unsigned char line[1 + MAX_TOPIC];
    line[0] = qos;
    memcpy(line + 1, topic, topic_length);
    return log_client(c, 'S', line, 1 + topic_length);
}


// Deletes everything we know about a client and frees its slot.
static void forget_client(struct client *c){
    remove_subscriptions(c);
    remove_pendings(c);
    c->away = 0;
    c->in_use = 0;
}


// The one way a client leaves: stop watching it and close it.
// Its slot is freed too, unless it asked to be remembered.
static void close_client(struct client *c){
    printf("client fd = %d closed\n", c->fd);
    epoll_ctl(epfd, EPOLL_CTL_DEL, c->fd, NULL);
    close(c->fd);
    c->fd = -1;
    c->len = 0;
    c->too_slow = 0;

    // it asked to be remembered: keep its slot, topics and messages
    if(c->connected == 1 && c->clean == 0){
        c->away = 1;
        return;
    }

    forget_client(c);
}


// A client connected with an ID. Did we already know that ID?
// Returns 1 if c got its old session back, 0 if it starts fresh.
static int take_session(struct client *c){

    // no name, so there is nothing to look for
    if(c->id_length == 0){
        return 0;
    }

    for(int i=0; i<MAX_CLIENTS; i++){
        struct client *old = &clients[i];

        // skip free slots, ourselves, and clients with another name
        if(old->in_use == 0 || old == c || old->connected == 0){
            continue;
        }
        if(old->id_length != c->id_length || memcmp(old->id, c->id, c->id_length) != 0){
            continue;
        }

        // still online with the same name: the new one wins
        if(old->away == 0){
            close_client(old);
        }

        // it didn't want to be remembered, so closing it forgot everything
        if(old->in_use == 0){
            return 0;
        }

        // the new one wants a fresh start
        if(c->clean == 1){
            log_client(old, 'F', NULL, 0);
            forget_client(old);
            return 0;
        }

        // give the old topics and messages to the new slot
        move_subscriptions(old, c);
        move_pendings(old, c);
        c->last_id = old->last_id;
        forget_client(old);
        return 1;
    }

    return 0;
}


// Sends a packet to a client. If it doesn't fit completely, the client is too slow.
static void send_packet(struct client *c, const unsigned char *pkt, int pkt_len){
    // already too slow: don't send it anything more
    if(c->too_slow == 1){
        return;
    }

    int sent = write(c->fd, pkt, pkt_len);     // how many bytes fit

    if(sent != pkt_len){
        printf("client fd = %d is too slow\n", c->fd);
        c->too_slow = 1;     // drop_slow_clients disconnects it
    }
}


// Builds a PUBLISH packet for ONE subscriber and sends it.
// Returns 0 if all is well, -1 if the message had to go in the log but couldn't.
static int send_message(struct client *c, const unsigned char *topic, int topic_length,
                         const unsigned char *msg, int msg_length, int qos){
    static unsigned char out[BUF_SIZE];

    // it's away: only QoS 1 messages are kept for later
    if(c->away == 1 && qos == 0){
        return 0;
    }

    // bytes that follow the header: topic length (2) + topic + message, + packet ID (2) for QoS 1
    int body = 2 + topic_length + msg_length;
    if(qos == 1){
        body = body + 2;
    }

    if(body + 3 > BUF_SIZE){
        printf("Message too big to pass on.\n");
        return 0;
    }

    int pos = 0;                          // bookmark: where the next byte goes
    out[pos++] = 0x30 | (qos << 1);       // PUBLISH, with the QoS inside

    // the length: 1 byte up to 127, 2 bytes after that
    if(body > 127){
        out[pos++] = (body % 128) | 0x80;
        out[pos++] = body / 128;
    }else{
        out[pos++] = body;
    }

    // the topic
    out[pos++] = topic_length / 256;
    out[pos++] = topic_length % 256;
    memcpy(out + pos, topic, topic_length);
    pos = pos + topic_length;

    // QoS 1: our own packet ID
    int packet_id = 0;
    if(qos == 1){
        packet_id = next_packet_id(c);
        out[pos++] = packet_id / 256;
        out[pos++] = packet_id % 256;
    }

    // the message
    memcpy(out + pos, msg, msg_length);
    pos = pos + msg_length;

    // QoS 1: remember it until the PUBACK comes
    if(qos == 1){
        if(add_pending(c, packet_id, out, pos) == -1){
            printf("Waiting list is full, this message was not saved.\n");
        }else{
            // write it down
            if(log_message(c, packet_id, out, pos) == -1){
                return -1;
            }
        }
    }

    // it's away, so there is no socket to send to: the message waits in the list
    if(c->away == 1){
        return 0;
    }

    send_packet(c, out, pos);
    return 0;
}


// Sends one saved message, and restarts its 5 seconds.
static void send_pending(struct pending *p){
    if(p->sent_at != 0){
        p->pkt[0] = p->pkt[0] | 0x08;      // mark it "sent again" (DUP)
    }
    send_packet(p->c, p->pkt, p->pkt_len);
    p->sent_at = seconds_now();
}


// Finds the oldest message saved after number last. c = whose messages, NULL = everyone's.
// Returns NULL if there are no more.
static struct pending *next_pending(struct client *c, long last){
    struct pending *next = NULL;
    for(int i=0; i<MAX_PENDING; i++){
        struct pending *p = &pendings[i];
        if(p->in_use == 1 && (c == NULL || p->c == c) && p->number > last){
            if(next == NULL || p->number < next->number){
                next = p;
            }
        }
    }
    return next;
}


// A client came back: send everything it hasn't confirmed, oldest first.
static void send_missed(struct client *c){
    struct pending *p = next_pending(c, 0);

    while(p != NULL){
        send_pending(p);
        p = next_pending(c, p->number);
    }
}


// Handles ONE complete packet. pkt points at its first byte, pkt_len is its full size.
// Returns 0 to keep the client, -1 to drop it.
int handle_packet(struct client *c, const unsigned char *pkt, int pkt_len){

    // hex print
    if(verbose == 1){
        for(int i=0; i<pkt_len; i++){
            printf("%02x ", pkt[i]);
        }
        printf("\n");
    }

    // type print
    int type = pkt[0]>>4;
    if(verbose == 1){
        printf("Type=%d\n", type);
    }

    int start = 0;
    int length = parse_length(pkt, pkt_len, &start);
    if(verbose == 1){
        printf("Length=%d\n", length);
    }

    // the first packet must be a CONNECT
    if(type != 1 && c->connected == 0){
        printf("No CONNECT yet.\n");
        return -1;
    }

    if(type==1){

        // only one CONNECT per connection
        if(c->connected == 1){
            printf("Second CONNECT.\n");
            return -1;
        }

        int result = check_connect(pkt, pkt_len, start);

        if(result==-1){
            printf("Protocol is not MQTT\n");
            return -1;
        }

        if(result==-2){
            printf("Invalid ID length.\n");
            return -1;
        }

        printf("Protocol is MQTT\n");

        // What version the broker is
        int level = pkt[start+6];
        printf("Level=%d\n",level);

        //How much a client can stay allive with out saying anything
        int keepalive = pkt[start+8] * 256 + pkt[start+9];
        printf("Keep Alive=%d\n",keepalive);
        c->keepalive = keepalive;

        // The length of name of the client
        int id_length = pkt[start+10] * 256 + pkt[start+11];
        printf("ID length=%d\n",id_length);

        //Name of the clent
        for(int i=0; i<id_length; i++){
            printf("%c", pkt[start+12+i]);
        }
        printf("\n");

        // bit 1 of the flags: 1 = forget me when I leave, 0 = remember me
        int clean = (pkt[start+7] >> 1) & 1;
        printf("Clean session=%d\n", clean);

        unsigned char connack[4] = {0x20, 0x02, 0x00, 0x00};

        // we only speak MQTT 3.1.1
        if(level != 4){
            printf("Wrong MQTT version.\n");
            connack[3] = 1;     // 1 = "I don't speak your version"
            send_packet(c, connack, sizeof(connack));
            return -1;
        }

        // we can't remember a client with no name, or a name that's too long
        if(id_length > MAX_ID || (id_length == 0 && clean == 0)){
            printf("Client ID refused.\n");
            connack[3] = 2;     // 2 = "I don't accept this ID"
            send_packet(c, connack, sizeof(connack));
            return -1;
        }

        memcpy(c->id, pkt + start + 12, id_length);
        c->id_length = id_length;
        c->clean = clean;
        c->connected = 1;

        connack[2] = take_session(c);     // 1 = "I remember you"

        // a new client to remember: write it down before we say yes
        if(connack[2] == 0 && log_client(c, 'C', NULL, 0) == -1){
            return -1;
        }
        if(wal_sync() == -1){
            return -1;
        }
        send_packet(c, connack, sizeof(connack));

        send_missed(c);     // the messages it missed while it was away
    }

       if(type==8){
    // too short to hold the packet ID
    if(start + 2 > pkt_len){
        printf("SUBSCRIBE packet too short.\n");
        return -1;
    }

    // the client's number for this request
    int packet_id = pkt[start+0] * 256 + pkt[start+1];
    printf("Packet ID=%d\n", packet_id);

        int pos = start + 2;   // bookmark: where the next pair starts
    int count = 0;         // how many topics we've read
    unsigned char given[100];   // the QoS we gave for each topic

    while(pos < pkt_len){
        // more topics than the SUBACK has room for
        if(count == 100){
            printf("Too many topics in one SUBSCRIBE.\n");
            return -1;
        }

        // too short to hold this pair's length
        if(pos + 2 > pkt_len){
            printf("SUBSCRIBE packet too short.\n");
            return -1;
        }

        // how many letters this topic has
        int topic_length = pkt[pos] * 256 + pkt[pos+1];
        printf("Topic length=%d\n", topic_length);

        // the topic and its QoS byte would end past the end of the packet
        if(pos + 2 + topic_length + 1 > pkt_len){
            printf("Invalid topic length.\n");
            return -1;
        }

        // the topic's name
        for(int i=0; i<topic_length; i++){
            printf("%c", pkt[pos + 2 + i]);
        }
        printf("\n");

        // a '+' that isn't a whole level breaks the rules
        if(valid_filter(pkt + pos + 2, topic_length) == 0){
            printf("Broken filter.\n");
            return -1;
        }

        int want = pkt[pos + 2 + topic_length];     // the QoS byte, right after the topic

        // 3 or more doesn't exist
        if(want > 2){
            printf("Invalid QoS.\n");
            return -1;
        }

        // we only support 0 and 1
        if(want == 2){
            want = 1;
        }

        // remember that this client wants this topic
        if(add_subscription(c, pkt + pos + 2, topic_length, want) == -1){
            printf("Could not save the subscription.\n");
            return -1;
        }
        printf("Subscription saved.\n");

        // write it down
        if(log_subscription(c, want, pkt + pos + 2, topic_length) == -1){
            return -1;
        }

        given[count] = want; // remember it for the SUBACK
        count = count + 1;   // one more topic

        // jump the bookmark past this pair: length (2) + topic + QoS (1)
        pos = pos + 2 + topic_length + 1;
    }

    // a SUBSCRIBE must ask for at least one topic
    if(count == 0){
        printf("SUBSCRIBE with no topics.\n");
        return -1;
    }

    // on the disk first, then "got it!"
    if(wal_sync() == -1){
        return -1;
    }

    // the "got it!" reply: one QoS per topic
    unsigned char suback[4 + 100];        // room for up to 100 topics
    suback[0] = 0x90;                     // SUBACK
    suback[1] = 2 + count;                // bytes that follow: packet ID + one code per topic
    suback[2] = pkt[start+0];             // same packet ID
    suback[3] = pkt[start+1];
    for(int i=0; i<count; i++){
        suback[4 + i] = given[i];         // the QoS we gave for each topic
    }

    // send it to the client
    send_packet(c, suback, 4 + count);
    }

        if(type==3){
    // too short to hold the topic length
    if(start + 2 > pkt_len){
        printf("PUBLISH packet too short.\n");
        return -1;
    }

    // how many letters the topic has
    int topic_length = pkt[start+0] * 256 + pkt[start+1];
    if(verbose == 1){
        printf("Topic length=%d\n", topic_length);
    }

    // the topic would end past the end of the packet
    if(start + 2 + topic_length > pkt_len){
        printf("Invalid topic length.\n");
        return -1;
    }

    // a message must go to one exact topic, so no wildcards
    for(int i=0; i<topic_length; i++){
        char ch = pkt[start + 2 + i];        // one character of the topic

        if(ch == '+' || ch == '#'){
            printf("Wildcard in a PUBLISH topic.\n");
            return -1;
        }
    }

    // the topic's name
    if(verbose == 1){
        for(int i=0; i<topic_length; i++){
            printf("%c", pkt[start + 2 + i]);
        }
        printf("\n");
    }

    // where the message starts, and how long it is
       // the QoS is 2 bits inside the first byte
    int qos = (pkt[0] >> 1) & 3;
    if(verbose == 1){
        printf("QoS=%d\n", qos);
    }

    if(qos > 1){
        printf("QoS 2 is not supported.\n");
        return -1;
    }

    // where the message starts
    int msg_start = start + 2 + topic_length;

    if(qos == 1){
        msg_start = msg_start + 2;     // skip the packet ID

        if(msg_start > pkt_len){
            printf("PUBLISH without a packet ID.\n");
            return -1;
        }
    }

    int msg_length = pkt_len - msg_start;

    // the message
    if(verbose == 1){
        for(int i=0; i<msg_length; i++){
            printf("%c", pkt[msg_start + i]);
        }
        printf("\n");
    }

    // every node whose subscribers should get this message
    static int node_nums[MAX_NODES];
    int n = match_nodes(pkt + start + 2, topic_length, node_nums, MAX_NODES);

    // look at every mailbox
    for(int i=0; i<MAX_SUBS; i++){
        if(subs[i].in_use == 1){

            // this client waits in one of those nodes
            for(int k=0; k<n; k++){
                if(subs[i].node_num == node_nums[k]){
                    // use the smaller QoS: the sender's or the subscriber's
                    int out_qos = qos;
                    if(subs[i].qos < out_qos){
                        out_qos = subs[i].qos;
                    }

                    // send this subscriber its own packet
                    if(send_message(subs[i].c, pkt + start + 2, topic_length, pkt + msg_start, msg_length, out_qos) == -1){
                        return -1;     // no PUBACK, so the sender keeps its copy
                    }
                }
            }

        }
    }
        // QoS 1: tell the sender we have it, after delivering
    if(qos == 1){
        // on the disk first, then "got it!"
        if(wal_sync() == -1){
            return -1;
        }

        unsigned char puback[4];
        puback[0] = 0x40;                    // PUBACK
        puback[1] = 2;                       // bytes that follow: the packet ID
        puback[2] = pkt[msg_start - 2];      // same packet ID
        puback[3] = pkt[msg_start - 1];
        send_packet(c, puback, sizeof(puback));
    }
    }

    // a subscriber confirms a message we sent
    if(type==4){
        // too short to hold the packet ID
        if(start + 2 > pkt_len){
            printf("PUBACK packet too short.\n");
            return -1;
        }

        int packet_id = pkt[start+0] * 256 + pkt[start+1];
        remove_pending(c, packet_id);     // confirmed, so cross it off the list
        log_client(c, 'A', pkt + start, 2);     // if this line gets lost, we only send it once more
    }

    // the client doesn't want some topics anymore
    if(type==10){
        // too short to hold the packet ID
        if(start + 2 > pkt_len){
            printf("UNSUBSCRIBE packet too short.\n");
            return -1;
        }

        int pos = start + 2;   // bookmark: where the next topic starts

        // an UNSUBSCRIBE must name at least one topic
        if(pos == pkt_len){
            printf("UNSUBSCRIBE with no topics.\n");
            return -1;
        }

        while(pos < pkt_len){
            // too short to hold this topic's length
            if(pos + 2 > pkt_len){
                printf("UNSUBSCRIBE packet too short.\n");
                return -1;
            }

            int topic_length = pkt[pos] * 256 + pkt[pos+1];

            // the topic would end past the end of the packet
            if(pos + 2 + topic_length > pkt_len){
                printf("Invalid topic length.\n");
                return -1;
            }

            remove_subscription(c, pkt + pos + 2, topic_length);
            printf("Subscription removed.\n");
            if(log_client(c, 'U', pkt + pos + 2, topic_length) == -1){
                return -1;
            }

            pos = pos + 2 + topic_length;     // length (2) + topic, no QoS byte
        }

        if(wal_sync() == -1){
            return -1;
        }

        // the "you're off the list" reply
        unsigned char unsuback[4];
        unsuback[0] = 0xB0;              // UNSUBACK
        unsuback[1] = 2;                 // bytes that follow: the packet ID
        unsuback[2] = pkt[start+0];      // same packet ID
        unsuback[3] = pkt[start+1];
        send_packet(c, unsuback, sizeof(unsuback));
    }

    // the client checks we're still here
    if(type==12){
        // "yes, I'm here!"
        unsigned char pingresp[2] = {0xD0, 0x00};
        send_packet(c, pingresp, sizeof(pingresp));
    }

    // the client says goodbye
    if(type==14){
        printf("Client said goodbye.\n");
        return -1;
    }
   

    return 0;
}


// Finds a free slot for a new client, or NULL if there is none.
static struct client *find_slot(void){
    for(int i=0; i<MAX_CLIENTS; i++){
        if(clients[i].in_use == 0){
            return &clients[i];
        }
    }
    return NULL;
}


// Makes sure new clients always find a free slot.
// Almost full? Forget the clients that have been away longest.
static void keep_slots_free(void){
    while(1){
        int free_slots = 0;
        struct client *oldest = NULL;     // away the longest

        for(int i=0; i<MAX_CLIENTS; i++){
            struct client *c = &clients[i];

            if(c->in_use == 0){
                free_slots = free_slots + 1;
            }else if(c->away == 1 && (oldest == NULL || c->last_seen < oldest->last_seen)){
                oldest = c;
            }
        }

        // enough room, or everyone is online
        if(free_slots >= KEEP_FREE || oldest == NULL){
            return;
        }

        printf("Almost full, forgetting the client that has been away longest.\n");
        log_client(oldest, 'F', NULL, 0);
        forget_client(oldest);
    }
}


// A new client is waiting: accept everyone who is waiting and add them to the watch list.
static void accept_clients(int listen_fd){
    while(1){
        int client_fd = accept(listen_fd, NULL, NULL);

        if(client_fd == -1){
            if(errno == EAGAIN || errno == EWOULDBLOCK){
                return; // nobody else is waiting
            }
            perror("Failed to accept the new client");
            return;
        }

        struct client *c = find_slot();

        if(c == NULL || set_nonblocking(client_fd) == -1){
            printf("No room for client fd = %d\n", client_fd);
            close(client_fd);
            continue;
        }

        // send small messages right away, don't wait for more
        int on = 1;
        setsockopt(client_fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));

        c->in_use = 1;
        c->fd = client_fd;
        c->len = 0;

        c->last_seen = seconds_now();  // it just arrived
        c->keepalive = 0;            // no limit until its CONNECT tells us
        c->last_id = 0;              // no packet IDs used yet
        c->connected = 0;            // no CONNECT yet
        c->id_length = 0;
        c->clean = 1;
        c->away = 0;

        // watch this client; when it's ready, epoll gives us back c
        struct epoll_event ev;
        ev.events = EPOLLIN;
        ev.data.ptr = c;
        if(epoll_ctl(epfd, EPOLL_CTL_ADD, client_fd, &ev) == -1){
            perror("Failed to watch the new client");
            close(client_fd);
            c->in_use = 0;
            continue;
        }

        printf("client fd = %d connected\n", client_fd);
    }
}


// A client has bytes for us: read all of them into its buffer, then process it.
static void read_client(struct client *c){
    // it was closed a moment ago, because its name connected again
    if(c->in_use == 0 || c->away == 1){
        return;
    }

    while(1){
        int space = BUF_SIZE - c->len;

        // the buffer is full: handle the packets in it to make room
        if(space == 0){
            if(process_buffer(c) == -1){
                close_client(c);
                return;
            }

            // still full, so it's one packet that will never fit
            if(c->len == BUF_SIZE){
                printf("Buffer full, packet too big\n");
                close_client(c);
                return;
            }
            return;     // epoll wakes us again for the rest, after the other clients had their turn
        }

        ssize_t n = read(c->fd, c->buf + c->len, space);

        if(n == -1){
            if(errno == EAGAIN || errno == EWOULDBLOCK){
                break; // read everything for now
            }
            perror("Failed to read from the cleint");
            close_client(c);
            return;
        }

        if(n == 0){
            printf("Client disconnected\n");
            process_buffer(c); // handle what it sent before hanging up
            close_client(c);
            return;
        }

        c->len = c->len + n;
        
        // we just heard from this client
        c->last_seen = seconds_now();

    }

    if(process_buffer(c) == -1){
        close_client(c);
    }
}

// Drops every client that has been quiet for longer than 1.5 × its keep-alive.
static void drop_silent_clients(void){
    time_t now = seconds_now();   // the clock right now

    for(int i=0; i<MAX_CLIENTS; i++){
        struct client *c = &clients[i];

        // skip free slots, clients that are away, and clients with no time limit (keep-alive 0)
        if(c->in_use == 0 || c->away == 1 || c->keepalive == 0){
            continue;
        }

        long quiet = now - c->last_seen;   // seconds since we last heard from it

        // quiet for longer than 1.5 × its keep-alive
        if(quiet > c->keepalive * 3 / 2){
            printf("client fd = %d went silent\n", c->fd);
            close_client(c);
        }
    }
}

// Disconnects every client that couldn't keep up (see send_packet).
static void drop_slow_clients(void){
    for(int i=0; i<MAX_CLIENTS; i++){
        if(clients[i].in_use == 1 && clients[i].too_slow == 1){
            close_client(&clients[i]);
        }
    }
}

// Sends every message again that has waited too long for its PUBACK.
static void resend_late(void){
    time_t now = seconds_now();   // the clock right now

    for(int i=0; i<MAX_PENDING; i++){
        struct pending *p = &pendings[i];

        // skip free slots, and clients that are away
        if(p->in_use == 0 || p->c->away == 1){
            continue;
        }

        long waited = now - p->sent_at;        // seconds since we sent it

        // not late yet
        if(waited < RESEND_AFTER){
            continue;
        }

        // send it again
        send_pending(p);
    }
}

// Finds a client we remember by its name, or NULL.
static struct client *find_remembered(const unsigned char *id, int id_length){
    for(int i=0; i<MAX_CLIENTS; i++){
        struct client *c = &clients[i];
        if(c->in_use == 1 && c->id_length == id_length && memcmp(c->id, id, id_length) == 0){
            return c;
        }
    }
    return NULL;
}


// The broker is starting: does again what one line of the log says.
static void restore_line(const struct wal_record *r){
    struct client *c = find_remembered(r->id, r->id_length);

    // a client to remember
    if(r->type == 'C' && c == NULL){
        c = find_slot();
        if(c == NULL){
            printf("No room to restore a client.\n");
            return;
        }
        c->in_use = 1;
        c->fd = -1;
        c->len = 0;
        c->last_seen = seconds_now();
        c->keepalive = 0;
        c->last_id = 0;
        c->connected = 1;
        c->clean = 0;
        c->away = 0;       // restore_log marks everyone away at the end
        memcpy(c->id, r->id, r->id_length);
        c->id_length = r->id_length;
        return;
    }

    if(c == NULL){
        return;     // we don't know this client anymore
    }

    if(r->type == 'F'){
        forget_client(c);
    }
    if(r->type == 'S' && r->data_length >= 1){
        add_subscription(c, r->data + 1, r->data_length - 1, r->data[0]);
    }
    if(r->type == 'U'){
        remove_subscription(c, r->data, r->data_length);
    }
    if(r->type == 'M' && r->data_length > 2){
        int packet_id = r->data[0] * 256 + r->data[1];
        c->last_id = packet_id;     // keep counting from here
        if(add_pending(c, packet_id, r->data + 2, r->data_length - 2) == -1){
            printf("No room to restore a message.\n");
        }
    }
    if(r->type == 'A' && r->data_length >= 2){
        remove_pending(c, r->data[0] * 256 + r->data[1]);
    }
}


// The broker is starting: reads the log and remembers everything again.
static int restore_log(void){
    int lines = wal_open(LOG_FILE, restore_line);
    if(lines == -1){
        return -1;
    }

    // nobody is connected yet
    int count = 0;
    for(int i=0; i<MAX_CLIENTS; i++){
        if(clients[i].in_use == 1){
            clients[i].away = 1;
            count = count + 1;
        }
    }
    printf("Read %d lines from the log, %d clients remembered.\n", lines, count);
    return 0;
}


// The log only grows. When it's big, write a new one with only what is true right now.
static void clean_log(void){
    static long clean_at = CLEAN_AT;

    if(wal_size() < clean_at){
        return;
    }

    long before = wal_size();
    int ok = 1;

    if(wal_start_new() == -1){
        clean_at = before * 2;     // try again later
        return;
    }

    // the clients we remember
    for(int i=0; i<MAX_CLIENTS; i++){
        if(clients[i].in_use == 1 && log_client(&clients[i], 'C', NULL, 0) == -1){
            ok = 0;
        }
    }

    // their topics
    for(int i=0; i<MAX_SUBS && ok == 1; i++){
        if(subs[i].in_use == 1 &&
           log_subscription(subs[i].c, subs[i].qos, (unsigned char *)subs[i].topic, strlen(subs[i].topic)) == -1){
            ok = 0;
        }
    }

    // the messages that still wait, oldest first
    struct pending *p = next_pending(NULL, 0);
    while(p != NULL && ok == 1){
        if(log_message(p->c, p->packet_id, p->pkt, p->pkt_len) == -1){
            ok = 0;
        }
        p = next_pending(NULL, p->number);
    }

    if(wal_finish_new(ok) == 0){
        printf("Cleaned up the log: %ld bytes before, %ld now.\n", before, wal_size());
    }

    // next time: when it has doubled
    clean_at = wal_size() * 2;
    if(clean_at < CLEAN_AT){
        clean_at = CLEAN_AT;
    }
}


int main(int argc, char **argv){

    // ./hello -v prints every packet
    if(argc > 1 && strcmp(argv[1], "-v") == 0){
        verbose = 1;
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler= handle_sigint;
    sigaction(SIGINT, &sa, NULL);

    // sending to a client that is gone must not kill the broker
    signal(SIGPIPE, SIG_IGN);


    printf("Hello World!\n");
    //Creating the socket
    int fd= socket(AF_INET,SOCK_STREAM, 0);

    if(fd==-1){
        perror("The socket can not be created.");

        return 1;
    }


    int on=1;

    printf("socket fd = %d\n", fd);
    //Changeing the settings
    int setting = setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));

    if(setting==-1){
        perror("Failed to change the setting");
        close(fd);
        return 1;
    }

    //adress label for your server
    struct sockaddr_in addr;

    //sets the adress labels's values to 0
    memset(&addr, 0, sizeof(addr));

    addr.sin_family=AF_INET;
    addr.sin_port=htons(1883);
    addr.sin_addr.s_addr=INADDR_ANY;

    // Puts addr label on the fs socket
    int label=bind(fd, (struct sockaddr *)&addr, sizeof(addr));

    if(label==-1){
        perror("Failed to label the socket");
        close(fd);
        return 1;
    }

    // remember what we knew before the last stop or crash
    if(restore_log() == -1){
        close(fd);
        return 1;
    }

    // makes the server listen for clients
    int listening = listen(fd,10);

    if(listening==-1){
        perror("Failed to start letting clients connect to this socket");
        close(fd);
        return 1;
    }

    if(set_nonblocking(fd) == -1){
        perror("Failed to make the server socket non-blocking");
        close(fd);
        return 1;
    }

    // make the watch list and put the server socket on it
    epfd = epoll_create1(0);

    if(epfd == -1){
        perror("Failed to create epoll");
        close(fd);
        return 1;
    }

    struct epoll_event ev;
    ev.events = EPOLLIN;
    ev.data.ptr = NULL; // NULL means "this is the server socket"

    if(epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev) == -1){
        perror("Failed to watch the server socket");
        close(epfd);
        close(fd);
        return 1;
    }

    struct epoll_event events[MAX_EVENTS];

    while(running == 1){

        // sleep until some sockets are ready (wake up every second to check Ctrl+C)
        int ready = epoll_wait(epfd, events, MAX_EVENTS, 1000);

        if(ready == -1){
            if(errno == EINTR){
                continue; // Ctrl+C woke us up
            }
            perror("epoll_wait failed");
            break;
        }

        for(int i=0; i<ready; i++){
            struct client *c = events[i].data.ptr;

            if(c == NULL){
                accept_clients(fd);
            }else{
              read_client(c); 
            }
        } 
        
        // drop clients that went silent
        drop_silent_clients();

        // make room for new clients
        keep_slots_free();

        // keep the log file short
        clean_log();

        // send unconfirmed messages again
        resend_late();

        // disconnect clients that couldn't keep up
        drop_slow_clients();
    }

    // close every client that is still connected
    for(int i=0; i<MAX_CLIENTS; i++){
        if(clients[i].in_use && clients[i].away == 0){
            close_client(&clients[i]);
        }
    }

    wal_sync();
    wal_close();
    close(epfd);
    close(fd);
    return 0;
}
