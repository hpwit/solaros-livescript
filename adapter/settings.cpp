// The board's settings for scripts, on SolarOS's own services: what a
// settings application shows and changes (examples/ui/settings.sc). Every
// change goes through SolarOS, which keeps it as its shell commands do
// (setterm, volume, wifi, ble, power): nothing is stored by the script.
//
// A service this firmware or this board has not: the functions that read
// give -1 (or ""), those that change do nothing and give -1.
//
//   the screen    brightness() setBrightness(percent)       display0's brightness (parameters)
//                 backlight() setBacklight(percent)         the keyboard's light (-1: as the screen)
//                 termColor(role) setTermColor(role, rgb)   the terminal's colours, 0 text, 1 background
//   sound         volume() setVolume(percent) muteVolume() beep()
//                 audioOutputs() audioOutputName(i) audioOutput() setAudioOutput(i)
//   power         powerProfile() setPowerProfile(n)         0 performance, 1 balanced, 2 battery, 3 low power
//                 idleSleep() setIdleSleep(seconds)         0: never
//                 batteryPercent() batteryCharging()
//   Wi-Fi         wifiOn() setWifi(on) wifiAtStart() setWifiAtStart(on)
//                 wifiState() wifiName() wifiSignal() wifiAddress()
//                 wifiScan() wifiFound(i) wifiFoundSignal(i) wifiFoundLocked(i) wifiFoundSaved(i)
//                 wifiConnect(name, password) wifiDisconnect() wifiForget()
//   the clock     timeNow() timeZone() setTimeZone(zone) setTimeServer(server)
//   Bluetooth     bleState() bleKeyboard() bleAtStart() setBleAtStart(n) blePair() bleForget()
//                 keyboardLayout() setKeyboardLayout(n) keyboardLayoutName(n)
//                 keyRate() keyDelay() setKeyRepeat(rate, delay)
//   the board     boardName() osVersion()
#include "livescript.h"
#include "binding.h"
#include "solar_os_native_audio_abi.h"
#include "solar_os_native_audio_routes_abi.h"
#include "solar_os_native_ble_keyboard_abi.h"
#include "solar_os_native_clock_abi.h"
#include "solar_os_native_device_abi.h"
#include "solar_os_native_display_abi.h"
#include "solar_os_native_parameters_abi.h"
#include "solar_os_native_power_abi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

void livescriptStopIfRequested();

// a service's table, up to the function `last` (NULL: not on this firmware)
#define SERVICE(type, name, abi, last) \
    ((const type *)livescriptService(name, abi, LIVESCRIPT_THROUGH(type, last)))
// the table has that function (an older firmware's table ends before it)
#define HAS(api, member) \
    ((api) != NULL && (api)->struct_size >= LIVESCRIPT_THROUGH(__typeof__(*(api)), member) && (api)->member != NULL)

static char text[96]; // what a function gives as a text, until the next one

// ---- the screen ----

// The screen's brightness is a parameter of SolarOS, "display.display0.
// brightness", on a board that can dim its panel (found by its name: the
// first "display.*.brightness").
static const solar_os_native_parameters_api_v1_t *parameters()
{
    return SERVICE(solar_os_native_parameters_api_v1_t, SOLAR_OS_NATIVE_PARAMETERS_SERVICE,
                   SOLAR_OS_NATIVE_PARAMETERS_ABI, set);
}

static bool brightnessPath(const solar_os_native_parameters_api_v1_t *api, char *path, size_t size)
{
    if (api == NULL || api->count == NULL || api->info == NULL)
        return false;
    const size_t count = api->count();
    for (size_t i = 0; i < count; i++)
    {
        solar_os_native_parameter_info_v1_t info = {};
        if (api->info(i, &info) != 0)
            continue;
        const size_t n = strnlen(info.path, sizeof(info.path));
        static const char tail[] = ".brightness";
        if (n > sizeof(tail) - 1 && strncmp(info.path, "display.", 8) == 0 &&
            strncmp(info.path + n - (sizeof(tail) - 1), tail, sizeof(tail) - 1) == 0)
        {
            snprintf(path, size, "%.*s", (int)n, info.path);
            return true;
        }
    }
    return false;
}

// brightness(): 0 to 100; -1 when the board cannot dim its screen
static int scriptBrightness()
{
    const auto *api = parameters();
    char path[64];
    float value = 0;
    if (!brightnessPath(api, path, sizeof(path)) || api->get == NULL || api->get(path, &value) != 0)
        return -1;
    return value < 0 ? 0 : value > 100 ? 100 : (int)(value + 0.5f);
}

