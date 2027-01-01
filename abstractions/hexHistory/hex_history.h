#ifndef HEX_HISTORY_H
#define HEX_HISTORY_H
#define HH_MAX 100
#define HH_COLUMNS 12
#define HH_LINES 6
typedef struct {
    int count;
    int strike[HH_MAX];
    int state[HH_MAX]; /* -1: no resolved surrounding contour */
} hh_history;
typedef struct {
    double center, aperture;
    int state[HH_LINES], support[HH_LINES], mask, packed;
    double initial[HH_LINES], resolved[HH_LINES];
} hh_hex;
/* Reject invalid input without mutating the previous history. */
int hh_set(hh_history *h, const int *strikes, int n);
void hh_eval(const hh_history *h, double position, double aperture, hh_hex *out);
void hh_series(const hh_history *h, double aperture, hh_hex out[HH_COLUMNS]);
#endif
