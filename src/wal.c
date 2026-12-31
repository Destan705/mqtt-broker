#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <libgen.h>
#include "wal.h"

// One record in the file:
//   4 bytes  length of the body
//   4 bytes  checksum of the body
//   body:    type (1) + ID length (1) + ID + data
#define HEADER 8
#define MAX_BODY (2 + MAX_ID + WAL_MAX_DATA)

static int log_fd = -1;       // the open log file
static off_t log_size = 0;    // where the last good record ends
static int unsynced = 0;      // 1 = we added something that may not be on the disk yet
static int folder_unsynced = 0;   // 1 = the folder may still point to the old file

static char log_path[4000];       // where the log file is
static char new_path[4010];       // where we build a new one

static int old_fd = -1;           // while cleaning up: the old file, still the real one
static off_t old_size = 0;
static int old_unsynced = 0;


// A number made from all the bytes (CRC-32). If one byte changes, the number changes too.
static uint32_t checksum(const unsigned char *bytes, int n){
    uint32_t crc = 0xFFFFFFFF;
    for(int i=0; i<n; i++){
        crc = crc ^ bytes[i];
        for(int bit=0; bit<8; bit++){
            if(crc & 1){
                crc = (crc >> 1) ^ 0xEDB88320;
            }else{
                crc = crc >> 1;
            }
        }
    }
    return ~crc;
}

static void put_number(unsigned char *to, uint32_t n){
    to[0] = n >> 24;
    to[1] = n >> 16;
    to[2] = n >> 8;
    to[3] = n;
}

static uint32_t get_number(const unsigned char *from){
    return ((uint32_t)from[0] << 24) | ((uint32_t)from[1] << 16) | ((uint32_t)from[2] << 8) | from[3];
}

// Reads exactly n bytes from one place in the file.
// Returns 1 if it got them all, 0 if the file ends first, -1 if reading failed.
static int read_all(unsigned char *to, int n, off_t from){
    int got = 0;
    while(got < n){
        ssize_t r = pread(log_fd, to + got, n - got, from + got);
        if(r == -1 && errno == EINTR){
            continue;
        }
        if(r == -1){
            return -1;
        }
        if(r == 0){
            return 0;
        }
        got = got + r;
    }
    return 1;
}

// Writes the folder to disk too, so a brand new log file can't disappear in a crash.
static int sync_folder(const char *path){
    char copy[4096];
    if(strlen(path) >= sizeof(copy)){
        return -1;
    }
    strcpy(copy, path);

    int folder = open(dirname(copy), O_RDONLY | O_DIRECTORY);
    if(folder == -1){
        return -1;
    }
    int result = fsync(folder);
    close(folder);
    return result;
}


int wal_open(const char *path, void (*handle)(const struct wal_record *r)){
    static unsigned char body[MAX_BODY];
    unsigned char header[HEADER];
    int count = 0;

    if(strlen(path) >= sizeof(log_path)){
        return -1;
    }
    strcpy(log_path, path);
    snprintf(new_path, sizeof(new_path), "%s.new", path);

    log_fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if(log_fd == -1){
        perror("Failed to open the log file");
        return -1;
    }
    log_size = 0;
    unsynced = 0;
    folder_unsynced = 0;

    off_t file_size = lseek(log_fd, 0, SEEK_END);
    if(file_size == -1 || sync_folder(path) == -1){
        perror("Failed to prepare the log file");
        wal_close();
        return -1;
    }

    while(1){
        int ok = read_all(header, HEADER, log_size);
        uint32_t length = 0;

        if(ok == 1){
            length = get_number(header);
            if(length < 2 || length > MAX_BODY){
                ok = 0;     // impossible length: broken record
            }
        }
        if(ok == 1){
            ok = read_all(body, length, log_size + HEADER);
        }

        // the disk has a problem: don't cut anything off
        if(ok == -1){
            perror("Failed to read the log file");
            wal_close();
            return -1;
        }

        // the end of the file, or a broken record
        if(ok == 0 || checksum(body, length) != get_number(header + 4) || 2 + body[1] > (int)length){
            break;
        }

        struct wal_record r;
        r.type = body[0];
        r.id_length = body[1];
        r.id = body + 2;
        r.data = body + 2 + r.id_length;
        r.data_length = length - 2 - r.id_length;
        handle(&r);

        count = count + 1;
        log_size = log_size + HEADER + length;
    }

    // cut off the broken end, so new records follow the good ones
    if(log_size < file_size){
        printf("Log file: cutting off %ld broken bytes at the end.\n", (long)(file_size - log_size));
        if(ftruncate(log_fd, log_size) == -1 || fsync(log_fd) == -1){
            perror("Failed to repair the log file");
            wal_close();
            return -1;
        }
    }

    return count;
}


int wal_add(int type, const unsigned char *id, int id_length, const unsigned char *data, int data_length){
    static unsigned char out[HEADER + MAX_BODY];

    if(log_fd == -1 || id_length > MAX_ID || data_length > WAL_MAX_DATA){
        return -1;
    }

    int length = 2 + id_length + data_length;
    unsigned char *body = out + HEADER;
    body[0] = type;
    body[1] = id_length;
    if(id_length > 0){
        memcpy(body + 2, id, id_length);
    }
    if(data_length > 0){
        memcpy(body + 2 + id_length, data, data_length);
    }
    put_number(out, length);
    put_number(out + 4, checksum(body, length));

    int total = HEADER + length;
    int done = 0;
    while(done < total){
        ssize_t w = pwrite(log_fd, out + done, total - done, log_size + done);
        if(w == -1 && errno == EINTR){
            continue;
        }
        if(w <= 0){
            // log_size didn't move, so the next record overwrites this half one
            perror("Failed to write to the log file");
            return -1;
        }
        done = done + w;
    }

    log_size = log_size + total;
    unsynced = 1;
    return 0;
}


int wal_sync(void){
    if(log_fd == -1){
        return -1;
    }
    if(folder_unsynced == 1){
        if(sync_folder(log_path) == -1){
            perror("Failed to save the folder to disk");
            return -1;
        }
        folder_unsynced = 0;
    }
    if(unsynced == 0){
        return 0;     // nothing new
    }
    if(fsync(log_fd) == -1){
        perror("Failed to save the log file to disk");
        return -1;
    }
    unsynced = 0;
    return 0;
}


long wal_size(void){
    return log_size;
}


int wal_start_new(void){
    if(log_fd == -1 || old_fd != -1){
        return -1;
    }

    int fd = open(new_path, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if(fd == -1){
        perror("Failed to make a new log file");
        return -1;
    }

    // keep the old one aside
    old_fd = log_fd;
    old_size = log_size;
    old_unsynced = unsynced;

    log_fd = fd;
    log_size = 0;
    unsynced = 1;
    return 0;
}


int wal_finish_new(int ok){
    if(old_fd == -1){
        return -1;
    }

    // the new file must be on the disk before it takes the old one's place.
    // rename is all or nothing: after a crash we have the old file or the new one, never half
    if(ok == 0 || fsync(log_fd) == -1 || rename(new_path, log_path) == -1){
        printf("Could not clean up the log, keeping the old one.\n");
        close(log_fd);
        unlink(new_path);
        log_fd = old_fd;
        log_size = old_size;
        unsynced = old_unsynced;
        old_fd = -1;
        return -1;
    }

    close(old_fd);
    old_fd = -1;
    unsynced = 0;
    folder_unsynced = 1;     // wal_sync takes care of it
    wal_sync();
    return 0;
}


void wal_close(void){
    if(log_fd != -1){
        close(log_fd);
        log_fd = -1;
    }
}
