#include "Hostname.h"
#include <string.h>

void hostnameFromSsid(const char* ssid, char* out) {
    size_t len = 0;
    bool pendingHyphen = false;  // a separator seen since the last kept character

    for (const char* p = ssid ? ssid : ""; *p && len < HOSTNAME_MAX_LEN; ++p) {
        char c = *p;
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        const bool keep = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (!keep) {
            pendingHyphen = true;
            continue;
        }
        // Only between kept characters, so never leading, trailing or doubled
        if (pendingHyphen && len > 0) {
            if (len + 1 >= HOSTNAME_MAX_LEN) break;  // no room for hyphen + char
            out[len++] = '-';
        }
        pendingHyphen = false;
        out[len++] = c;
    }
    out[len] = '\0';

    if (len == 0) {
        strncpy(out, HOSTNAME_DEFAULT, HOSTNAME_MAX_LEN);
        out[HOSTNAME_MAX_LEN] = '\0';
    }
}
