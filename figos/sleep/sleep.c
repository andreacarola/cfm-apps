#include <stdint.h>
#include <string.h>
#include "figos_app.h"

FIG_APP("sleep", "Sleep", "9BC2E5", "timelapse");
FIG_ICON("sleep.icon");

#define HISTORY_MAX 32
#define MAGIC 0x31504c53u
#define POLL_SECONDS 3600
#define RETRY_SECONDS 5
#define ZONE_MAGIC 0x315a4c53u
#define ZONE_TRANSITIONS 16
#define ZONE_TEXT_MAX 512
#define RECORD_BYTES 121
#define ZONE_RECORDS 6
#define STAGE_TYPES 4
#define STAGE_ROWS 50

typedef struct { int32_t start, end; } record_t;
typedef struct {
    uint32_t magic, enabled, count;
    record_t records[HISTORY_MAX];
} history_t;
typedef struct { int32_t minute, offset; } transition_t;
typedef struct {
    uint32_t magic, count;
    int32_t from, until, initial;
    transition_t changes[ZONE_TRANSITIONS];
} zone_t;

enum { WAITING, AVAILABLE, EMPTY, DENIED, UNSUPPORTED, BAD_DATA, FAILED };
enum { PAGE_HOME, PAGE_HISTORY, PAGE_STAGES };
enum { RECORD_UNCHANGED, RECORD_UPDATED, RECORD_ADDED };
static history_t history;
static record_t latest;
static int status = WAITING, storage_ok, dirty, save_failed, page;
static uint64_t stage_seconds[STAGE_TYPES], stage_total;
static uint8_t stage_kinds[STAGE_TYPES];
static int stage_count, stage_data_ok, stage_error_logged, notification_pending;
static int32_t notification_start;
static double next_poll;
static zone_t zone;
static int zone_ok, zone_save_failed, zone_waiting, zone_length, zone_total;
static uint8_t zone_id, zone_have, zone_sizes[ZONE_RECORDS];
static char zone_text[ZONE_TEXT_MAX];
static double zone_next, zone_delay;
static void show_home(void);
static void update_history_list(int top);
static void update_stage_list(int top);
static int duration(char *out, record_t r);

static int valid(record_t r) { return r.start > 0 && r.end > r.start; }

static int valid_zone(const zone_t *z)
{
    if (z->magic != ZONE_MAGIC || z->count > ZONE_TRANSITIONS || z->from <= 0 ||
        z->until <= z->from || z->initial < -840 || z->initial > 840) return 0;
    int32_t last = z->from;
    for (uint32_t i = 0; i < z->count; i++) {
        transition_t t = z->changes[i];
        if (t.minute <= last || t.minute >= z->until || t.offset < -840 || t.offset > 840) return 0;
        last = t.minute;
    }
    return 1;
}

static void load_zone(void)
{
    zone_t loaded;
    int n = fig_store_get(FIG_S("timezone"), &loaded, sizeof loaded);
    zone_ok = n == (int)sizeof loaded && valid_zone(&loaded);
    if (zone_ok) zone = loaded;
    else if (n != FIG_ERR_NOT_FOUND) fig_log(FIG_S("Sleep: time zone could not be read"));
}

static int parse_int(const char **at, const char *end, int32_t *out)
{
    const char *p = *at;
    int negative = p < end && *p == '-';
    if (negative) p++;
    if (p == end || *p < '0' || *p > '9') return 0;
    int64_t value = 0;
    do {
        value = value * 10 + (*p++ - '0');
        if (value > INT32_MAX) return 0;
    } while (p < end && *p >= '0' && *p <= '9');
    if (p < end && *p++ != ' ') return 0;
    *out = (int32_t)(negative ? -value : value);
    *at = p;
    return 1;
}

static int parse_zone(const char *text, int len, zone_t *out)
{
    if (len < 4 || memcmp(text, "v1 ", 3)) return 0;
    const char *p = text + 3, *end = text + len;
    zone_t z = { .magic = ZONE_MAGIC };
    if (!parse_int(&p, end, &z.from) || !parse_int(&p, end, &z.until) ||
        !parse_int(&p, end, &z.initial)) return 0;
    while (p < end) {
        if (z.count == ZONE_TRANSITIONS || !parse_int(&p, end, &z.changes[z.count].minute) ||
            !parse_int(&p, end, &z.changes[z.count].offset)) return 0;
        z.count++;
    }
    if (!valid_zone(&z)) return 0;
    *out = z;
    return 1;
}

