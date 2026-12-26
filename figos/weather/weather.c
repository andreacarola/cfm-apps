#include <string.h>
#include "figos_app.h"

FIG_APP("weather", "Weather", "9BC2E5", "sunny");
// Generated from icon.svg by figOS's tools/gen-app-icons.py.
FIG_ICON("weather.icon");

#define NONE (-999)
#define POLL_SECONDS 5

static int forecast[FIG_WEATHER_INTS];
static char city[33];
static int available, fahrenheit, setting_error;
static double next_poll;

static int temperature(int c)
{
    if (!fahrenheit) return c;
    int n = c * 9;
    return (n < 0 ? (n - 2) / 5 : (n + 2) / 5) + 32;
}

static int temp_text(char *out, int c)
{
    if (c == NONE || c < -100 || c > 100) {
        memcpy(out, "--", 2);
        return 2;
    }
    int n = fig_itoa(temperature(c), out);
    out[n++] = '\xC2';
    out[n++] = '\xB0';
    out[n++] = fahrenheit ? 'F' : 'C';
    return n;
}

static void bar(void)
{
    const char *name = city[0] ? city : "Weather";
    fig_top_bar(name, fig_strlen(name), FIG_I_NONE, 0);
}

static void poll_weather(void)
{
    int next[FIG_WEATHER_INTS];
    char name[sizeof city] = { 0 };
    int result = fig_weather_get(next, sizeof next);
    if (result != FIG_OK) {
        if (result != FIG_ERR_NOT_FOUND) fig_log(FIG_S("Weather: forecast unavailable"));
        if (available || city[0]) {
            available = 0;
            city[0] = 0;
            bar();
            fig_face_changed();
        }
        return;
    }

    int n = fig_weather_city(name, sizeof name - 1);
    if (n < 0) {
        fig_log(FIG_S("Weather: city unavailable"));
    } else {
        if (n >= (int)sizeof name) n = sizeof name - 1;
        name[n] = 0;
    }
    if (!available || memcmp(forecast, next, sizeof forecast) || strcmp(city, name)) {
        memcpy(forecast, next, sizeof forecast);
        memcpy(city, name, sizeof city);
        available = 1;
        bar();
        fig_face_changed();
    }
}

FIG_EXPORT(start) void start(void)
{
    char unit[4];
    int n = fig_setting_get(FIG_S("wx.unit"), unit, sizeof unit);
    fahrenheit = n > 0 && unit[0] == 'f';
    poll_weather();
    next_poll = fig_now() + POLL_SECONDS;
}

FIG_EXPORT(enter) void enter(void)
{
    poll_weather();
    next_poll = fig_now() + POLL_SECONDS;
    bar();
}

FIG_EXPORT(frame) void frame(float dt)
{
    (void)dt;
    if (fig_now() >= next_poll) {
        poll_weather();
        next_poll = fig_now() + POLL_SECONDS;
    }
}

FIG_EXPORT(draw) void draw(void)
{
    char b[32];
    if (!available) {
        fig_text(FIG_T_TITLE_MEDIUM, FIG_S("No weather data"), 233, 190, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE, 1);
        fig_text(FIG_T_BODY_MEDIUM, FIG_S("Open Nothing X on your phone"), 233, 238, FIG_ALIGN_MIDDLE,
                 FIG_C_ON_SURFACE_VARIANT, 1);
        return;
    }

    int n = temp_text(b, forecast[FIG_W_TEMP]);
    fig_text(FIG_T_NUMERAL_LARGE, b, n, 233, 150, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE, 1);
    fig_text(FIG_T_BODY_MEDIUM, FIG_S("From your phone"), 233, 220, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE_VARIANT, 1);
    fig_text(FIG_T_BODY_SMALL, FIG_S("Forecast age unknown"), 233, 250, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE_VARIANT, 1);

    n = 0;
    b[n++] = 'H'; b[n++] = ' ';
    n += temp_text(b + n, forecast[FIG_W_DAYS_AT + 1]);
    b[n++] = ' '; b[n++] = ' '; b[n++] = 'L'; b[n++] = ' ';
    n += temp_text(b + n, forecast[FIG_W_DAYS_AT]);
    fig_text(FIG_T_TITLE_SMALL, b, n, 233, 287, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE, 1);

    int first = forecast[FIG_W_FIRST_HOUR];
    if (first < 0 || first > 23) return;
    for (int i = 0; i < 3; i++) {
        int hour = (first + 3 * i) % 24;
        int x = 133 + 100 * i;
        n = fig_itoa(hour, b);
        b[n++] = ':'; b[n++] = '0'; b[n++] = '0';
        fig_text(FIG_T_BODY_SMALL, b, n, x, 330, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE_VARIANT, 1);
        n = temp_text(b, forecast[FIG_W_HOURS_AT + 6 * i]);
        int type = fig_text_width(FIG_T_LABEL_MEDIUM, b, n) > 92 ? FIG_T_LABEL_SMALL : FIG_T_LABEL_MEDIUM;
        fig_text(type, b, n, x, 370, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE, 1);
    }
}

FIG_EXPORT(face) void face(void)
{
    char b[16];
    int n = 0;
    if (available) {
        b[n++] = '?';
        n += temp_text(b + n, forecast[FIG_W_TEMP]);
    } else {
        b[n++] = '-'; b[n++] = '-';
    }
    fig_face_value(0, 0, 1, 0, FIG_I_NONE, b, n);
}

FIG_EXPORT(menu_count) int menu_count(int m) { return m == 0 ? 2 : 0; }

FIG_EXPORT(menu_item) int menu_item(int m, int i)
{
    if (m != 0) return FIG_ROW_INFO;
    if (i == 0) {
        fig_menu_row(FIG_S("Fahrenheit"), FIG_S(""), 0);
        return FIG_ROW_SWITCH | (fahrenheit ? FIG_ROW_ON : 0);
    }
    const char *s = setting_error ? "Could not save units" : "One city from Nothing X App";
    fig_menu_row(FIG_S("Weather"), s, fig_strlen(s), FIG_I_INFO);
    return FIG_ROW_INFO;
}

FIG_EXPORT(menu_pick) void menu_pick(int m, int i)
{
    if (m != 0 || i != 0) return;
    int next = !fahrenheit;
    const char *unit = next ? "f" : "c";
    if (fig_setting_set(FIG_S("wx.unit"), unit, 1) != 1) {
        setting_error = 1;
        fig_log(FIG_S("Weather: could not save units"));
        return;
    }
    setting_error = 0;
    fahrenheit = next;
    fig_face_changed();
}
