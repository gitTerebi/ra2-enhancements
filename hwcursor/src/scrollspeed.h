#pragma once
#include <math.h>

namespace ScrollSpeed
{
    // Native menu stores 6 - slider position: 0 fastest, 6 slowest.
    static const int kDefaultRate = 3;
    static const double kMediumSpeed = 1900.0;
    static const double kEaseOutSeconds = 0.15;
    static const int *g_rate;

    inline int Rate()
    {
        int rate = g_rate ? *g_rate : kDefaultRate;
        return rate < 0 ? 0 : rate > 6 ? 6 : rate;
    }

    inline double PixelsPerSecond()
    {
        static const double speeds[] = {2400, 2233, 2067, kMediumSpeed, 1733, 1567, 1400};
        return speeds[Rate()];
    }

    inline void EaseOut(double velocity[2], const double target[2], double &deceleration, double dt,
                        double minSpeed)
    {
        if (target[0] || target[1])
        {
            velocity[0] = target[0];
            velocity[1] = target[1];
            deceleration = sqrt(target[0] * target[0] + target[1] * target[1]) / kEaseOutSeconds;
            return;
        }
        double drop = deceleration * dt;
        double speed = sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1]);
        double keep = speed - drop > minSpeed ? (speed - drop) / speed : 0.0;
        velocity[0] *= keep;
        velocity[1] *= keep;
    }
}