static void save_zone(const zone_t *z)
{
    if (!zone_ok || memcmp(&zone, z, sizeof zone) || zone_save_failed) {
        if (fig_store_put(FIG_S("timezone"), z, sizeof *z) != FIG_OK) {
            if (!zone_save_failed) fig_log(FIG_S("Sleep: time zone could not be saved"));
            zone_save_failed = 1;
        } else zone_save_failed = 0;
    }
    zone = *z;
    zone_ok = 1;
}

static void request_zone(void)
{
    uint8_t next_id = zone_id + 1;
    if (!next_id) next_id = 1;
    const uint8_t msg[] = { 'R', '1', 'Q', next_id, 0x60, 't', 'z' };
    double now = fig_now();
    int result = fig_phone_send(msg, sizeof msg);
    if (result == FIG_ERR_BUSY) { zone_next = now + 0.5; return; }
    zone_next = now + zone_delay;
    if (zone_delay < 300) zone_delay = zone_delay > 150 ? 300 : zone_delay * 2;
    zone_waiting = result == FIG_OK;
    if (!zone_waiting) return;
    zone_id = next_id;
    zone_total = zone_have = 0;
    zone_length = -1;
    memset(zone_sizes, 0, sizeof zone_sizes);
}

static void take_zone(const uint8_t *m, int n)
{
    if (n == 3 && !memcmp(m, "R1C", 3)) {
        zone_waiting = 0;
        zone_delay = 3;
        zone_next = fig_now();
        return;
    }
    if (!zone_waiting || n < 7 || memcmp(m, "R1A", 3) || m[3] != zone_id) return;
    if (m[4] || !m[6]) { zone_waiting = 0; return; }
    int index = m[5], total = m[6], size = n - 7;
    if (total < 2 || total > ZONE_RECORDS || index >= total || size > RECORD_BYTES ||
        (zone_total && zone_total != total)) { zone_waiting = 0; return; }
    zone_total = total;
    if (index == 0) {
        if (size != 2) { zone_waiting = 0; return; }
        zone_length = m[7] | m[8] << 8;
        if (zone_length < 1 || zone_length > ZONE_TEXT_MAX ||
            total != 1 + (zone_length + RECORD_BYTES - 1) / RECORD_BYTES) { zone_waiting = 0; return; }
    } else {
        int at = (index - 1) * RECORD_BYTES;
        if (at + size > ZONE_TEXT_MAX) { zone_waiting = 0; return; }
        memcpy(zone_text + at, m + 7, (size_t)size);
        zone_sizes[index] = (uint8_t)size;
    }
    zone_have |= (uint8_t)(1u << index);
    if (zone_have != (1u << total) - 1) return;
    zone_waiting = 0;
    for (int i = 1; i < total; i++) {
        int remaining = zone_length - (i - 1) * RECORD_BYTES;
        int expected = remaining > RECORD_BYTES ? RECORD_BYTES : remaining;
        if (zone_sizes[i] != expected) return;
    }
    zone_t parsed;
    if (!parse_zone(zone_text, zone_length, &parsed)) {
        fig_log(FIG_S("Sleep: invalid time zone"));
        return;
    }
    save_zone(&parsed);
    zone_delay = 3;
    zone_next = fig_now() + POLL_SECONDS;
}

static void update_edge(void)
{
    if (page == PAGE_HISTORY) fig_edge_button(FIG_S("Stages"), FIG_I_TIMELAPSE);
    else if (page == PAGE_STAGES) fig_edge_button(FIG_S("History"), FIG_I_LIST);
    else if (status == DENIED || status == UNSUPPORTED) fig_edge_button(FIG_S(""), FIG_I_NONE);
    else fig_edge_button(FIG_S("History"), FIG_I_LIST);
}

static void schedule(void)
{
    next_poll = fig_now() + POLL_SECONDS;
    fig_wake_at(history.enabled ? next_poll : -1);
}

static void load_history(void)
{
    history_t loaded;
    int n = fig_store_get(FIG_S("history"), &loaded, sizeof loaded);
    memset(&history, 0, sizeof history);
    history.magic = MAGIC;
    storage_ok = 1;
    if (n == FIG_ERR_NOT_FOUND) return;
    if (n != (int)sizeof loaded || loaded.magic != MAGIC || loaded.enabled > 1 || loaded.count > HISTORY_MAX) {
        storage_ok = 0;
    } else {
        for (uint32_t i = 0; i < loaded.count; i++) {
            if (!valid(loaded.records[i]) || (i && loaded.records[i - 1].end < loaded.records[i].end))
                storage_ok = 0;
        }
        if (storage_ok) history = loaded;
    }
    if (!storage_ok) fig_log(FIG_S("Sleep: history could not be read"));
}

