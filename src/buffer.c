#include <string.h>
#include "buffer.h"
#include "parser.h"

int process_buffer(struct client *c){
      while(c->len >= 2){

    int start = 0;//where the real content begins (Postion of the first byte after the header).
    
    int length = parse_length(c->buf, c->len, &start);//how many bytes come after the header.
    // the length isn't finished: wait for more, or drop the client if it's broken
    if(length == -1){
        if(c->len < 5){
            return 0;
        }
        return -1;
    }

    int total = start + length; //how many bytes the whole packet has. 

    //if we have fewer bytes than the whole packet needs, stop and wait for more.
    if(c->len < total){
    return 0;// keep the client
    }

    // handle the full packet; if it's bad, drop the client
    if(handle_packet(c, c->buf, total) == -1){
    return -1;
    }

    int leftover =  c->len - total;//the bytes that have not been handled yet

    memmove(c->buf, c->buf+total, leftover);
    c->len = leftover;
    }


    return 0;


}
