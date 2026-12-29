// SPDX-License-Identifier: GPL-2.0-or-later
// The time zone of Linux as the one of Windows in the desktop session. Windows
// gets the rules Linux has for this year, not those of 1998, under the name of
// its own zone that keeps the same time; back, a name stands for one city.
#pragma once
#include "../src/registry.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <string>
#include <unistd.h>
#include <vector>
namespace LinuxClock
{
constexpr const char *ZoneKey = "System\\CurrentControlSet\\Control\\TimeZoneInformation";
// StandardName without " Standard Time", as in HKLM\...\Time Zones, and the city.
inline const std::vector<std::pair<const char *, const char *>> &Zones()
{
    static const std::vector<std::pair<const char *, const char *>> zones{
        {"Dateline", "Etc/GMT+12"}, {"Samoa", "Pacific/Pago_Pago"}, {"Hawaiian", "Pacific/Honolulu"}, {"Alaskan", "America/Anchorage"},
        {"Pacific", "America/Los_Angeles"}, {"Mountain", "America/Denver"}, {"US Mountain", "America/Phoenix"}, {"Central", "America/Chicago"},
        {"Canada Central", "America/Regina"}, {"Mexico", "America/Mexico_City"}, {"Eastern", "America/New_York"}, {"US Eastern", "America/Indiana/Indianapolis"},
        {"SA Pacific", "America/Bogota"}, {"Atlantic", "America/Halifax"}, {"SA Western", "America/La_Paz"}, {"Pacific SA", "America/Santiago"},
        {"Newfoundland", "America/St_Johns"}, {"E. South America", "America/Sao_Paulo"}, {"SA Eastern", "America/Cayenne"}, {"Mid-Atlantic", "Atlantic/South_Georgia"},
        {"Azores", "Atlantic/Azores"}, {"GMT", "Europe/London"}, {"Greenwich", "Africa/Abidjan"}, {"Central Europe", "Europe/Budapest"},
        {"Central European", "Europe/Warsaw"}, {"Romance", "Europe/Paris"}, {"W. Europe", "Europe/Berlin"}, {"E. Europe", "Europe/Bucharest"},
        {"Egypt", "Africa/Cairo"}, {"FLE", "Europe/Helsinki"}, {"GTB", "Europe/Athens"}, {"Jerusalem", "Asia/Jerusalem"},
        {"South Africa", "Africa/Johannesburg"}, {"Russian", "Europe/Moscow"}, {"Arab", "Asia/Riyadh"}, {"E. Africa", "Africa/Nairobi"},
        {"Iran", "Asia/Tehran"}, {"Arabian", "Asia/Dubai"}, {"Caucasus", "Asia/Baku"}, {"Afghanistan", "Asia/Kabul"},
        {"Ekaterinburg", "Asia/Yekaterinburg"}, {"West Asia", "Asia/Karachi"}, {"India", "Asia/Kolkata"}, {"Central Asia", "Asia/Dhaka"},
        {"Sri Lanka", "Asia/Colombo"}, {"SE Asia", "Asia/Bangkok"}, {"China", "Asia/Shanghai"}, {"Singapore", "Asia/Singapore"},
        {"Taipei", "Asia/Taipei"}, {"W. Australia", "Australia/Perth"}, {"Korea", "Asia/Seoul"}, {"Tokyo", "Asia/Tokyo"},
        {"Yakutsk", "Asia/Yakutsk"}, {"AUS Central", "Australia/Darwin"}, {"Cen. Australia", "Australia/Adelaide"}, {"AUS Eastern", "Australia/Sydney"},
        {"E. Australia", "Australia/Brisbane"}, {"Tasmania", "Australia/Hobart"}, {"Vladivostok", "Asia/Vladivostok"}, {"West Pacific", "Pacific/Port_Moresby"},
        {"Central Pacific", "Pacific/Guadalcanal"}, {"Fiji", "Pacific/Fiji"}, {"New Zealand", "Pacific/Auckland"}};
    return zones;
}
inline std::string City(const std::string &standard_name)
{
    for (const auto &[name, city] : Zones()) if (standard_name == std::string(name) + " Standard Time") return city;
    return "";
}
inline std::string LocalCity()
{
    char target[512] = {};
    if (readlink("/etc/localtime", target, sizeof target - 1) <= 0) return "";
    const char *at = strstr(target, "zoneinfo/");
    return at ? at + 9 : "";
}
// The offsets from UTC in seconds at each day of the year, of a city or of here.
// Before Windows runs: TZ is of the whole process.
inline std::vector<long> Year(int year, const char *city)
{
    const char *had = getenv("TZ"); const std::string before = had ? had : "";
    if (city) { setenv("TZ", (std::string(":") + city).c_str(), 1); tzset(); }
    struct tm first{}; first.tm_year = year - 1900; first.tm_mday = 1;
    const time_t start = timegm(&first);
    std::vector<long> out;
    for (int day = 0; day <= 366; ++day) { const time_t at = start + day * 86400L; struct tm local; localtime_r(&at, &local); out.push_back(local.tm_gmtoff); }
    if (city) { if (had) setenv("TZ", before.c_str(), 1); else unsetenv("TZ"); tzset(); }
    return out;
}
inline std::string NameOf(int year, const std::string &city, const std::vector<long> &here)
{
    for (const auto &[name, known] : Zones()) if (city == known) return name;
    for (const auto &[name, known] : Zones()) if (access((std::string("/usr/share/zoneinfo/") + known).c_str(), R_OK) == 0 && Year(year, known) == here) return name;
    return "";
}
struct Rule { unsigned short field[8] = {}; }; // year, month, weekday, week, hour, minute, second, ms
// When the clock changes from `offset` at `moment`, as "the last Sunday at 2".
inline Rule At(time_t moment, long offset)
{
    const time_t local = moment + offset; struct tm t; gmtime_r(&local, &t);
    const time_t later = local + 7 * 86400L; struct tm next; gmtime_r(&later, &next);
    const int week = next.tm_mon != t.tm_mon ? 5 : (t.tm_mday - 1) / 7 + 1;
    Rule rule; const int fields[8] = {0, t.tm_mon + 1, t.tm_wday, week, t.tm_hour, t.tm_min, t.tm_sec, 0};
    for (int i = 0; i < 8; ++i) rule.field[i] = static_cast<unsigned short>(fields[i]);
    return rule;
}
inline void Store(Registry::Store &store, time_t now)
{
    struct tm today; localtime_r(&now, &today);
    const int year = today.tm_year + 1900;
    const std::vector<long> days = Year(year, nullptr);
    struct tm first{}; first.tm_year = year - 1900; first.tm_mday = 1;
    const time_t start = timegm(&first);
    long low = days[0], high = days[0];
    for (const long offset : days) { low = std::min(low, offset); high = std::max(high, offset); }
    Rule standard, daylight;
    for (size_t day = 1; day < days.size(); ++day)
    {
        if (days[day] == days[day - 1]) continue;
        time_t a = start + time_t(day - 1) * 86400, b = a + 86400;
        while (b - a > 1) { const time_t middle = a + (b - a) / 2; struct tm t; localtime_r(&middle, &t); (t.tm_gmtoff == days[day - 1] ? a : b) = middle; }
        (days[day] == high ? daylight : standard) = At(b, days[day - 1]);
    }
    // A country that gave it up this year has one change only: that is no rule.
    const bool changes = standard.field[1] && daylight.field[1];
    if (!changes) { standard = daylight = Rule{}; low = high = today.tm_gmtoff; }
    // The search changes TZ: once for a city, before Windows runs.
    static std::map<std::string, std::string> names;
    const std::string city = LocalCity();
    if (!names.count(city)) names[city] = NameOf(year, city, days);
    const std::string name = names[city];
    unsigned key = 0; bool created = false;
    if (store.Open(store.roots[2], ZoneKey, true, key, created)) return;
    const int bias = int(-low / 60), none = 0, extra = int(-(high - low) / 60), flag = changes && today.tm_gmtoff == high ? 2 : 1,
              active = bias + (flag == 2 ? extra : 0);
    const auto set = [&](const char *value, const void *data, unsigned size) { store.Set(key, value, 3, data, size); };
    set("Bias", &bias, 4); set("StandardBias", &none, 4); set("DaylightBias", &extra, 4); set("ActiveTimeBias", &active, 4); set("DaylightFlag", &flag, 4);
    set("StandardStart", &standard, sizeof standard); set("DaylightStart", &daylight, sizeof daylight);
    store.DeleteValue(key, "NoChangeStart"); store.DeleteValue(key, "NoChangeEnd");
    const std::string plain = name.empty() ? LocalCity().substr(0, 31) : name + " Standard Time", summer = name.empty() ? plain : name + " Daylight Time";
    store.Set(key, "StandardName", 1, plain.c_str(), unsigned(plain.size()) + 1);
    store.Set(key, "DaylightName", 1, summer.c_str(), unsigned(summer.size()) + 1);
}
// The local time as StartGuestClock takes it, and in milliseconds.
inline long long Now(unsigned short (&fields)[8])
{
    struct timespec exact{}; clock_gettime(CLOCK_REALTIME, &exact);
    struct tm t; localtime_r(&exact.tv_sec, &t);
    const int values[8] = {1900 + t.tm_year, t.tm_mon + 1, t.tm_wday, t.tm_mday, t.tm_hour, t.tm_min, std::min(t.tm_sec, 59), int(exact.tv_nsec / 1000000)};
    for (int i = 0; i < 8; ++i) fields[i] = static_cast<unsigned short>(values[i]);
    return (exact.tv_sec + t.tm_gmtoff) * 1000LL + exact.tv_nsec / 1000000;
}
}
