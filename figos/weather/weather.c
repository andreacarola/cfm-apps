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

typedef enum {
    WX_UNKNOWN, WX_SUN, WX_CLOUD, WX_OVERCAST, WX_RAIN, WX_SNOW, WX_FOG, WX_STORM,
    WX_SLEET, WX_HOT, WX_COLD, WX_WIND, WX_HAZE_NIGHT, WX_NIGHT, WX_PARTLY_NIGHT,
    WX_HAZE, WX_PARTLY
} weather_icon;

/* Community-deduced CMF codes, not a Nothing X specification:
   https://codeberg.org/Freeyourgadget/Gadgetbridge/src/commit/842c9e88910ede9e46c2b236ec0416f11762a873/app/src/main/java/nodomain/freeyourgadget/gadgetbridge/model/weather/WeatherMapper.kt#L258
   Its comment calls 5 snow, but the current sender uses 11 for snow and freezing rain.
   Treat both as snow/ice pending device verification; unlisted codes remain unknown. */
static weather_icon condition(int code, const char **word)
{
    switch (code) {
    case 1:  *word = "Clear"; return WX_SUN;
    case 2:  *word = "Cloudy"; return WX_CLOUD;
    case 3:  *word = "Overcast"; return WX_OVERCAST;
    case 4:  *word = "Showers"; return WX_RAIN;
    case 5:
    case 11: *word = "Snow / ice"; return WX_SNOW;
    case 6:  *word = "Fog"; return WX_FOG;
    case 9:  *word = "Thunderstorm"; return WX_STORM;
    case 14: *word = "Sleet"; return WX_SLEET;
    case 19: *word = "Extreme heat"; return WX_HOT;
    case 20: *word = "Extreme cold"; return WX_COLD;
    case 21: *word = "Strong wind"; return WX_WIND;
    case 22: *word = "Haze"; return WX_HAZE_NIGHT;
    case 23: *word = "Clear"; return WX_NIGHT;
    case 24: *word = "Partly cloudy"; return WX_PARTLY_NIGHT;
    case 25: *word = "Haze"; return WX_HAZE;
    case 26: *word = "Partly cloudy"; return WX_PARTLY;
    default: *word = "Condition unknown"; return WX_UNKNOWN;
    }
}

static void wx_line(float x, float y, float s, float x0, float y0, float x1, float y1, int color)
{
    fig_line(x + x0 * s, y + y0 * s, x + x1 * s, y + y1 * s, 1.7f * s, color, 1);
}

static void wx_moon(float x, float y, float s, int color)
{
    fig_arc(x, y, 5 * s, 1.7f * s, 40, 310, color, 1);
    fig_arc(x + 3 * s, y - 3 * s, 4 * s, 1.7f * s, 95, 200, color, 1);
}

static void wx_cloud(float x, float y, float s, int color)
{
    /* Mask the sun/moon behind the cloud, then draw its outline in figOS's icon style. */
    fig_fill_circle(x - 5 * s, y + 2 * s, 4.5f * s, FIG_C_BACKGROUND, 1);
    fig_fill_circle(x, y - 1 * s, 6 * s, FIG_C_BACKGROUND, 1);
    fig_fill_circle(x + 6 * s, y + 2 * s, 4.5f * s, FIG_C_BACKGROUND, 1);
    fig_fill_rrect(x - 9 * s, y + 1 * s, 19 * s, 6 * s, 2 * s, FIG_C_BACKGROUND, 1);
    fig_arc(x - 5 * s, y + 2 * s, 4 * s, 1.7f * s, 90, 245, color, 1);
    fig_arc(x, y - 1 * s, 5.5f * s, 1.7f * s, 195, 335, color, 1);
    fig_arc(x + 6 * s, y + 2 * s, 4 * s, 1.7f * s, 260, 450, color, 1);
    wx_line(x, y, s, -5, 6, 6, 6, color);
}

