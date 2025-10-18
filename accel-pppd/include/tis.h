#ifndef ACCEL_PPP_TIS_H
#define ACCEL_PPP_TIS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum tis_result {
    TIS_RESULT_DENY = 0,
    TIS_RESULT_ALLOW = 1,
    TIS_RESULT_UNAVAILABLE = -1,
};

int tis_lookup(const char *username);
int tis_reload_allow_file(int force);

#ifdef __cplusplus
}
#endif

#endif /* ACCEL_PPP_TIS_H */
