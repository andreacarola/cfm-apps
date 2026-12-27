#define FIG_APP_NATIVE
#include "sleep.c"
#include <assert.h>
#include <stdio.h>

static history_t saved;
static int have_saved, reads, writes, fail_save, result = FIG_ERR_DENIED;
static zone_t saved_zone;
static int have_zone, zone_writes, fail_zone_save;
static int input[FIG_SLEEP_INTS];
static double now, wake;
static int list_count;
static uint8_t sent[FIG_PHONE_MSG];
static int sent_len;
static int phone_result = FIG_OK;
static int notification_count;
static int saw_nothing_x;
static char notification_title[32], notification_text[48];

double fig_now(void) { return now; }
void fig_wake_at(double t) { wake = t; }
void fig_log(const char *s, int n) { (void)s; (void)n; }
int fig_health_sleep(int *out, int bytes)
{
    assert(bytes == (int)sizeof input);
    reads++;
    memcpy(out, input, sizeof input);
    return result;
}
int fig_store_get(const char *k, int kn, void *out, int cap)
{
    if (kn == 8 && !memcmp(k, "timezone", 8)) {
        assert(cap == (int)sizeof saved_zone);
        if (!have_zone) return FIG_ERR_NOT_FOUND;
        memcpy(out, &saved_zone, sizeof saved_zone);
        return sizeof saved_zone;
    }
    assert(kn == 7 && !memcmp(k, "history", 7) && cap == (int)sizeof saved);
    if (!have_saved) return FIG_ERR_NOT_FOUND;
    memcpy(out, &saved, sizeof saved);
    return sizeof saved;
}
int fig_store_put(const char *k, int kn, const void *in, int size)
{
    if (kn == 8 && !memcmp(k, "timezone", 8)) {
        assert(size == (int)sizeof saved_zone);
        zone_writes++;
        if (fail_zone_save) return FIG_ERR_IO;
        memcpy(&saved_zone, in, sizeof saved_zone);
        have_zone = 1;
        return FIG_OK;
    }
    assert(kn == 7 && !memcmp(k, "history", 7) && size == (int)sizeof saved);
    writes++;
    if (fail_save) return FIG_ERR_IO;
    memcpy(&saved, in, sizeof saved);
    have_saved = 1;
    return FIG_OK;
}
void fig_list(const int *rows, int bytes, int top)
{
    (void)rows; (void)top;
    list_count = bytes / (int)sizeof(int);
}
void fig_swipe_content(int on) { (void)on; }
int fig_phone_send(const void *m, int n) { assert(n <= FIG_PHONE_MSG); memcpy(sent, m, n); sent_len = n; return phone_result; }
int fig_phone_recv(void *m, int cap) { (void)m; (void)cap; return 0; }
void fig_notify(const char *title, int tn, const char *text, int n)
{
    assert(tn < (int)sizeof notification_title && n < (int)sizeof notification_text);
    memcpy(notification_title, title, (size_t)tn);
    notification_title[tn] = 0;
    memcpy(notification_text, text, (size_t)n);
    notification_text[n] = 0;
    notification_count++;
}
void fig_edge_button(const char *s, int n, int icon) { (void)s; (void)n; (void)icon; }
void fig_sfx(int kind) { (void)kind; }
void fig_fill_circle(float x, float y, float r, int c, float a)
{ (void)x; (void)y; (void)r; (void)c; (void)a; }
void fig_fill_rrect(float x, float y, float w, float h, float r, int c, float a)
{ (void)x; (void)y; (void)w; (void)h; (void)r; (void)c; (void)a; }
void fig_icon(int icon, float x, float y, float size, int color, float a)
{ (void)icon; (void)x; (void)y; (void)size; (void)color; (void)a; }
float fig_text(int type, const char *s, int n, float x, float y, int align, int color, float alpha)
{
    (void)type; (void)x; (void)y; (void)align; (void)color; (void)alpha;
    if (n == 23 && !memcmp(s, "Sync watch in Nothing X", 23)) saw_nothing_x = 1;
    return 0;
}
float fig_text_width(int type, const char *s, int n)
{ (void)type; (void)s; (void)n; return 100; }