static void save_history(void)
{
    if (!dirty || !storage_ok) return;
    int r = fig_store_put(FIG_S("history"), &history, sizeof history);
    if (r != FIG_OK) {
        if (!save_failed) fig_log(FIG_S("Sleep: history could not be saved"));
        save_failed = 1;
        return;
    }
    dirty = save_failed = 0;
}

static int parse_stages(const int *data)
{
    uint64_t totals[STAGE_TYPES] = { 0 };
    int count = data[3];
    if (count < 0 || count > STAGE_ROWS) return 0;
    for (int i = 0; i < count; i++) {
        int kind = data[4 + i * 2], seconds = data[5 + i * 2];
        if (kind < 0 || kind >= STAGE_TYPES || seconds < 0) return 0;
        totals[kind] += (uint32_t)seconds;
    }

    memcpy(stage_seconds, totals, sizeof totals);
    stage_total = 0;
    stage_count = 0;
    for (int kind = 0; kind < STAGE_TYPES; kind++) {
        stage_total += stage_seconds[kind];
        if (stage_seconds[kind]) stage_kinds[stage_count++] = (uint8_t)kind;
    }
    stage_data_ok = 1;
    stage_error_logged = 0;
    return 1;
}

static void clear_stages(void)
{
    memset(stage_seconds, 0, sizeof stage_seconds);
    stage_total = 0;
    stage_count = stage_data_ok = 0;
}

static int remember(record_t record)
{
    uint32_t at = history.count;
    for (uint32_t i = 0; i < history.count; i++) {
        if (history.records[i].start == record.start) { at = i; break; }
    }
    if (at < history.count && history.records[at].end == record.end) return RECORD_UNCHANGED;
    int result = at < history.count ? RECORD_UPDATED : RECORD_ADDED;
    if (at < history.count) {
        for (uint32_t i = at + 1; i < history.count; i++) history.records[i - 1] = history.records[i];
        history.count--;
    }
    at = 0;
    while (at < history.count && history.records[at].end > record.end) at++;
    if (at == HISTORY_MAX) return RECORD_UNCHANGED;
    if (history.count < HISTORY_MAX) history.count++;
    for (uint32_t i = history.count - 1; i > at; i--) history.records[i] = history.records[i - 1];
    history.records[at] = record;
    dirty = 1;
    return result;
}

static void notify_saved_record(void)
{
    if (!notification_pending || dirty || !storage_ok) return;
    for (uint32_t i = 0; i < history.count; i++) {
        if (history.records[i].start != notification_start) continue;
        char text[32];
        int n = duration(text, history.records[i]);
        fig_notify(FIG_S("Sleep recorded"), text, n);
        notification_pending = 0;
        return;
    }
    notification_pending = 0;
}

static void poll(void)
{
    int data[FIG_SLEEP_INTS] = { 0 };
    int history_changed = 0, previously_enabled = history.enabled;
    clear_stages();
    int r = fig_health_sleep(data, sizeof data);
    if (r == FIG_ERR_DENIED) status = DENIED;
    else if (r == FIG_ERR_UNSUPPORTED) status = UNSUPPORTED;
    else if (r != FIG_OK) {
        if (status != FAILED) fig_log(FIG_S("Sleep: health data unavailable"));
        status = FAILED;
    } else {
        if (!history.enabled) { history.enabled = 1; dirty = 1; }
        if (!data[0]) status = EMPTY;
        else {
            record_t record = { data[1], data[2] };
            if (!valid(record)) {
                if (status != BAD_DATA) fig_log(FIG_S("Sleep: invalid record"));
                status = BAD_DATA;
            } else {
                latest = record;
                status = AVAILABLE;
                if (!parse_stages(data)) {
                    if (!stage_error_logged) fig_log(FIG_S("Sleep: invalid stage data"));
                    stage_error_logged = 1;
                }
                if (storage_ok) {
                    int result = remember(record);
                    history_changed = result != RECORD_UNCHANGED;
                    if (previously_enabled && result == RECORD_ADDED) {
                        notification_pending = 1;
                        notification_start = record.start;
                    }
                }
            }
        }
        save_history();
        notify_saved_record();
    }
    if (page != PAGE_HOME && (status == DENIED || status == UNSUPPORTED)) show_home();
    else if (page == PAGE_HISTORY && history_changed) update_history_list(-1);
    else if (page == PAGE_STAGES) update_stage_list(-1);
    update_edge();
    schedule();
}