static int scriptSetBrightness(int percent)
{
    const auto *api = parameters();
    char path[64];
    if (!brightnessPath(api, path, sizeof(path)) || api->set == NULL)
        return -1;
    return api->set(path, (float)(percent < 0 ? 0 : percent > 100 ? 100 : percent)) == 0 ? 0 : -1;
}

// The keyboard's light (SolarOS's backlight: "auxiliary illumination"), on
// the boards that have one. backlight(): 0 to 100; -1 none.
// setBacklight(percent); -1: it follows the screen's brightness.
static const solar_os_native_backlight_api_v1_t *backlightService()
{
    return SERVICE(solar_os_native_backlight_api_v1_t, SOLAR_OS_NATIVE_BACKLIGHT_SERVICE,
                   SOLAR_OS_NATIVE_BACKLIGHT_ABI, set_follow);
}

static int scriptBacklight()
{
    const auto *api = backlightService();
    solar_os_native_backlight_status_v1_t status = {};
    if (api == NULL || api->status == NULL || api->status(&status) != 0 || status.providers == 0)
        return -1;
    return (int)(status.follow_display != 0 ? status.effective_percent : status.percent);
}

static int scriptBacklightFollows()
{
    const auto *api = backlightService();
    solar_os_native_backlight_status_v1_t status = {};
    if (api == NULL || api->status == NULL || api->status(&status) != 0 || status.providers == 0)
        return -1;
    return status.follow_display != 0 ? 1 : 0;
}

static int scriptSetBacklight(int percent)
{
    const auto *api = backlightService();
    if (api == NULL || api->set_brightness == NULL || api->set_follow == NULL)
        return -1;
    if (percent < 0)
        return api->set_follow() == 0 ? 0 : -1;
    return api->set_brightness((uint32_t)(percent > 100 ? 100 : percent)) == 0 ? 0 : -1;
}

// The terminal's colours (setterm foreground, background): role 0 the
// text, 1 the background; 0xRRGGBB, -1 unknown.
static const solar_os_native_display_api_v1_t *displayService()
{
    return SERVICE(solar_os_native_display_api_v1_t, SOLAR_OS_NATIVE_DISPLAY_SERVICE, SOLAR_OS_NATIVE_DISPLAY_ABI,
                   set_theme_color);
}

static int scriptTermColor(int role)
{
    const auto *api = displayService();
    solar_os_display_theme_v1_t theme = {};
    if (api == NULL || api->get_theme == NULL || api->get_theme(&theme) != 0)
        return -1;
    return (int)((role == 1 ? theme.background_rgb888 : theme.foreground_rgb888) & 0xFFFFFF);
}

static int scriptSetTermColor(int role, int rgb)
{
    const auto *api = displayService();
    if (api == NULL || api->set_theme_color == NULL)
        return -1;
    return api->set_theme_color(role == 1 ? SOLAR_OS_DISPLAY_THEME_BACKGROUND : SOLAR_OS_DISPLAY_THEME_FOREGROUND,
                                (uint32_t)rgb & 0xFFFFFF) == 0 ? 0 : -1;
}

// ---- sound ----

static const solar_os_native_audio_routes_api_v1_t *routes()
{
    return SERVICE(solar_os_native_audio_routes_api_v1_t, SOLAR_OS_NATIVE_AUDIO_ROUTES_SERVICE,
                   SOLAR_OS_NATIVE_AUDIO_ROUTES_ABI, toggle_mute);
}

// volume(): the shared level, 0 to 100; -1 when the board has no sound
static int scriptVolume()
{
    const auto *api = routes();
    if (api == NULL || api->get_volume == NULL || (api->output_available != NULL && !api->output_available()))
        return -1;
    return api->get_volume();
}

static int scriptSetVolume(int percent)
{
    const auto *api = routes();
    if (api == NULL || api->set_volume == NULL)
        return -1;
    return api->set_volume(NULL, (uint8_t)(percent < 0 ? 0 : percent > 100 ? 100 : percent)) == 0 ? 0 : -1;
}

// muteVolume(): sound off, or back to the level it had; the level now
static int scriptMuteVolume()
{
    const auto *api = routes();
    uint8_t after = 0;
    if (api == NULL || api->toggle_mute == NULL || api->toggle_mute(&after) != 0)
        return -1;
    return after;
}

