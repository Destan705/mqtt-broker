#ifndef PARSER_H
#define PARSER_H

// Reads the remaining length of a packet.
// buf = the packet, n = how many bytes we really have.
// Returns the length, or -1 if it is broken.
// Also puts the position of the first byte after the length into start.
int parse_length(const unsigned char *buf, int n, int *start);

// Checks a CONNECT packet. start = first byte after the length.
// Returns  0 if it is fine,
//         -1 if the protocol is not MQTT,
//         -2 if the client ID length is wrong (or the packet is too short).
int check_connect(const unsigned char *buf, int n, int start);

#endif
