#pragma once
#include <algorithm>
#include <cmath>
namespace cv_fps {
// Consume the engine's elapsed time in native 30 Hz ticks. Never alternate
// blindly: 35 rendered frames/s still need about 30 logic updates/s.
class LogicClock {
    double pending_=0;
    double hist_[4]{0.5,0.5,0.5,0.5};
    unsigned hist_idx_=0, hist_count_=0;
    bool first_=true;
public:
    void reset() {pending_=0;hist_idx_=0;hist_count_=0;first_=true;}
    double phase() const {return pending_;}
    unsigned advance(double ticks) {
        if(!std::isfinite(ticks)||ticks<0)return 0;
        if(first_) {first_=false;return 1;}
        // Bound catch-up after a stall. No unbounded burst of guest updates.
        const double clamped=std::min(ticks,4.0);
        // Smooth out alternating CPU frame-time sawtooth (count=0 vs count=1
        // frames) so camera/animation interpolation phase advances evenly at
        // 59/60/120+ FPS while preserving exact long-term tick rate.
        double smooth=clamped;
        if(clamped>1.5) {
            hist_count_=0;
            hist_idx_=0;
        } else {
            hist_[hist_idx_]=clamped;
            hist_idx_=(hist_idx_+1u)&3u;
            if(hist_count_<4u)hist_count_++;
            double sum=0.0;
            for(unsigned i=0;i<hist_count_;i++)sum+=hist_[i];
            smooth=sum/static_cast<double>(hist_count_);
        }
        pending_+=smooth;
        unsigned count=static_cast<unsigned>(std::floor(pending_+1e-9));
        pending_=std::max(0.0,pending_-count);
        return std::min(count,4u);
    }
};
}
