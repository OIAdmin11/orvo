// wy_proto -- minimal Wyoming protocol (https://github.com/OHF-Voice/wyoming) codec over a
// POSIX/lwIP socket.  Wire format, per event:
//   {"type": "...", "version": "...", "data_length": N, "payload_length": M}\n
//   <N bytes of UTF-8 JSON data> <M bytes of binary payload>
// ("data" may also be inlined in the header line; both forms are accepted on read.)
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"

#ifdef __cplusplus
extern "C" {
#endif

#define WY_VERSION "1.11.0"
#define WY_MAX_LINE 8192
#define WY_MAX_DATA 16384
#define WY_MAX_PAYLOAD (256 * 1024)

typedef struct {
    char type[48];
    cJSON *data;          // always an object (possibly empty); owned
    uint8_t *payload;     // may be NULL; points into the reader's payload buffer (valid until the next read)
    uint32_t payload_len;
} wy_event_t;

typedef struct {
    int fd;
    uint8_t buf[4096];
    int len, pos;
    uint8_t *pbuf;        // payload buffer, reused for every event (grown on demand, never per chunk)
    size_t pcap;
} wy_reader_t;

void wy_reader_init(wy_reader_t *r, int fd);    // keeps r->pbuf (zero the struct once before first use)
// Blocking read of one event. Returns 1 on success, 0 on clean EOF, -1 on error/garbage.
int wy_read_event(wy_reader_t *r, wy_event_t *ev);
// True if bytes are already buffered (so select() would not wake us).
bool wy_reader_has_buffered(const wy_reader_t *r);
void wy_event_free(wy_event_t *ev);

// Serialize + send one event (data may be NULL, payload may be NULL). Not locked: callers
// that write from several threads must hold their own mutex. Returns 0 on success.
int wy_write_event(int fd, const char *type, const cJSON *data, const void *payload, uint32_t payload_len);
// Same with data already serialized (data_json may be NULL): no allocation, for the mic stream.
int wy_write_event_raw(int fd, const char *type, const char *data_json, const void *payload, uint32_t payload_len);

// Helpers for reading fields from ev->data.
const char *wy_get_str(const wy_event_t *ev, const char *key, const char *dflt);
double wy_get_num(const wy_event_t *ev, const char *key, double dflt);
bool wy_get_bool(const wy_event_t *ev, const char *key, bool dflt);

#ifdef __cplusplus
}
#endif
