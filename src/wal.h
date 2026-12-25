#ifndef WAL_H
#define WAL_H

#include "client.h"

// The log file (write-ahead log). The broker writes down everything it must not forget,
// one record after another, and reads it back when it starts again.

#define WAL_MAX_DATA (BUF_SIZE + 16)   // biggest data one record can hold

// One record, as we read it back from the file.
struct wal_record {
    int type;                    // what happened, for example 'M' = a message was saved
    const unsigned char *id;     // which client it is about
    int id_length;
    const unsigned char *data;   // the rest, for example the message
    int data_length;
};

// Opens the log file (makes it if it isn't there) and calls handle once for every good record.
// A broken end, from a crash in the middle of a write, is cut off.
// Returns how many records it read, or -1 if the file can't be used.
int wal_open(const char *path, void (*handle)(const struct wal_record *r));

// Adds one record at the end of the file. Returns 0 if it was written, -1 if not.
int wal_add(int type, const unsigned char *id, int id_length, const unsigned char *data, int data_length);

// Waits until everything we added is really on the disk. Returns 0 if it is, -1 if not.
int wal_sync(void);

// How big the log file is, in bytes.
long wal_size(void);

// Cleaning up: starts an empty new file next to the old one. From now on wal_add writes there.
// Returns 0, or -1 if it can't (then we just keep using the old file).
int wal_start_new(void);

// Puts the new file in the place of the old one. Call it when the new file is complete.
// ok = 0 means something went wrong: throw the new file away and keep the old one.
// Returns 0 if the new file is in use, -1 if we kept the old one.
int wal_finish_new(int ok);

void wal_close(void);

#endif