// The outputs (the speaker, a Bluetooth or USB one...): audioOutputs() how
// many, audioOutputName(i), audioOutput() the one chosen (-1: SolarOS
// chooses), setAudioOutput(i) (-1: SolarOS chooses).
static int outputAt(const solar_os_native_audio_routes_api_v1_t *api, int wanted, solar_os_audio_route_v1_t *route)
{
    if (api == NULL || api->count == NULL || api->info == NULL)
        return -1;
    const size_t count = api->count();
    int outputs = 0;
    for (size_t i = 0; i < count; i++)
    {
        if (api->info(i, route) != 0 || (route->capabilities & SOLAR_OS_AUDIO_DEVICE_CAP_OUTPUT) == 0)
            continue;
        if (outputs == wanted)
            return outputs;
        outputs++;
    }
    return wanted < 0 ? outputs : -1; // (wanted -1: how many there are)
}

static int scriptAudioOutputs()
{
    solar_os_audio_route_v1_t route = {};
    const int n = outputAt(routes(), -1, &route);
    return n < 0 ? 0 : n;
}

static char *scriptAudioOutputName(int i)
{
    solar_os_audio_route_v1_t route = {};
    text[0] = 0;
    if (i >= 0 && outputAt(routes(), i, &route) == i)
        snprintf(text, sizeof(text), "%.*s", (int)sizeof(route.name), route.name[0] != 0 ? route.name : route.id);
    return text;
}

static int scriptAudioOutput()
{
    const auto *api = routes();
    char chosen[SOLAR_OS_AUDIO_DEVICE_ID_MAX + 1] = "";
    if (api == NULL || api->get_default_output == NULL || api->get_default_output(chosen, sizeof(chosen)) != 0 ||
        chosen[0] == 0)
        return -1;
    solar_os_audio_route_v1_t route = {};
    for (int i = 0; outputAt(api, i, &route) == i; i++)
        if (strncmp(route.id, chosen, sizeof(route.id)) == 0)
            return i;
    return -1;
}

static int scriptSetAudioOutput(int i)
{
    const auto *api = routes();
    if (api == NULL || api->set_default_output == NULL)
        return -1;
    if (i < 0)
        return api->set_default_output("") == 0 ? 0 : -1;
    solar_os_audio_route_v1_t route = {};
    if (outputAt(api, i, &route) != i)
        return -1;
    char id[SOLAR_OS_AUDIO_DEVICE_ID_MAX + 1];
    snprintf(id, sizeof(id), "%.*s", (int)sizeof(route.id), route.id);
    return api->set_default_output(id) == 0 ? 0 : -1;
}

// beep(): two short notes at the board's volume, to hear a setting; it does
// not wait, and it is dropped while something else plays
static void scriptBeep()
{
    const auto *audio = (const solar_os_native_audio_api_v1_t *)ls.audio;
    if (!HAS(audio, enqueue_tone))
        return;
    const int level = scriptVolume();
    static const solar_os_audio_tone_step_t steps[2] = {{880U, 90U, 30U}, {1319U, 140U, 0U}};
    solar_os_audio_tone_request_t request = {};
    request.steps = steps;
    request.step_count = 2;
    request.volume = (uint8_t)(level < 0 ? 50 : level);
    request.drop_if_busy = true;
    (void)audio->enqueue_tone(&request, NULL);
}

// ---- power ----

static const solar_os_native_power_api_v1_t *power()
{
    return SERVICE(solar_os_native_power_api_v1_t, SOLAR_OS_NATIVE_POWER_SERVICE, SOLAR_OS_NATIVE_POWER_ABI,
                   set_idle_sleep_ms);
}

// powerProfile(): 0 performance, 1 balanced, 2 battery, 3 low power
static int scriptPowerProfile()
{
    const auto *api = power();
    solar_os_native_power_status_v1_t status = {};
    if (api == NULL || api->status == NULL || api->status(&status) != 0)
        return -1;
    return (int)status.profile;
}

static int scriptSetPowerProfile(int profile)
{
    const auto *api = power();
    if (api == NULL || api->set_profile == NULL || profile < 0 || profile > 3)
        return -1;
    return api->set_profile((uint32_t)profile) == 0 ? 0 : -1;
}

// idleSleep(): the seconds without a key before the board sleeps; 0 never
static int scriptIdleSleep()
{
    const auto *api = power();
    solar_os_native_power_status_v1_t status = {};
    if (api == NULL || api->status == NULL || api->status(&status) != 0)
        return -1;
    return (int)(status.idle_sleep_ms / 1000U);
}

