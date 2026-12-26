#define FIG_APP_NATIVE
#include "weather.c"
#include <assert.h>
#include <stdio.h>

static int input[FIG_WEATHER_INTS], result = FIG_ERR_NOT_FOUND;
static int saves = 1, changes, logs, reads;
static double now;
static char stored = 'f';
static char face_text[16];
static char drawn[12][64];
static int drawn_type[12];
static int ndrawn;

double fig_now(void) { return now; }
int fig_weather_get(int *out, int bytes)
{
    reads++;
    assert(bytes == (int)sizeof input);
    if (result == FIG_OK) memcpy(out, input, sizeof input);
    return result;
}
int fig_weather_city(char *out, int cap)
{
    const char *name = "Rome";
    assert(cap >= 4);
    memcpy(out, name, 4);
    return 4;
}
int fig_setting_get(const char *key, int kn, char *out, int cap)
{
    assert(kn == 7 && !memcmp(key, "wx.unit", 7) && cap >= 1);
    out[0] = stored;
    return 1;
}
int fig_setting_set(const char *key, int kn, const char *value, int n)
{
    assert(kn == 7 && !memcmp(key, "wx.unit", 7) && n == 1);
    if (saves) stored = value[0];
    return saves;
}
void fig_top_bar(const char *label, int n, int icon, int time)
{
    (void)label; (void)n; (void)icon; (void)time;
}
void fig_face_changed(void) { changes++; }
void fig_log(const char *text, int n) { (void)text; (void)n; logs++; }
void fig_face_value(float v, float lo, float hi, double to, int icon, const char *text, int n)
{
    (void)v; (void)lo; (void)hi; (void)to; (void)icon;
    assert(n < (int)sizeof face_text);
    memcpy(face_text, text, n);
    face_text[n] = 0;
}
void fig_menu_row(const char *label, int n, const char *sub, int sn, int icon)
{
    (void)label; (void)n; (void)sub; (void)sn; (void)icon;
}
float fig_text(int type, const char *s, int n, float x, float y, int align, int color, float alpha)
{
    (void)x; (void)y; (void)align; (void)color; (void)alpha;
    assert(ndrawn < 12 && n < 64);
    drawn_type[ndrawn] = type;
    memcpy(drawn[ndrawn], s, n);
    drawn[ndrawn++][n] = 0;
    return 0;
}
float fig_text_width(int type, const char *s, int n)
{
    (void)type; (void)s;
    return n >= 7 ? 110 : 60;
}

int main(void)
{
    start();
    assert(fahrenheit && !available && reads == 1);
    face();
    assert(!strcmp(face_text, "--"));

    input[FIG_W_TEMP] = -1;
    input[FIG_W_DAYS_AT] = -5;
    input[FIG_W_DAYS_AT + 1] = 10;
    input[FIG_W_FIRST_HOUR] = 23;
    input[FIG_W_HOURS_AT] = 1;
    input[FIG_W_HOURS_AT + 6] = NONE;
    input[FIG_W_HOURS_AT + 12] = 3;
    result = FIG_OK;
    now = 4;
    frame(0);
    assert(!available && reads == 1);
    now = 5;
    frame(0);
    assert(available && !strcmp(city, "Rome") && changes == 1);
    face();
    assert(!strcmp(face_text, "?30\xC2\xB0" "F"));
    draw();
    assert(!strcmp(drawn[0], "30\xC2\xB0" "F"));
    assert(!strcmp(drawn[3], "H 50\xC2\xB0" "F  L 23\xC2\xB0" "F"));
    assert(!strcmp(drawn[4], "23:00"));
    assert(!strcmp(drawn[5], "34\xC2\xB0" "F"));
    assert(!strcmp(drawn[6], "2:00") && !strcmp(drawn[7], "--"));
    assert(!strcmp(drawn[8], "5:00"));

    forecast[FIG_W_TEMP] = -100;
    forecast[FIG_W_HOURS_AT] = -100;
    ndrawn = 0;
    face();
    assert(!strcmp(face_text, "?-148\xC2\xB0" "F"));
    draw();
    assert(!strcmp(drawn[5], "-148\xC2\xB0" "F") && drawn_type[5] == FIG_T_LABEL_SMALL);
    forecast[FIG_W_TEMP] = -1;
    forecast[FIG_W_HOURS_AT] = 1;

    saves = 0;
    menu_pick(0, 0);
    assert(fahrenheit && setting_error && stored == 'f' && logs == 1);
    saves = 1;
    menu_pick(0, 0);
    assert(!fahrenheit && !setting_error && stored == 'c' && changes == 2);
    face();
    assert(!strcmp(face_text, "?-1\xC2\xB0" "C"));
    ndrawn = 0;
    draw();
    assert(!strcmp(drawn[0], "-1\xC2\xB0" "C"));
    assert(!strcmp(drawn[3], "H 10\xC2\xB0" "C  L -5\xC2\xB0" "C"));

    now = 10;
    frame(0);
    assert(changes == 2);
    result = FIG_ERR_NOT_FOUND;
    now = 15;
    frame(0);
    assert(!available && !city[0] && changes == 3);
    face();
    assert(!strcmp(face_text, "--"));
    puts("weather: ok");
    return 0;
}
