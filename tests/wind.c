/* o2n/wind.h: what is taken for the wind, the cap, and the clock's speed. */
#include <stdio.h>
#include "o2n/wind.h"
static int bad;
#define CHECK(c) do { if (!(c)) { bad++; printf("line %d: %s\n", __LINE__, #c); } } while (0)
int main(void)
{
    float v[8] = {0.6f, 1.2f, 0.5f, 0.4f, 0.6f, 0.8f, -1.0f, 0.0f};
    CHECK(o2n_wind_is(v));
    v[0] = 0.0f; CHECK(o2n_wind_is(v));
    v[0] = -0.1f; CHECK(!o2n_wind_is(v));
    v[0] = NAN; CHECK(!o2n_wind_is(v));
    v[0] = 0.6f; v[1] = 2.5f; CHECK(!o2n_wind_is(v));
    v[1] = 1.0f; v[4] = 0.0f; CHECK(!o2n_wind_is(v));
    const float z[8] = {0}; CHECK(!o2n_wind_is(z));
    CHECK(o2n_wind_cap(0.8f, 30) == 0.3f && o2n_wind_cap(0.2f, 30) == 0.2f);
    CHECK(o2n_wind_cap(0.8f, 0) == 0.0f && o2n_wind_cap(1.4f, 100) == 1.4f);
    CHECK(o2n_wind_cap(o2n_wind_cap(0.8f, 30), 30) == 0.3f);
    O2nWindClock k = {0};
    double c = 1.9;
    uint64_t t = 1;
    for (int i = 0; i < 1000; i++, t += 40000000ull) { /* 25 fps, over the wrap */
        o2n_wind_clock(&k, (float)c, t);
        c += 0.04 * 0.01; if (c >= 2.0) c -= 2.0;
    }
    CHECK(k.seconds > 39.9 && k.seconds < 40.0 && fabs(k.units / k.seconds - 0.01) < 1e-4);
    o2n_wind_clock(&k, 0.9f, t); o2n_wind_clock(&k, 0.91f, t + 5000000000ull); /* a jump, a pause */
    CHECK(k.seconds < 40.0);
    printf("wind: %d bad\n", bad);
    return bad != 0;
}