static int append(char *out, int n, const char *s)
{
    while (*s) out[n++] = *s++;
    out[n] = 0;
    return n;
}

static int number(char *out, int n, int v)
{
    char tmp[12];
    int len = fig_itoa(v, tmp);
    memcpy(out + n, tmp, (size_t)len);
    out[n + len] = 0;
    return n + len;
}

static int two(char *out, int n, int v)
{
    out[n++] = (char)('0' + v / 10);
    out[n++] = (char)('0' + v % 10);
    out[n] = 0;
    return n;
}

static int duration(char *out, record_t r)
{
    int mins = (r.end - r.start) / 60, n = 0;
    if (!mins) return append(out, 0, "<1 min");
    if (mins >= 60) n = append(out, number(out, n, mins / 60), " h");
    if (mins % 60) {
        if (n) n = append(out, n, " ");
        n = append(out, number(out, n, mins % 60), " min");
    }
    return n;
}

static int stage_duration(char *out, uint64_t seconds)
{
    if (!seconds) return append(out, 0, "0 min");
    if (seconds < 60) return append(out, 0, "<1 min");
    int hours = (int)(seconds / 3600), mins = (int)((seconds % 3600) / 60), n = 0;
    if (hours) n = append(out, number(out, n, hours), " h");
    if (mins || !hours) {
        if (n) n = append(out, n, " ");
        n = append(out, number(out, n, mins), " min");
    }
    return n;
}

static int local_time(int32_t timestamp, int64_t *out)
{
    int32_t minute = timestamp / 60;
    if (!zone_ok || minute < zone.from || minute >= zone.until) return 0;
    int offset = zone.initial;
    for (uint32_t i = 0; i < zone.count && minute >= zone.changes[i].minute; i++)
        offset = zone.changes[i].offset;
    *out = (int64_t)timestamp + offset * 60;
    return *out >= 0;
}

static int clock_local(char *out, int n, int64_t timestamp)
{
    int minutes = (int)((timestamp % 86400) / 60);
    return two(out, append(out, two(out, n, minutes / 60), ":"), minutes % 60);
}

static int interval(char *out, record_t r)
{
    int64_t start, end;
    if (!local_time(r.start, &start) || !local_time(r.end, &end)) return 0;
    int n = clock_local(out, 0, start);
    return clock_local(out, append(out, n, " - "), end);
}

static int local_date(char *out, int32_t timestamp)
{
    int64_t local;
    if (!local_time(timestamp, &local)) return 0;
    int z = (int)(local / 86400) + 719468;
    int era = z / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int year = (int)yoe + era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    unsigned day = doy - (153 * mp + 2) / 5 + 1;
    unsigned month = mp < 10 ? mp + 3 : mp - 9;
    year += month <= 2;
    int n = number(out, 0, year);
    n = two(out, append(out, n, "-"), (int)month);
    return two(out, append(out, n, "-"), (int)day);
}

static void clear_list(void) { fig_list(NULL, 0, -1); }

static void update_history_list(int top)
{
    int rows[HISTORY_MAX + 1];
    rows[0] = -120;
    for (uint32_t i = 0; i < history.count; i++) rows[i + 1] = -104;
    fig_list(rows, (int)((history.count + 1) * sizeof rows[0]), top);
}

static void update_stage_list(int top)
{
    int rows[STAGE_TYPES + 2], count = stage_data_ok ? stage_count : 0;
    rows[0] = -120;
    for (int i = 0; i < (count ? count : 1); i++) rows[i + 1] = -104;
    fig_list(rows, (count ? count + 1 : 2) * (int)sizeof rows[0], top);
}

static void show_history(void)
{
    page = PAGE_HISTORY;
    update_edge();
    update_history_list(0);
}

static void show_stages(void)
{
    page = PAGE_STAGES;
    update_edge();
    update_stage_list(0);
}

static void show_home(void)
{
    page = PAGE_HOME;
    clear_list();
    update_edge();
}

FIG_EXPORT(start) void start(void)
{
    load_history();
    load_zone();
    schedule();
}

