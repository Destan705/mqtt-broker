#!/usr/bin/env python3
# Sends 16 broken packets to a running broker, and checks that it refuses each one.
#   make broken                          starts the broker and runs this once
#   python3 tests/broken_packets.py 3    3 times in a row, against a broker that is already running

import socket
import sys

ADDRESS = ("127.0.0.1", 1883)

# a correct CONNECT, for the packets that are only broken after it
CONNECT = b"\x10\x0d\x00\x04MQTT\x04\x02\x00\x3c\x00\x01a"

PACKETS = [
    ("length that never ends",        b"\x10\xff\xff\xff\xff\xff"),
    ("wrong protocol name",           b"\x10\x0d\x00\x04MQTX\x04\x02\x00\x3c\x00\x01a"),
    ("fake client ID length",         b"\x10\x0d\x00\x04MQTT\x04\x02\x00\x3c\xff\xffa"),
    ("wrong MQTT version",            b"\x10\x0d\x00\x04MQTT\x05\x02\x00\x3c\x00\x01a"),
    ("no CONNECT first",              b"\xc0\x00"),
    ("second CONNECT",                CONNECT + CONNECT),
    ("SUBSCRIBE too short",           CONNECT + b"\x82\x01\x00"),
    ("SUBSCRIBE with no topics",      CONNECT + b"\x82\x02\x00\x01"),
    ("SUBSCRIBE fake topic length",   CONNECT + b"\x82\x06\x00\x01\xff\xfft\x00"),
    ("SUBSCRIBE empty topic",         CONNECT + b"\x82\x05\x00\x01\x00\x00\x00"),
    ("SUBSCRIBE broken + filter",     CONNECT + b"\x82\x07\x00\x01\x00\x02a+\x00"),
    ("SUBSCRIBE broken # filter",     CONNECT + b"\x82\x08\x00\x01\x00\x03#/a\x00"),
    ("SUBSCRIBE QoS 3",               CONNECT + b"\x82\x06\x00\x01\x00\x01t\x03"),
    ("PUBLISH fake topic length",     CONNECT + b"\x30\x05\xff\xfftx1"),
    ("PUBLISH to a wildcard",         CONNECT + b"\x30\x05\x00\x01+hi"),
    ("PUBLISH QoS 1 with no ID",      CONNECT + b"\x32\x03\x00\x01t"),
]


# Sends one packet. Returns True if the broker refused it.
def is_refused(packet):
    s = socket.create_connection(ADDRESS)
    s.settimeout(1)                   # wait at most 1 second
    s.sendall(packet)

    try:
        while True:
            answer = s.recv(100)      # read what the broker sends back
            if answer == b"":         # empty = the broker hung up
                return True
    except ConnectionResetError:      # it hung up before reading everything
        return True
    except socket.timeout:            # still connected after 1 second
        return False
    finally:
        s.close()


rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 1
failed = 0

for r in range(rounds):
    for name, packet in PACKETS:
        try:
            refused = is_refused(packet)
        except ConnectionRefusedError:
            print("The broker is not running (or it crashed).")
            sys.exit(1)

        if not refused:
            failed += 1
            print(f"Round {r + 1}: FAILED, the broker accepted: {name}")

print(f"{failed} of {rounds * len(PACKETS)} broken packets were accepted")
sys.exit(1 if failed else 0)
