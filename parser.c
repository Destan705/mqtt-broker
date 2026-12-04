#include <string.h>
#include "parser.h"

int parse_length(const unsigned char *buf, int n, int *start){
    int length = 0;
    int multiplier = 1;

    for(int i=1; i<5 && i<n; i++){
        length = length + ( (buf[i]&0x7F) * multiplier);
        multiplier = multiplier * 128;

        // this is the last length byte
        if( (buf[i] & 0x80)==0){
            *start = i+1;
            return length;
        }
    }

    // no byte ever said "I'm the last one"
    return -1;
}

int check_connect(const unsigned char *buf, int n, int start){
    // too short to hold everything before the client's name
    if(start+12 > n){
        return -2;
    }

    if(memcmp(&buf[start+2], "MQTT", 4) != 0){
        return -1;
    }

    int id_length = buf[start+10] * 256 + buf[start+11];

    // the name would end past the last byte the client sent
    if(start+12+id_length > n){
        return -2;
    }

    return 0;
}