static int scriptSetIdleSleep(int seconds)
{
    const auto *api = power();
    if (api == NULL || api->set_idle_sleep_ms == NULL || seconds < 0 || seconds > 24 * 3600)
        return -1;
    return api->set_idle_sleep_ms((uint32_t)seconds * 1000U) == 0 ? 0 : -1;
}

static const solar_os_native_battery_api_v1_t *battery()
{
    return SERVICE(solar_os_native_battery_api_v1_t, SOLAR_OS_NATIVE_BATTERY_SERVICE, SOLAR_OS_NATIVE_BATTERY_ABI,
                   status);
}

// batteryPercent(): 0 to 100; -1 when the board has no battery gauge
static int scriptBatteryPercent()
{
    const auto *api = battery();
    solar_os_native_battery_status_v1_t status = {};
    if (api == NULL || api->has_provider == NULL || !api->has_provider() || api->status(&status) != 0)
        return -1;
    return (int)(status.percent > 100 ? 100 : status.percent);
}

// batteryCharging(): 1 charging, 0 not, -1 unknown
static int scriptBatteryCharging()
{
    const auto *api = battery();
    solar_os_native_battery_status_v1_t status = {};
    if (api == NULL || api->has_provider == NULL || !api->has_provider() || api->status(&status) != 0 ||
        status.charging_known == 0)
        return -1;
    return status.charging != 0 ? 1 : 0;
}

// ---- Wi-Fi ----
// (the wifi service is the one netLocalIP() uses: asked again here up to
// the functions a settings application needs)

static const solar_os_native_wifi_api_v1_t *wifi()
{
    return SERVICE(solar_os_native_wifi_api_v1_t, SOLAR_OS_NATIVE_WIFI_SERVICE, SOLAR_OS_NATIVE_WIFI_ABI, status);
}

static bool wifiStatus(solar_os_native_wifi_status_v1_t *status)
{
    const auto *api = wifi();
    memset(status, 0, sizeof(*status));
    return api != NULL && api->status != NULL && api->status(status) == 0;
}

// wifiOn(): 1 the radio is started, 0 stopped, -1 no Wi-Fi
static int scriptWifiOn()
{
    solar_os_native_wifi_status_v1_t status;
    if (!wifiStatus(&status))
        return -1;
    return (status.flags & SOLAR_OS_NATIVE_WIFI_STARTED) != 0 && status.state != SOLAR_OS_NATIVE_WIFI_OFF ? 1 : 0;
}

static int scriptSetWifi(int on)
{
    const auto *api = wifi();
    if (api == NULL || api->start == NULL || api->stop == NULL)
        return -1;
    return (on != 0 ? api->start() : api->stop()) == 0 ? 0 : -1;
}

// at the board's start: wifiAtStart() 1 or 0; setWifiAtStart(on)
static int scriptWifiAtStart()
{
    const auto *api = wifi();
    if (api == NULL || api->boot_enabled == NULL)
        return -1;
    return api->boot_enabled(true) ? 1 : 0;
}

static int scriptSetWifiAtStart(int on)
{
    const auto *api = wifi();
    if (api == NULL || api->boot_enable == NULL)
        return -1;
    return api->boot_enable(on != 0) == 0 ? 0 : -1;
}

// wifiState(): 2 connected (it has an address), 1 joining, 0 no network,
// -1 no Wi-Fi on this board
static int scriptWifiState()
{
    solar_os_native_wifi_status_v1_t status;
    if (!wifiStatus(&status))
        return -1;
    if (status.state == SOLAR_OS_NATIVE_WIFI_CONNECTED && (status.flags & SOLAR_OS_NATIVE_WIFI_HAS_IP) != 0)
        return 2;
    if (status.state == SOLAR_OS_NATIVE_WIFI_CONNECTING || status.state == SOLAR_OS_NATIVE_WIFI_CONNECTED)
        return 1;
    return 0;
}

// the network joined (or being joined); "" none: then the one kept
static char *scriptWifiName()
{
    solar_os_native_wifi_status_v1_t status;
    text[0] = 0;
    if (wifiStatus(&status))
        snprintf(text, sizeof(text), "%.32s", status.ssid[0] != 0 ? status.ssid : status.saved_ssid);
    return text;
}

static int scriptWifiSignal()
{
    solar_os_native_wifi_status_v1_t status;
    return wifiStatus(&status) ? (int)status.rssi : 0;
}