FIG_EXPORT(enter) void enter(void)
{
    show_home();
    fig_swipe_content(1);
    poll();
    zone_delay = 3;
    zone_next = fig_now();
    zone_waiting = 0;
}

FIG_EXPORT(frame) void frame(float dt)
{
    (void)dt;
    if (history.enabled && fig_now() >= next_poll) poll();
}

FIG_EXPORT(step) void step(float dt)
{
    static double retry;
    (void)dt;
    uint8_t message[FIG_PHONE_MSG];
    for (int i = 0, n; i < 4 && (n = fig_phone_recv(message, sizeof message)) > 0; i++)
        take_zone(message, n);
    if (fig_now() >= zone_next) request_zone();
    if (status == DENIED && fig_now() >= retry) {
        retry = fig_now() + RETRY_SECONDS;
        poll();
    }
}

FIG_EXPORT(draw) void draw(void)
{
    if (page != PAGE_HOME) return;
    fig_text(FIG_T_TITLE_MEDIUM, FIG_S("Sleep"), 233, 70, FIG_ALIGN_MIDDLE, FIG_C_PRIMARY, 1);
    if (status != AVAILABLE) {
        const char *title = status == DENIED ? "Health access off" : status == UNSUPPORTED ? "Not available"
                          : status == BAD_DATA || status == FAILED ? "Can't read sleep" : "No sleep yet";
        const char *note = status == DENIED ? "Allow in Settings > Apps" : status == UNSUPPORTED ? "This watch has no records"
                         : status == BAD_DATA || status == FAILED ? "Trying again later"
                         : status == EMPTY ? "Sync watch in Nothing X" : "Wear your watch tonight";
        fig_fill_circle(233, 146, 36, FIG_C_SURFACE_CONTAINER_HIGH, 1);
        fig_icon(status == DENIED ? FIG_I_LOCK : FIG_I_TIMELAPSE, 233, 146, 52, FIG_C_PRIMARY, 1);
        fig_text(FIG_T_TITLE_SMALL, title, fig_strlen(title), 233, 211, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE, 1);
        fig_text(FIG_T_BODY_SMALL, note, fig_strlen(note), 233, 251, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE_VARIANT, 1);
        if (status == EMPTY || status == WAITING) {
            fig_text(FIG_T_BODY_SMALL, FIG_S("Sleep is detected automatically"), 233, 279, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE_VARIANT, 1);
        }
    } else {
        char text[48];
        int n = duration(text, latest);
        float width = fig_text_width(FIG_T_NUMERAL_EXTRA_SMALL, text, n);
        int type = width > 260 ? FIG_T_TITLE_LARGE : FIG_T_NUMERAL_EXTRA_SMALL;
        if (width <= 200) fig_icon(FIG_I_TIMELAPSE, 104, 135, 44, FIG_C_PRIMARY, 1);
        fig_text(type, text, n, width <= 200 ? 254 : 233, 135, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE, 1);
        fig_text(FIG_T_BODY_MEDIUM, FIG_S("Recorded interval"), 233, 190, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE_VARIANT, 1);
        fig_text(FIG_T_BODY_SMALL, FIG_S("Detected automatically"), 233, 214, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE_VARIANT, 1);
        n = interval(text, latest);
        if (n) {
            fig_text(FIG_T_BODY_SMALL, text, n, 233, 250, FIG_ALIGN_MIDDLE, FIG_C_PRIMARY, 1);
            n = append(text, 0, "End: ");
            n += local_date(text + n, latest.end);
            fig_text(FIG_T_BODY_SMALL, text, n, 233, 281, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE_VARIANT, 1);
        } else {
            fig_text(FIG_T_BODY_SMALL, FIG_S("Time zone unavailable"), 233, 250, FIG_ALIGN_MIDDLE, FIG_C_PRIMARY, 1);
            const char *help = "FMC only for local time";
            fig_text(FIG_T_BODY_SMALL, help, fig_strlen(help), 233, 281, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE_VARIANT, 1);
        }
    }
    if (!storage_ok || save_failed || zone_save_failed) {
        const char *note = !storage_ok ? "History unavailable" : save_failed ? "Could not save history" : "Time zone not saved";
        fig_text(FIG_T_BODY_SMALL, note, fig_strlen(note), 233, 320, FIG_ALIGN_MIDDLE, FIG_C_ERROR, 1);
    }
}