static void set_record(int start_time, int end_time)
{
    input[0] = 1;
    input[1] = start_time;
    input[2] = end_time;
    input[3] = 0;
    memset(input + 4, 0, sizeof input - 4 * sizeof input[0]);
}

static void set_stages(const int *stages, int count)
{
    input[3] = count;
    memcpy(input + 4, stages, (size_t)count * 2 * sizeof input[0]);
}

static void answer_zone(const char *text)
{
    int n = (int)strlen(text);
    int total = 1 + (n + RECORD_BYTES - 1) / RECORD_BYTES;
    assert(n > 0 && n <= ZONE_TEXT_MAX && total <= ZONE_RECORDS);
    uint8_t head[] = { 'R', '1', 'A', zone_id, 0, 0, (uint8_t)total, (uint8_t)n, (uint8_t)(n >> 8) };
    for (int i = total - 1; i > 0; i--) {
        int at = (i - 1) * RECORD_BYTES;
        int size = n - at < RECORD_BYTES ? n - at : RECORD_BYTES;
        uint8_t body[FIG_PHONE_MSG] = { 'R', '1', 'A', zone_id, 0, (uint8_t)i, (uint8_t)total };
        memcpy(body + 7, text + at, (size_t)size);
        take_zone(body, size + 7);
    }
    take_zone(head, sizeof head);
}