static char *scriptWifiAddress()
{
    solar_os_native_wifi_status_v1_t status;
    text[0] = 0;
    if (wifiStatus(&status) && (status.flags & SOLAR_OS_NATIVE_WIFI_HAS_IP) != 0)
        snprintf(text, sizeof(text), "%.15s", status.ip);
    return text;
}

// wifiScan(): the networks around, the strongest first (a few seconds); how
// many, -1 when the radio could not look. Then wifiFound(i) its name,
// wifiFoundSignal(i) in dBm, wifiFoundLocked(i) 1 when it asks for a
// password, wifiFoundSaved(i) 1 for the one SolarOS joins by itself.
static const size_t FOUND_MOST = 24;
static solar_os_native_wifi_ap_v1_t *found = NULL;
static size_t foundCount = 0;

static int scriptWifiScan()
{
    livescriptStopIfRequested();
    const auto *api = wifi();
    foundCount = 0;
    if (api == NULL || api->scan == NULL)
        return -1;
    if (found == NULL)
        found = (solar_os_native_wifi_ap_v1_t *)calloc(FOUND_MOST, sizeof(*found));
    if (found == NULL)
        return -1;
    if (api->start != NULL)
        (void)api->start(); // (a radio that was stopped: started to look)
    size_t count = 0;
    if (api->scan(found, FOUND_MOST, &count) != 0)
        return -1;
    foundCount = count < FOUND_MOST ? count : FOUND_MOST;
    // the strongest first, a name once (a network of several access points)
    for (size_t i = 1; i < foundCount; i++)
        for (size_t j = i; j > 0 && found[j].rssi > found[j - 1].rssi; j--)
        {
            const solar_os_native_wifi_ap_v1_t a = found[j];
            found[j] = found[j - 1];
            found[j - 1] = a;
        }
    size_t kept = 0;
    for (size_t i = 0; i < foundCount; i++)
    {
        bool seen = found[i].ssid[0] == 0; // (a hidden one: no name to choose)
        for (size_t j = 0; j < kept && !seen; j++)
            seen = strncmp(found[j].ssid, found[i].ssid, sizeof(found[i].ssid)) == 0;
        if (!seen)
            found[kept++] = found[i];
    }
    foundCount = kept;
    livescriptStopIfRequested();
    return (int)foundCount;
}

static char *scriptWifiFound(int i)
{
    text[0] = 0;
    if (i >= 0 && (size_t)i < foundCount)
        snprintf(text, sizeof(text), "%.32s", found[i].ssid);
    return text;
}

static int scriptWifiFoundSignal(int i) { return i >= 0 && (size_t)i < foundCount ? (int)found[i].rssi : 0; }

static int scriptWifiFoundLocked(int i)
{
    if (i < 0 || (size_t)i >= foundCount)
        return 0;
    return found[i].auth[0] != 0 && strncasecmp(found[i].auth, "open", sizeof(found[i].auth)) != 0 ? 1 : 0;
}

// (the network SolarOS joins by itself: the one wifiConnect() joins again
// without its password)
static int scriptWifiFoundSaved(int i)
{
    solar_os_native_wifi_status_v1_t status;
    if (i < 0 || (size_t)i >= foundCount || !wifiStatus(&status) || status.saved_ssid[0] == 0)
        return 0;
    return strncmp(found[i].ssid, status.saved_ssid, sizeof(found[i].ssid)) == 0 ? 1 : 0;
}

// wifiConnect(name, password): joins, and waits up to 15 s for an address:
// 0 connected, -1 not (SolarOS goes on trying). The network and its
// password are kept by SolarOS. password "": an open network, or the one
// SolarOS joins by itself (wifiFoundSaved()), joined again with the
// password it has.
static int scriptWifiConnect(const char *name, const char *password)
{
    livescriptStopIfRequested();
    const auto *api = wifi();
    if (api == NULL || api->connect == NULL || name == NULL || name[0] == 0)
        return -1;
    solar_os_native_wifi_status_v1_t status;
    const bool empty = password == NULL || password[0] == 0;
    int result;
    // (connect() with no password would replace the one SolarOS keeps for a
    // network it knows by none)
    if (empty && api->connect_saved != NULL && wifiStatus(&status) && strcmp(status.saved_ssid, name) == 0)
        result = api->connect_saved();
    else if (empty && api->is_known != NULL && api->is_known(name))
        return -1;
    else
        result = api->connect(name, empty ? NULL : password);
    if (result != 0)
        return -1;
    for (int waited = 0; waited < 15000; waited += 200)
    {
        ls.time->sleep_ms(200);
        livescriptStopIfRequested();
        if (!wifiStatus(&status))
            return -1;
        if (status.state == SOLAR_OS_NATIVE_WIFI_CONNECTED && (status.flags & SOLAR_OS_NATIVE_WIFI_HAS_IP) != 0)
            return 0;
        if (status.state == SOLAR_OS_NATIVE_WIFI_FAILED)
            return -1;
    }
    return -1;
}