static void weather_draw_icon(weather_icon icon, float x, float y, float size, int color)
{
    float s = size / 24;
    if (icon == WX_UNKNOWN) return;
    if (icon == WX_SUN) {
        fig_icon(FIG_I_SUNNY, x, y, size, color, 1);
        return;
    }
    if (icon == WX_NIGHT || icon == WX_PARTLY_NIGHT || icon == WX_HAZE_NIGHT)
        wx_moon(x + (icon == WX_NIGHT ? 0 : 4 * s), y - (icon == WX_NIGHT ? 0 : 4 * s), s, color);
    if (icon == WX_PARTLY || icon == WX_HAZE)
        fig_icon(FIG_I_SUNNY, x + 4 * s, y - 4 * s, size * 0.65f, color, 1);
    if (icon == WX_CLOUD || icon == WX_OVERCAST || icon == WX_PARTLY || icon == WX_PARTLY_NIGHT ||
        icon == WX_RAIN || icon == WX_SNOW || icon == WX_SLEET || icon == WX_STORM) {
        if (icon == WX_OVERCAST) wx_cloud(x + 3 * s, y - 4 * s, 0.75f * s, color);
        wx_cloud(x - (icon == WX_OVERCAST ? 2 * s : 0), y, s, color);
    }
    if (icon == WX_RAIN || icon == WX_SLEET) {
        for (int i = -1; i <= 1; i++)
            wx_line(x, y, s, i * 5 + 1, 8, i * 5, 11, color);
    }
    if (icon == WX_SNOW || icon == WX_SLEET || icon == WX_COLD) {
        float cy = icon == WX_COLD ? 0 : 9;
        wx_line(x, y, s, -5, cy, 5, cy, color);
        wx_line(x, y, s, -3, cy - 4, 3, cy + 4, color);
        wx_line(x, y, s, 3, cy - 4, -3, cy + 4, color);
    }
    if (icon == WX_STORM) {
        wx_line(x, y, s, 1, 6, -2, 10, color);
        wx_line(x, y, s, -2, 10, 1, 10, color);
        wx_line(x, y, s, 1, 10, -1, 13, color);
    }
    if (icon == WX_FOG || icon == WX_HAZE || icon == WX_HAZE_NIGHT || icon == WX_WIND) {
        float dy = icon == WX_FOG || icon == WX_WIND ? -4 : 5;
        wx_line(x, y, s, -9, dy, 8, dy, color);
        wx_line(x, y, s, -7, dy + 4, 10, dy + 4, color);
        wx_line(x, y, s, -9, dy + 8, 5, dy + 8, color);
    }
    if (icon == WX_HOT) {
        fig_icon(FIG_I_SUNNY, x, y, size, color, 1);
    }
}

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

    const char *word;
    weather_icon icon = condition(forecast[FIG_W_CODE], &word);
    int n = temp_text(b, forecast[FIG_W_TEMP]);
    int type = FIG_T_NUMERAL_LARGE;
    float width = fig_text_width(type, b, n);
    if (width > 270) {
        type = FIG_T_NUMERAL_MEDIUM;
        width = fig_text_width(type, b, n);
    }
    float icon_size = icon == WX_UNKNOWN ? 0 : 72;
    float left = 233 - (icon_size + (icon_size ? 8 : 0) + width) / 2;
    if (icon_size) weather_draw_icon(icon, left + icon_size / 2, 150, icon_size, FIG_C_PRIMARY);
    fig_text(type, b, n, left + icon_size + (icon_size ? 8 : 0) + width / 2, 150,
             FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE, 1);
    fig_text(FIG_T_TITLE_SMALL, word, fig_strlen(word), 233, 222, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE, 1);

    n = 0;
    b[n++] = 'H'; b[n++] = ' ';
    n += temp_text(b + n, forecast[FIG_W_DAYS_AT + 1]);
    b[n++] = ' '; b[n++] = ' '; b[n++] = 'L'; b[n++] = ' ';
    n += temp_text(b + n, forecast[FIG_W_DAYS_AT]);
    fig_text(FIG_T_BODY_MEDIUM, b, n, 233, 258, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE_VARIANT, 1);
    fig_line(103, 287, 363, 287, 1, FIG_C_OUTLINE_VARIANT, 1);
    fig_text(FIG_T_BODY_SMALL, FIG_S("Age unknown"), 233, 415, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE_VARIANT, 1);

    int first = forecast[FIG_W_FIRST_HOUR];
    if (first < 0 || first > 23) return;
    for (int i = 0; i < 3; i++) {
        int hour = (first + 3 * i) % 24;
        int x = 133 + 100 * i;
        n = fig_itoa(hour, b);
        b[n++] = ':'; b[n++] = '0'; b[n++] = '0';
        fig_text(FIG_T_BODY_SMALL, b, n, x, 318, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE_VARIANT, 1);
        icon = condition(forecast[FIG_W_HOURS_AT + 6 * i + 1], &word);
        weather_draw_icon(icon, x, 352, 32, FIG_C_ON_SURFACE);
        n = temp_text(b, forecast[FIG_W_HOURS_AT + 6 * i]);
        int label_type = fig_text_width(FIG_T_LABEL_MEDIUM, b, n) > 92 ? FIG_T_LABEL_SMALL : FIG_T_LABEL_MEDIUM;
        fig_text(label_type, b, n, x, 388, FIG_ALIGN_MIDDLE, FIG_C_ON_SURFACE, 1);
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
    const char *s = setting_error ? "Could not save units" : "Data from Nothing X App";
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
