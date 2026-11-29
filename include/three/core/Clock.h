// ThreeDS - Clock. Ported from three.js (src/core/Clock.js), Copyright 2010-2026 three.js authors,
// MIT License. Uses the 3DS system tick counter (host builds: std::chrono).
#pragma once

namespace three {

double now();  // seconds since an arbitrary origin

class Clock {
public:
    bool autoStart;
    double startTime = 0, oldTime = 0, elapsedTime = 0;
    bool running = false;

    explicit Clock(bool autoStart_ = true) : autoStart(autoStart_) {}
    void start() {
        startTime = now();
        oldTime = startTime;
        elapsedTime = 0;
        running = true;
    }
    void stop() {
        getElapsedTime();
        running = false;
        autoStart = false;
    }
    float getElapsedTime() {
        getDelta();
        return (float)elapsedTime;
    }
    float getDelta() {
        double diff = 0;
        if (autoStart && !running) {
            start();
            return 0;
        }
        if (running) {
            double t = now();
            diff = t - oldTime;
            oldTime = t;
            elapsedTime += diff;
        }
        return (float)diff;
    }
};

}  // namespace three