static int scriptWifiDisconnect()
{
    const auto *api = wifi();
    return api != NULL && api->disconnect != NULL && api->disconnect() == 0 ? 0 : -1;
}

// wifiForget(): the network kept, and its password, forgotten
static int scriptWifiForget()
{
    const auto *api = wifi();
    return api != NULL && api->forget != NULL && api->forget(NULL) == 0 ? 0 : -1;
}

// ---- the clock ----

static const solar_os_native_clock_api_v1_t *clockService()
{
    return SERVICE(solar_os_native_clock_api_v1_t, SOLAR_OS_NATIVE_CLOCK_SERVICE, SOLAR_OS_NATIVE_CLOCK_ABI,
                   ntp_sync);
}

// timeNow(): "2026-12-24 18:05:09", the local time; "the clock is not set"
static char *scriptTimeNow()
{
    const auto *api = clockService();
    solar_os_native_datetime_v1_t now = {};
    if (api == NULL || api->get == NULL || api->get(SOLAR_OS_NATIVE_CLOCK_LOCAL, &now) != 0 || now.year < 2024)
        snprintf(text, sizeof(text), "the clock is not set");
    else
        snprintf(text, sizeof(text), "%04u-%02u-%02u %02u:%02u:%02u", (unsigned)now.year, (unsigned)now.month,
                 (unsigned)now.day, (unsigned)now.hour, (unsigned)now.minute, (unsigned)now.second);
    return text;
}

// timeZone(): its name as SolarOS keeps it ("UTC", "UTC+1", "Europe/Berlin",
// or a POSIX rule such as "GMT0BST,M3.5.0/1,M10.5.0"); setTimeZone() takes
// the same: 0, or -1 for what SolarOS does not know (of the cities' names,
// 4.19.8 has only Europe/Berlin)
static char *scriptTimeZone()
{
    const auto *api = clockService();
    solar_os_native_timezone_v1_t zone = {};
    text[0] = 0;
    if (api != NULL && api->get_timezone != NULL && api->get_timezone(&zone) == 0)
        snprintf(text, sizeof(text), "%.79s", zone.name[0] != 0 ? zone.name : zone.posix);
    return text;
}

static int scriptSetTimeZone(const char *zone)
{
    const auto *api = clockService();
    if (api == NULL || api->set_timezone == NULL || zone == NULL || zone[0] == 0)
        return -1;
    return api->set_timezone(zone) == 0 ? 0 : -1;
}

// setTimeServer(server): the clock set from that server now (up to 10 s);
// "": SolarOS's own server. 0, -1 no answer.
static int scriptSetTimeServer(const char *server)
{
    livescriptStopIfRequested();
    const auto *api = clockService();
    if (api == NULL || api->ntp_sync == NULL)
        return -1;
    solar_os_native_datetime_v1_t utc = {}, local = {};
    const int result = api->ntp_sync(server != NULL && server[0] != 0 ? server : NULL, 10000, &utc, &local);
    livescriptStopIfRequested();
    return result == 0 ? 0 : -1;
}

// ---- the Bluetooth keyboard ----

static const solar_os_native_ble_keyboard_api_v1_t *keyboard()
{
    return SERVICE(solar_os_native_ble_keyboard_api_v1_t, SOLAR_OS_NATIVE_BLE_KEYBOARD_SERVICE,
                   SOLAR_OS_NATIVE_BLE_KEYBOARD_ABI, layout_name);
}

// bleState(): 0 off since the board started, 1 on, 2 looking for a keyboard
// (pairing), 3 a keyboard connected; -1 no Bluetooth keyboard on this board
static int scriptBleState()
{
    const auto *api = keyboard();
    if (api == NULL || api->enabled_for_current_boot == NULL)
        return -1;
    if (!api->enabled_for_current_boot())
        return 0;
    if (api->is_connected != NULL && api->is_connected())
        return 3;
    if ((api->is_pairing != NULL && api->is_pairing()) || (api->is_scanning != NULL && api->is_scanning()))
        return 2;
    return 1;
}