int main(void)
{
    start();
    assert(!reads && wake == -1);
    now = 4000;
    frame(0);
    assert(!reads);
    enter();
    assert(status == DENIED && !history.enabled && !writes);
    phone_result = FIG_ERR_OFFLINE;
    step(0);
    assert(!zone_ok);
    phone_result = FIG_OK;

    result = FIG_OK;
    set_record(1735686000, 1735714800);
    const int first_stages[] = { 0, 5700, 1, 7200, 1, 8100, 2, 6600 };
    set_stages(first_stages, 4);
    now += 5;
    step(0);
    assert(status == AVAILABLE && history.count == 1 && history.enabled && writes == 1);
    assert(stage_data_ok && stage_count == 3 && stage_total == 27600);
    assert(stage_seconds[0] == 5700 && stage_seconds[1] == 15300 && stage_seconds[2] == 6600);
    assert(!notification_count);
    assert(wake == now + POLL_SECONDS);
    char text[48];
    duration(text, latest); assert(!strcmp(text, "8 h"));
    stage_duration(text, stage_seconds[0]); assert(!strcmp(text, "1 h 35 min"));
    assert(!interval(text, latest) && !local_date(text, latest.end));
    request_zone();
    assert(sent_len == 7 && !memcmp(sent, "R1Q", 3) && sent[4] == 0x60 && !memcmp(sent + 5, "tz", 2));
    const char *rules = "v1 28401120 30504960 60 29054940 120 29357340 60 29579100 120 29881500 60";
    answer_zone(rules);
    assert(zone_ok && have_zone && zone_writes == 1);
    interval(text, latest); assert(!strcmp(text, "00:00 - 08:00"));
    local_date(text, latest.end); assert(!strcmp(text, "2025-01-01"));
    record_t dst = { 1743294600, 1743298200 };
    interval(text, dst); assert(!strcmp(text, "01:30 - 03:30"));
    duration(text, dst); assert(!strcmp(text, "1 h"));
    record_t autumn = { 1761438600, 1761442200 };
    interval(text, autumn); assert(!strcmp(text, "02:30 - 02:30"));
    duration(text, autumn); assert(!strcmp(text, "1 h"));
    assert(!local_date(text, 1704067140));
    assert(!local_date(text, 1830297600));
    zone_t checked;
    const char *bad_offset = "v1 10 20 900", *bad_order = "v1 10 20 0 19 60 18 0";
    assert(!parse_zone(bad_offset, (int)strlen(bad_offset), &checked));
    assert(!parse_zone(bad_order, (int)strlen(bad_order), &checked));
    char long_rules[ZONE_TEXT_MAX];
    int length = snprintf(long_rules, sizeof long_rules, "v1 28401120 30504960 60");
    for (int i = 0; i < ZONE_TRANSITIONS; i++)
        length += snprintf(long_rules + length, sizeof long_rules - (size_t)length, " %d %d", 29000000 + i * 10, i & 1 ? 60 : 120);
    assert(length > RECORD_BYTES && length < ZONE_TEXT_MAX);
    request_zone();
    uint8_t stale[] = { 'R', '1', 'A', (uint8_t)(zone_id - 1), 0, 0, 0 };
    take_zone(stale, sizeof stale);
    assert(zone_waiting);
    answer_zone(long_rules);
    assert(zone.count == ZONE_TRANSITIONS);
    request_zone();
    answer_zone(rules);
    int saved_writes = zone_writes;
    request_zone();
    answer_zone(rules);
    assert(zone_writes == saved_writes);
    fail_zone_save = 1;
    request_zone();
    answer_zone("v1 28401120 30504960 -300");
    assert(zone_save_failed);
    fail_zone_save = 0;
    request_zone();
    answer_zone("v1 28401120 30504960 -300");
    assert(!zone_save_failed && saved_zone.initial == -300);
    interval(text, latest); assert(!strcmp(text, "18:00 - 02:00"));
    local_date(text, latest.start); assert(!strcmp(text, "2024-12-31"));
    request_zone();
    answer_zone(rules);
    now += POLL_SECONDS;
    frame(0);
    assert(history.count == 1 && writes == 1);

    show_history();
    assert(page && list_count == 2);
    edge_tap();
    assert(page == PAGE_STAGES && list_count == 4);
    list_row(1, 414, 104, 52, 0);
    list_row(2, 414, 104, 52, 0);
    list_row(3, 414, 104, 52, 0);
    stage_duration(text, stage_seconds[2]); assert(!strcmp(text, "1 h 50 min"));
    show_history();
    set_record(1735772400, 1735801200);
    fail_save = 1;
    now += POLL_SECONDS;
    frame(0);
    assert(history.count == 2 && list_count == 3 && dirty && save_failed && saved.count == 1);
    assert(!notification_count);
    fail_save = 0;
    now += POLL_SECONDS;
    frame(0);
    assert(!dirty && !save_failed && saved.count == 2);
    assert(notification_count == 1 && !strcmp(notification_title, "Sleep recorded"));
    assert(!strcmp(notification_text, "8 h"));
    assert(drag(FIG_DRAG_BEGIN, 0, 0, 0, 0));
    assert(drag(FIG_DRAG_END, 0, 120, 0, 0));
    assert(!page && list_count == 0);

    start();
    assert(history.count == 2 && history.enabled && history.records[0].start == 1735772400);
    assert(zone_ok && zone.initial == 60);
    set_record(1735772400, 1735804800);
    poll();
    assert(history.count == 2 && history.records[0].end == 1735804800);
    assert(notification_count == 1);
    input[0] = 0;
    poll();
    assert(status == EMPTY && history.count == 2);
    saw_nothing_x = 0;
    draw();
    assert(saw_nothing_x);
    result = FIG_ERR_DENIED;
    show_history();
    poll();
    assert(status == DENIED && !page);
    result = FIG_OK;
    set_record(100, 99);
    poll();
    assert(status == BAD_DATA && history.count == 2);
    set_record(1735772400, 1735804800);
    input[3] = STAGE_ROWS + 1;
    poll();
    assert(status == AVAILABLE && !stage_data_ok);
    int malformed[FIG_SLEEP_INTS] = { [3] = 1, [4] = STAGE_TYPES, [5] = 60 };
    assert(!parse_stages(malformed));
    malformed[4] = 0;
    malformed[5] = -1;
    assert(!parse_stages(malformed));

    memset(&history, 0, sizeof history);
    history.magic = MAGIC;
    for (int i = 0; i < HISTORY_MAX + 2; i++) remember((record_t){1000 + i * 100, 1050 + i * 100});
    assert(history.count == HISTORY_MAX);
    assert(history.records[0].start == 4300 && history.records[HISTORY_MAX - 1].start == 1200);
    remember((record_t){100, 200});
    assert(history.count == HISTORY_MAX && history.records[HISTORY_MAX - 1].start == 1200);

    saved.magic = 0;
    start();
    assert(!storage_ok && !history.enabled && wake == -1);
    set_record(1735686000, 1735714800);
    int before = writes;
    enter();
    assert(status == AVAILABLE && !storage_ok && writes == before);
    puts("sleep: ok");
    return 0;
}
