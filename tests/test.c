#include <stdio.h>
#include <string.h>
#include "parser.h"
#include "buffer.h"
#include "subs.h"
#include "tree.h"
#include "qos.h"
#include "wal.h"

// A fake handle_packet: it only counts how many packets it was given.
static int handled = 0;

int handle_packet(struct client *c, const unsigned char *pkt, int pkt_len){
    (void)c;
    (void)pkt;
    (void)pkt_len;
    handled++;
    return 0;
}

// For the log tests: wal_open calls this once for every line it reads back.
static int lines_read = 0;

static void count_line(const struct wal_record *r){
    (void)r;
    lines_read = lines_read + 1;
}


int main(void){
    int start = 0;
    int failed = 0;

    // Test 1: short length
    unsigned char test1[2] = {0x10, 0x0c};

    if(parse_length(test1, 2, &start) == 12){
        printf("Test 1 passed\n");
    }else{
        printf("Test 1 FAILED\n");
        failed++;
    }

    // Test 2: long length
    unsigned char test2[3] = {0x10 , 0xc8, 0x01};

    if(parse_length(test2, 3, &start) == 200){
        printf("Test 2 passed\n");
    }else{
        printf("Test 2 FAILED\n");
        failed++;
    }

     // Test 3: broken length
    unsigned char test3[5] = {0x10 , 0xff, 0xff, 0xff, 0xff};

    if(parse_length(test3, 5, &start) == -1){
        printf("Test 3 passed\n");
    }else{
        printf("Test 3 FAILED\n");
        failed++;
    }


    // Test 4: good CONNECT
    unsigned char test4[14] = {0x10, 0x0c, 0x00, 0x04, 0x4d, 0x51, 0x54, 0x54, 0x04, 0x02, 0x00, 0x3c, 0x00, 0x00};

    if(check_connect(test4, 14, 2) == 0){
        printf("Test 4 passed\n");
    }else{
        printf("Test 4 FAILED\n");
        failed++;
    }

    // Test 5: wrong CONNECT
    unsigned char test5[14] = {0x10, 0x0c, 0x00, 0x04, 0x50, 0x49, 0x5a, 0x5a, 0x04, 0x02, 0x00, 0x3c, 0x00, 0x00};

    if(check_connect(test5, 14, 2) == -1){
        printf("Test 5 passed\n");
    }else{
        printf("Test 5 FAILED\n");
        failed++;
    }

        // Test 6: good CONNECT
    unsigned char test6[14] = {0x10, 0x0c, 0x00, 0x04, 0x4d, 0x51, 0x54, 0x54, 0x04, 0x02, 0x00, 0x3c, 0xff, 0xff};

    if(check_connect(test6, 14, 2) == -2){
        printf("Test 6 passed\n");
    }else{
        printf("Test 6 FAILED\n");
        failed++;
    }

    // Test 7: half a packet. It says 14 bytes, but only 8 have arrived.
    static struct client c;
    unsigned char test7[8] = {0x10, 0x0c, 0x00, 0x04, 0x4d, 0x51, 0x54, 0x54};

    handled = 0;                  // no packets handled yet
    memcpy(c.buf, test7, 8);      // put the bytes in the client's buffer
    c.len = 8;                    // say how many there are

    // keep the client, handle nothing, and keep all 8 bytes
    if(process_buffer(&c) == 0 && handled == 0 && c.len == 8){
        printf("Test 7 passed\n");
    }else{
        printf("Test 7 FAILED\n");
        failed++;
    }

    unsigned char test8[4] = {0xc0, 0x00, 0xc0, 0x00};  // the letters

    handled = 0;               // start counting from 0
    memcpy(c.buf, test8, 4);   // put them in the mailbox
    c.len = 4;                 // say how many bytes there are

    // Test 8: two packets glued together
    if(process_buffer(&c) == 0 && handled == 2 && c.len == 0){
        printf("Test 8 passed\n");
    }else{
        printf("Test 8 FAILED\n");
        failed++;
    }

    unsigned char test9[6] = {0xc0, 0x00, 0x10, 0x0c, 0x00, 0x04}; // the letters

    handled = 0;               // start counting from 0
    memcpy(c.buf, test9, 6);   // put them in the mailbox
    c.len = 6;                 // say how many bytes there are

    // Test 9: one and a half packets
    if(process_buffer(&c) == 0 && handled == 1 && c.len == 4){
        printf("Test 9 passed\n");
    }else{
        printf("Test 9 FAILED\n");
        failed++;
    }

        // Test 10: a subscription gets saved in the first mailbox
    unsigned char topic10[4] = {'t', 'e', 's', 't'};

    if(add_subscription(&c, topic10, 4, 0) == 0 &&
       subs[0].in_use == 1 &&
       strcmp(subs[0].topic, "test") == 0){
        printf("Test 10 passed\n");
    }else{
        printf("Test 10 FAILED\n");
        failed++;
    }

        // Test 11: a topic too long for a mailbox is refused
    unsigned char topic11[256];
    memset(topic11, 'A', 256);    // 256 letter A's

    if(add_subscription(&c, topic11, 256, 0) == -1 &&
       subs[1].in_use == 0){
        printf("Test 11 passed\n");
    }else{
        printf("Test 11 FAILED\n");
        failed++;
    }

        // Test 12: when every mailbox is taken, the next one is refused
    static struct client crowd[MAX_SUBS];   // a different client for every mailbox
    for(int i=1; i<MAX_SUBS; i++){          // mailbox 0 is already taken by test 10
        add_subscription(&crowd[i], topic10, 4, 0);
    }

    if(add_subscription(&crowd[0], topic10, 4, 0) == -1){
        printf("Test 12 passed\n");
    }else{
        printf("Test 12 FAILED\n");
        failed++;
    }

    for(int i=1; i<MAX_SUBS; i++){          // everyone leaves again
        remove_subscriptions(&crowd[i]);
    }

          // Test 13: level_end finds where each level ends
    const unsigned char *topic13 = (const unsigned char *)"okul/sinif1";

    if(level_end(topic13, 11, 0) == 4 &&     // the first level, okul
       level_end(topic13, 11, 5) == 11){     // the last level, sinif1
        printf("Test 13 passed\n");
    }else{
        printf("Test 13 FAILED\n");
        failed++;
    }

        // Test 14: an exact topic matches only its own node
    remove_subscriptions(&c);     // start with an empty tree
    const unsigned char *topic14 = (const unsigned char *)"okul/sinif1/sicaklik";
    int found[10];                // match_nodes writes the node numbers here

    int exact = add_path(topic14, 20);     // the node for this topic

    if(match_nodes(topic14, 20, found, 10) == 1 &&
       found[0] == exact){
        printf("Test 14 passed\n");
    }else{
        printf("Test 14 FAILED\n");
        failed++;
    }

        // Test 15: '+' matches any name at its level
    const unsigned char *plus15 = (const unsigned char *)"okul/+/sicaklik";         // a subscription
    const unsigned char *message15 = (const unsigned char *)"okul/sinif2/sicaklik"; // a message

    add_path(plus15, 15);     // put the subscription in the tree

    if(match_nodes(topic14, 20, found, 10) == 2 &&       // sinif1: Ayse and Mehmet
       match_nodes(message15, 20, found, 10) == 1){      // sinif2: only Mehmet
        printf("Test 15 passed\n");
    }else{
        printf("Test 15 FAILED\n");
        failed++;
    }

        // Test 16: '+' must be a whole level on its own
    const unsigned char *good16 = (const unsigned char *)"okul/+/sicaklik";
    const unsigned char *bad16 = (const unsigned char *)"okul/sin+f";

    if(valid_filter(good16, 15) == 1 &&
       valid_filter(bad16, 10) == 0 &&
       valid_filter(good16, 0) == 0){
        printf("Test 16 passed\n");
    }else{
        printf("Test 16 FAILED\n");
        failed++;
    }

        // Test 17: a client's nodes are removed when it leaves
    const unsigned char *topic17 = (const unsigned char *)"ev/salon";

    add_subscription(&c, topic17, 8, 0);          // the client subscribes
    int before = find_path(topic17, 8);        // look for the node

    remove_subscriptions(&c);                  // the client leaves
    int after = find_path(topic17, 8);         // look again

    if(before != 0 && after == 0){             // it was there, and now it's gone
        printf("Test 17 passed\n");
    }else{
        printf("Test 17 FAILED\n");
        failed++;
    }

    // Test 18: '#' matches everything below its level
    const unsigned char *hash18 = (const unsigned char *)"ev/#";              // a subscription
    const unsigned char *home18 = (const unsigned char *)"ev/salon/isik";     // a message
    const unsigned char *garden18 = (const unsigned char *)"bahce/isik";      // a message

    add_path(hash18, 4);     // put the subscription in the tree

    if(match_nodes(home18, 13, found, 10) == 1 &&        // inside ev
       match_nodes(garden18, 10, found, 10) == 0 &&      // not inside ev
       valid_filter((const unsigned char *)"ev/#/isik", 9) == 0){   // '#' must be last
        printf("Test 18 passed\n");
    }else{
        printf("Test 18 FAILED\n");
        failed++;
    }

    // Test 19: unsubscribing removes one topic and keeps the other
    const unsigned char *park19 = (const unsigned char *)"park";
    const unsigned char *deniz19 = (const unsigned char *)"deniz";

    add_subscription(&c, park19, 4, 0);
    add_subscription(&c, deniz19, 5, 0);

    remove_subscription(&c, park19, 4);        // stop only park

    int park = find_path(park19, 4);           // look for both nodes
    int deniz = find_path(deniz19, 5);

    if(park == 0 && deniz != 0){               // park is gone, deniz stayed
        printf("Test 19 passed\n");
    }else{
        printf("Test 19 FAILED\n");
        failed++;
    }

    // Test 20: subscribing twice to one topic counts once
    const unsigned char *kedi20 = (const unsigned char *)"kedi";

    add_subscription(&c, kedi20, 4, 0);
    add_subscription(&c, kedi20, 4, 0);       // the same client, the same topic

    if(nodes[find_path(kedi20, 4)].waiting == 1){
        printf("Test 20 passed\n");
    }else{
        printf("Test 20 FAILED\n");
        failed++;
    }

    // Test 21: a PUBACK removes only that client's message
    static struct client ayse, mehmet;
    unsigned char pkt21[4] = {0x32, 0x02, 0x00, 0x01};

    add_pending(&ayse, 1, pkt21, 4);        // slot 0
    add_pending(&mehmet, 1, pkt21, 4);      // slot 1

    remove_pending(&ayse, 1);               // Ayse confirms
    remove_pending(&ayse, 1);               // twice: must not touch Mehmet's

    if(pendings[0].in_use == 0 &&           // Ayse's slot is free
       pendings[1].in_use == 1){            // Mehmet's is still waiting
        printf("Test 21 passed\n");
    }else{
        printf("Test 21 FAILED\n");
        failed++;
    }

    // Test 22: when a client leaves, all of its messages go, and only its own
    add_pending(&ayse, 2, pkt21, 4);        // slot 0
    add_pending(&ayse, 3, pkt21, 4);        // slot 2

    remove_pendings(&ayse);                 // Ayse leaves

    if(pendings[0].in_use == 0 &&
       pendings[1].in_use == 1 &&           // Mehmet's stays
       pendings[2].in_use == 0){
        printf("Test 22 passed\n");
    }else{
        printf("Test 22 FAILED\n");
        failed++;
    }

    // Test 23: after the biggest packet ID, start again (never 0)
    mehmet.last_id = 65534;

    int first23 = next_packet_id(&mehmet);
    int second23 = next_packet_id(&mehmet);

    if(first23 == 65535 && second23 == 1){
        printf("Test 23 passed\n");
    }else{
        printf("Test 23 FAILED\n");
        failed++;
    }

    // Test 24: a full list refuses the next message
    remove_pendings(&mehmet);               // start with an empty list
    static struct client many24[3];         // one client can't fill it alone

    for(int i=0; i<MAX_PENDING; i++){       // fill every slot, taking turns
        add_pending(&many24[i % 3], i + 1, pkt21, 4);
    }

    int extra24 = add_pending(&ayse, 5000, pkt21, 4);     // Ayse has 0 messages, but the list is full

    for(int i=0; i<3; i++){                 // clean up
        remove_pendings(&many24[i]);
    }

    if(extra24 == -1){
        printf("Test 24 passed\n");
    }else{
        printf("Test 24 FAILED\n");
        failed++;
    }

    // Test 25: a packet that is too long is refused
    remove_pendings(&ayse);                 // empty the list again
    static unsigned char big25[BUF_SIZE + 1];

    int fits25 = add_pending(&ayse, 1, big25, BUF_SIZE);             // exactly fits
    int toolong25 = add_pending(&ayse, 2, big25, BUF_SIZE + 1);      // one byte too many

    if(fits25 == 0 && toolong25 == -1){
        printf("Test 25 passed\n");
    }else{
        printf("Test 25 FAILED\n");
        failed++;
    }

    // Test 26: a returning client keeps its topics
    static struct client old26, new26;
    const unsigned char *kus26 = (const unsigned char *)"kus";

    add_subscription(&old26, kus26, 3, 0);     // she subscribes
    move_subscriptions(&old26, &new26);        // she comes back in a new slot
    remove_subscriptions(&old26);              // forget the old slot

    int kept26 = find_path(kus26, 3);          // is her topic still there?

    remove_subscriptions(&new26);              // now she leaves for good
    int gone26 = find_path(kus26, 3);          // and now?

    if(kept26 != 0 && gone26 == 0){
        printf("Test 26 passed\n");
    }else{
        printf("Test 26 FAILED\n");
        failed++;
    }

    // Test 27: a returning client keeps its unconfirmed messages
    add_pending(&old26, 7, pkt21, 4);          // one message waits for her
    move_pendings(&old26, &new26);             // she comes back in a new slot
    remove_pendings(&old26);                   // forget the old slot

    int count27 = 0;                           // messages waiting for the new slot
    for(int i=0; i<MAX_PENDING; i++){
        if(pendings[i].in_use == 1 && pendings[i].c == &new26){
            count27 = count27 + 1;
        }
    }
    remove_pendings(&new26);                   // clean up

    if(count27 == 1){
        printf("Test 27 passed\n");
    }else{
        printf("Test 27 FAILED\n");
        failed++;
    }

    // Test 28: an away client can't fill the whole list
    new26.away = 1;                            // she's away

    for(int i=0; i<MAX_AWAY; i++){             // give her as many as allowed
        add_pending(&new26, i + 1, pkt21, 4);
    }

    int extra28 = add_pending(&new26, 500, pkt21, 4);     // one too many for her
    int other28 = add_pending(&mehmet, 1, pkt21, 4);      // is there still room for Mehmet?

    remove_pendings(&new26);                   // clean up
    remove_pendings(&mehmet);

    if(extra28 == -1 && other28 == 0){
        printf("Test 28 passed\n");
    }else{
        printf("Test 28 FAILED\n");
        failed++;
    }

    // Test 29: the log gives back what we wrote
    const unsigned char *id29 = (const unsigned char *)"ayse";
    const unsigned char *okul29 = (const unsigned char *)"okul";

    remove("test.wal");                             // start with no file
    wal_open("test.wal", count_line);

    wal_add('C', id29, 4, NULL, 0);                 // ayse is a client
    wal_add('S', id29, 4, okul29, 4);               // ayse wants okul
    wal_close();                                    // the broker stops

    int lines29 = wal_open("test.wal", count_line); // the broker starts again
    wal_close();

    if(lines29 == 2){
        printf("Test 29 passed\n");
    }else{
        printf("Test 29 FAILED\n");
        failed++;
    }

    // Test 30: a broken last line is cut off, the good ones stay
    unsigned char broken30[11] = {0,0,0,3, 1,2,3,4, 'M',0,'x'};   // wrong checksum

    FILE *f30 = fopen("test.wal", "ab");            // "ab" = add at the end
    fwrite(broken30, 1, 11, f30);
    fclose(f30);

    int lines30 = wal_open("test.wal", count_line); // the broker starts again
    wal_add('A', id29, 4, okul29, 2);               // write one more good line
    wal_close();

    int after30 = wal_open("test.wal", count_line); // and start once more
    wal_close();

    if(lines30 == 2 && after30 == 3){
        printf("Test 30 passed\n");
    }else{
        printf("Test 30 FAILED\n");
        failed++;
    }

    // Test 31: cleaning up keeps only what we copied
    wal_open("test.wal", count_line);               // 3 lines in here

    wal_start_new();                                // a new, empty log
    wal_add('C', id29, 4, NULL, 0);                 // copy only "ayse is a client"
    wal_finish_new(1);                              // swap them (1 = all went well)
    wal_close();

    int lines31 = wal_open("test.wal", count_line); // the broker starts again
    wal_close();
    remove("test.wal");                             // clean up after the tests

    if(lines31 == 1){
        printf("Test 31 passed\n");
    }else{
        printf("Test 31 FAILED\n");
        failed++;
    }

    // Test 32: an online client can't fill the whole list
    static struct client greedy32;                  // away is 0, so it's online

    for(int i=0; i<MAX_ONLINE; i++){                // give it as many as allowed
        add_pending(&greedy32, i + 1, pkt21, 4);
    }

    int extra32 = add_pending(&greedy32, 5000, pkt21, 4);     // one too many for it
    int other32 = add_pending(&mehmet, 1, pkt21, 4);          // is there still room for Mehmet?

    remove_pendings(&greedy32);                     // clean up
    remove_pendings(&mehmet);

    if(extra32 == -1 && other32 == 0){
        printf("Test 32 passed\n");
    }else{
        printf("Test 32 FAILED\n");
        failed++;
    }

    return failed == 0 ? 0 : 1;
}