// bleKeyboard(): SolarOS's own words for it ("connected: K380", "idle"...)
static char *scriptBleKeyboard()
{
    const auto *api = keyboard();
    text[0] = 0;
    if (api != NULL && api->get_status != NULL)
        api->get_status(text, sizeof(text));
    return text;
}

// at the board's start: bleAtStart() 0 as the board is made, 1 on, 2 off;
// setBleAtStart(n) (it applies at the next start)
static int scriptBleAtStart()
{
    const auto *api = keyboard();
    if (api == NULL || api->boot_setting == NULL)
        return -1;
    return (int)api->boot_setting();
}

static int scriptSetBleAtStart(int setting)
{
    const auto *api = keyboard();
    if (api == NULL || api->set_boot_setting == NULL || setting < 0 || setting > 2)
        return -1;
    return api->set_boot_setting((solar_os_ble_keyboard_boot_setting_t)setting) == 0 ? 0 : -1;
}

static int scriptBlePair()
{
    const auto *api = keyboard();
    return api != NULL && api->start_pairing != NULL && api->start_pairing() == 0 ? 0 : -1;
}

static int scriptBleForget()
{
    const auto *api = keyboard();
    return api != NULL && api->forget != NULL && api->forget() == 0 ? 0 : -1;
}

// keyboardLayout(): its number; keyboardLayoutName(n) "us", "de", "fr"...,
// "" after the last one: the list is SolarOS's
static int scriptKeyboardLayout()
{
    const auto *api = keyboard();
    return api != NULL && api->layout != NULL ? (int)api->layout() : -1;
}

static int scriptSetKeyboardLayout(int layout)
{
    const auto *api = keyboard();
    if (api == NULL || api->set_layout == NULL || layout < 0)
        return -1;
    return api->set_layout((solar_os_ble_keyboard_layout_t)layout) == 0 ? 0 : -1;
}

static char *scriptKeyboardLayoutName(int layout)
{
    const auto *api = keyboard();
    text[0] = 0;
    // (a number after the last: SolarOS gives no name, or the first one's again)
    if (api != NULL && api->layout_name != NULL && layout >= 0 && layout < 32)
    {
        const char *name = api->layout_name((solar_os_ble_keyboard_layout_t)layout);
        const char *first = layout > 0 ? api->layout_name((solar_os_ble_keyboard_layout_t)0) : NULL;
        if (name != NULL && name[0] != 0 && strcmp(name, "unknown") != 0 && (first == NULL || strcmp(name, first) != 0))
            snprintf(text, sizeof(text), "%s", name);
    }
    return text;
}

// a key held repeats: keyRate() times a second (0: it does not), after
// keyDelay() ms; setKeyRepeat(rate, delay)
static int scriptKeyRate()
{
    const auto *api = keyboard();
    uint16_t rate = 0, delay = 0;
    if (api == NULL || api->get_repeat == NULL)
        return -1;
    api->get_repeat(&rate, &delay);
    return rate;
}

static int scriptKeyDelay()
{
    const auto *api = keyboard();
    uint16_t rate = 0, delay = 0;
    if (api == NULL || api->get_repeat == NULL)
        return -1;
    api->get_repeat(&rate, &delay);
    return delay;
}

static int scriptSetKeyRepeat(int rate, int delay)
{
    const auto *api = keyboard();
    if (api == NULL || api->set_repeat == NULL || rate < 0 || rate > 60 || delay < 0 || delay > 5000)
        return -1;
    return api->set_repeat((uint16_t)rate, (uint16_t)delay) == 0 ? 0 : -1;
}

// ---- the board ----

static char *scriptBoardName()
{
    const auto *api = SERVICE(solar_os_native_board_api_v1_t, SOLAR_OS_NATIVE_BOARD_SERVICE, SOLAR_OS_NATIVE_BOARD_ABI,
                              info);
    text[0] = 0;
    solar_os_native_board_info_v1_t *info = (solar_os_native_board_info_v1_t *)calloc(1, sizeof(*info));
    if (info != NULL && api != NULL && api->info != NULL && api->info(info) == 0)
        snprintf(text, sizeof(text), "%.90s", info->name[0] != 0 ? info->name : info->id);
    free(info);
    return text;
}