FIG_EXPORT(edge_tap) void edge_tap(void)
{
    if (page == PAGE_HOME && status != DENIED && status != UNSUPPORTED) {
        fig_sfx(FIG_SFX_CLICK);
        show_history();
    } else if (page == PAGE_HISTORY) {
        fig_sfx(FIG_SFX_CLICK);
        show_stages();
    } else if (page == PAGE_STAGES) {
        fig_sfx(FIG_SFX_CLICK);
        show_history();
    }
}

FIG_EXPORT(drag) int drag(int phase, int axis, float dx, float dy, float v)
{
    (void)dy; (void)v;
    if (page == PAGE_HOME || axis) return 0;
    if (phase == FIG_DRAG_END && dx > 80) {
        if (page == PAGE_STAGES) show_history();
        else show_home();
    }
    return 1;
}

FIG_EXPORT(list_row) void list_row(int i, float w, float h, float r, int down)
{
    (void)h; (void)r; (void)down;
    if (page == PAGE_STAGES) {
        if (i == 0) {
            fig_text(FIG_T_TITLE_MEDIUM, FIG_S("Sleep stages"), w / 2, 20, FIG_ALIGN_CENTER, FIG_C_ON_SURFACE, 1);
            const char *sub = stage_data_ok ? "Generic stage IDs" : "Stage data unavailable";
            if (stage_data_ok && !stage_count) sub = "No stage records";
            fig_text(FIG_T_BODY_SMALL, sub, fig_strlen(sub), w / 2, 64, FIG_ALIGN_CENTER, FIG_C_ON_SURFACE_VARIANT, 1);
            return;
        }
        if (i < 1) return;
        if (!stage_data_ok || !stage_count) {
            if (i == 1) fig_text(FIG_T_LABEL_MEDIUM, FIG_S("No stage data"), 0, 0, FIG_ALIGN_LEFT, FIG_C_ON_SURFACE_VARIANT, 1);
            return;
        }
        if (i > stage_count) return;
        int kind = stage_kinds[i - 1];
        char label[12], value[32];
        int n = append(label, 0, "Stage ");
        n = number(label, n, kind);
        fig_text(FIG_T_LABEL_MEDIUM, label, n, 0, 0, FIG_ALIGN_LEFT, FIG_C_ON_SURFACE, 1);
        n = stage_duration(value, stage_seconds[kind]);
        fig_text(FIG_T_LABEL_SMALL, value, n, w, 0, FIG_ALIGN_RIGHT, FIG_C_ON_SURFACE_VARIANT, 1);
        fig_fill_rrect(0, 82, w, 10, 5, FIG_C_TRACK, 1);
        fig_fill_rrect(0, 82, w * (float)stage_seconds[kind] / (float)stage_total, 10, 5, FIG_C_PRIMARY, 1);
        return;
    }
    if (page != PAGE_HISTORY) return;
    if (i == 0) {
        fig_text(FIG_T_TITLE_MEDIUM, FIG_S("History"), w / 2, 20, FIG_ALIGN_CENTER, FIG_C_ON_SURFACE, 1);
        const char *sub = !storage_ok ? "History unavailable" : history.count ? "10 h scale" : "No records yet";
        fig_text(FIG_T_BODY_SMALL, sub, fig_strlen(sub), w / 2, 64, FIG_ALIGN_CENTER, FIG_C_ON_SURFACE_VARIANT, 1);
        return;
    }
    if (i < 1 || (uint32_t)i > history.count) return;
    record_t record = history.records[i - 1];
    char b[32];
    int n = local_date(b, record.end);
    if (n) fig_text(FIG_T_LABEL_MEDIUM, b, n, 0, 0, FIG_ALIGN_LEFT, FIG_C_ON_SURFACE, 1);
    else fig_text(FIG_T_LABEL_SMALL, FIG_S("Time zone unavailable"), 0, 0, FIG_ALIGN_LEFT, FIG_C_ON_SURFACE, 1);
    n = duration(b, record);
    fig_text(FIG_T_LABEL_SMALL, b, n, 0, 40, FIG_ALIGN_LEFT, FIG_C_ON_SURFACE_VARIANT, 1);
    float proportion = (record.end - record.start) / 36000.0f;
    if (proportion > 1) proportion = 1;
    fig_fill_rrect(0, 82, w, 10, 5, FIG_C_TRACK, 1);
    fig_fill_rrect(0, 82, w * proportion, 10, 5, FIG_C_PRIMARY, 1);
}