static char *scriptOsVersion()
{
    text[0] = 0;
    if (ls.host != NULL &&
        ls.host->struct_size >= LIVESCRIPT_THROUGH(solar_os_native_host_api_v1_t, firmware_version) &&
        ls.host->firmware_version != NULL)
        snprintf(text, sizeof(text), "%.60s", ls.host->firmware_version);
    return text;
}

#define F(type, name, args, function) bindFunction((char *)type, (char *)name, (char *)args, (void *)function)

void livescriptSettingsBind()
{
    // (the scan's list is the module's memory, given back with the command)
    found = NULL;
    foundCount = 0;
    F("int", "brightness", NULL, scriptBrightness);
    F("int", "setBrightness", "int", scriptSetBrightness);
    F("int", "backlight", NULL, scriptBacklight);
    F("int", "backlightFollows", NULL, scriptBacklightFollows);
    F("int", "setBacklight", "int", scriptSetBacklight);
    F("int", "termColor", "int", scriptTermColor);
    F("int", "setTermColor", "int,int", scriptSetTermColor);
    F("int", "volume", NULL, scriptVolume);
    F("int", "setVolume", "int", scriptSetVolume);
    F("int", "muteVolume", NULL, scriptMuteVolume);
    F("int", "audioOutputs", NULL, scriptAudioOutputs);
    F("char *", "audioOutputName", "int", scriptAudioOutputName);
    F("int", "audioOutput", NULL, scriptAudioOutput);
    F("int", "setAudioOutput", "int", scriptSetAudioOutput);
    F("void", "beep", NULL, scriptBeep);
    F("int", "powerProfile", NULL, scriptPowerProfile);
    F("int", "setPowerProfile", "int", scriptSetPowerProfile);
    F("int", "idleSleep", NULL, scriptIdleSleep);
    F("int", "setIdleSleep", "int", scriptSetIdleSleep);
    F("int", "batteryPercent", NULL, scriptBatteryPercent);
    F("int", "batteryCharging", NULL, scriptBatteryCharging);
    F("int", "wifiOn", NULL, scriptWifiOn);
    F("int", "setWifi", "int", scriptSetWifi);
    F("int", "wifiAtStart", NULL, scriptWifiAtStart);
    F("int", "setWifiAtStart", "int", scriptSetWifiAtStart);
    F("int", "wifiState", NULL, scriptWifiState);
    F("char *", "wifiName", NULL, scriptWifiName);
    F("int", "wifiSignal", NULL, scriptWifiSignal);
    F("char *", "wifiAddress", NULL, scriptWifiAddress);
    F("int", "wifiScan", NULL, scriptWifiScan);
    F("char *", "wifiFound", "int", scriptWifiFound);
    F("int", "wifiFoundSignal", "int", scriptWifiFoundSignal);
    F("int", "wifiFoundLocked", "int", scriptWifiFoundLocked);
    F("int", "wifiFoundSaved", "int", scriptWifiFoundSaved);
    F("int", "wifiConnect", "char*,char*", scriptWifiConnect);
    F("int", "wifiDisconnect", NULL, scriptWifiDisconnect);
    F("int", "wifiForget", NULL, scriptWifiForget);
    F("char *", "timeNow", NULL, scriptTimeNow);
    F("char *", "timeZone", NULL, scriptTimeZone);
    F("int", "setTimeZone", "char*", scriptSetTimeZone);
    F("int", "setTimeServer", "char*", scriptSetTimeServer);
    F("int", "bleState", NULL, scriptBleState);
    F("char *", "bleKeyboard", NULL, scriptBleKeyboard);
    F("int", "bleAtStart", NULL, scriptBleAtStart);
    F("int", "setBleAtStart", "int", scriptSetBleAtStart);
    F("int", "blePair", NULL, scriptBlePair);
    F("int", "bleForget", NULL, scriptBleForget);
    F("int", "keyboardLayout", NULL, scriptKeyboardLayout);
    F("int", "setKeyboardLayout", "int", scriptSetKeyboardLayout);
    F("char *", "keyboardLayoutName", "int", scriptKeyboardLayoutName);
    F("int", "keyRate", NULL, scriptKeyRate);
    F("int", "keyDelay", NULL, scriptKeyDelay);
    F("int", "setKeyRepeat", "int,int", scriptSetKeyRepeat);
    F("char *", "boardName", NULL, scriptBoardName);
    F("char *", "osVersion", NULL, scriptOsVersion);
}
