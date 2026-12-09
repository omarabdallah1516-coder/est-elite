#include "est/locate/calibrate.hpp"

#include <Eigen/Dense>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace est::locate {
namespace {

struct Sample {
    std::size_t event;
    std::size_t channel;
    double tau;    // arrival relative to the event's earliest arrival (µs)
    double speed;  // mm/µs for this event
};

}  // namespace

CalibrationResult calibrate(const SensorLayout& initial, const std::vector<ReferenceEvent>& events,
                            double speed_mm_per_us, const CalibrationOptions& options) {
    initial.validate();
    if (!(speed_mm_per_us > 0.0) || !(options.timing_sigma_us > 0.0)) {
        throw std::invalid_argument("invalid speed of sound or timing sigma");
    }
    const double c = speed_mm_per_us;
    const std::size_t n_sensors = initial.positions.size();

    std::vector<Sample> samples;
    std::vector<Point2> event_positions;
    for (const ReferenceEvent& event : events) {
        if (event.arrivals.arrival_us.size() != n_sensors) {
            throw std::invalid_argument("reference event has the wrong number of channels");
        }
        if (!std::isfinite(event.speed_mm_per_us) || event.speed_mm_per_us < 0.0) {
            throw std::invalid_argument("reference event has an invalid speed of sound");
        }
        const double event_speed = event.speed_mm_per_us > 0.0 ? event.speed_mm_per_us : c;
        double earliest = std::numeric_limits<double>::infinity();
        int triggered = 0;
        for (const auto& t : event.arrivals.arrival_us) {
            if (t && std::isfinite(*t)) {
                earliest = std::min(earliest, *t);
                ++triggered;
            }
        }
        if (triggered < 3) {
            continue;
        }
        const std::size_t index = event_positions.size();
        event_positions.push_back(event.true_position);
        for (std::size_t ch = 0; ch < n_sensors; ++ch) {
            const auto& t = event.arrivals.arrival_us[ch];
            if (t && std::isfinite(*t)) {
                samples.push_back({index, ch, *t - earliest, event_speed});
            }
        }
    }

    const std::size_t n_events = event_positions.size();
    const std::size_t n_params = 3 * n_sensors + n_events;
    if (samples.size() + 1 <= n_params) {
        throw std::invalid_argument("not enough reference events to calibrate " +
                                    std::to_string(n_sensors) + " sensors");
    }

    // Parameter vector: [x0, y0, ..., x_{n-1}, y_{n-1}, d0..d_{n-1}, t0_0..t0_{k-1}]
    Eigen::VectorXd p(static_cast<Eigen::Index>(n_params));
    for (std::size_t s = 0; s < n_sensors; ++s) {
        p(static_cast<Eigen::Index>(2 * s)) = initial.positions[s].x_mm;
        p(static_cast<Eigen::Index>(2 * s + 1)) = initial.positions[s].y_mm;
        p(static_cast<Eigen::Index>(2 * n_sensors + s)) = initial.channel_delay_us[s];
    }
    // Remove any common delay so the start satisfies the zero-mean constraint.
    const double mean_delay = p.segment(static_cast<Eigen::Index>(2 * n_sensors),
                                        static_cast<Eigen::Index>(n_sensors)).mean();
    p.segment(static_cast<Eigen::Index>(2 * n_sensors), static_cast<Eigen::Index>(n_sensors))
        .array() -= mean_delay;
    for (std::size_t k = 0; k < n_events; ++k) {
        p(static_cast<Eigen::Index>(3 * n_sensors + k)) = 0.0;
    }

    const auto rows = static_cast<Eigen::Index>(samples.size() + 1);
    const auto cols = static_cast<Eigen::Index>(n_params);
    const double gauge_weight = 1e3;
    Eigen::MatrixXd jac(rows, cols);
    Eigen::VectorXd res(rows);

    auto evaluate = [&](const Eigen::VectorXd& q, bool with_jacobian) {
        if (with_jacobian) {
            jac.setZero();
        }
        for (std::size_t r = 0; r < samples.size(); ++r) {
            const Sample& smp = samples[r];
            const auto ix = static_cast<Eigen::Index>(2 * smp.channel);
            const auto id = static_cast<Eigen::Index>(2 * n_sensors + smp.channel);
            const auto it = static_cast<Eigen::Index>(3 * n_sensors + smp.event);
            const Point2& e = event_positions[smp.event];
            const double dx = e.x_mm - q(ix);
            const double dy = e.y_mm - q(ix + 1);
            const double d = std::max(std::hypot(dx, dy), 1e-9);
            const auto row = static_cast<Eigen::Index>(r);
            const double v = smp.speed;
            res(row) = smp.tau - q(it) - d / v - q(id);
            if (with_jacobian) {
                // d(res)/d(sensor x) = +dx / (d v)  since d depends on (e - s).
                jac(row, ix) = dx / (d * v);
                jac(row, ix + 1) = dy / (d * v);
                jac(row, id) = -1.0;
                jac(row, it) = -1.0;
            }
        }
        const Eigen::Index g = rows - 1;
        double sum_delays = 0.0;
        for (std::size_t s = 0; s < n_sensors; ++s) {
            sum_delays += q(static_cast<Eigen::Index>(2 * n_sensors + s));
            if (with_jacobian) {
                jac(g, static_cast<Eigen::Index>(2 * n_sensors + s)) = gauge_weight;
            }
        }
        res(g) = gauge_weight * sum_delays;
        return res.squaredNorm();
    };

    CalibrationResult result;
    result.events_used = static_cast<int>(n_events);
    double current = evaluate(p, true);
    for (int iter = 1; iter <= options.max_iterations; ++iter) {
        result.iterations = iter;
        const Eigen::VectorXd step =
            -(jac.transpose() * jac).ldlt().solve(jac.transpose() * res);
        if (!step.allFinite()) {
            break;
        }
        double scale = 1.0;
        Eigen::VectorXd candidate = p + step;
        double candidate_cost = evaluate(candidate, false);
        while (candidate_cost > current && scale > 1e-6) {
            scale *= 0.5;
            candidate = p + scale * step;
            candidate_cost = evaluate(candidate, false);
        }
        p = candidate;
        const double moved = scale * step.head(static_cast<Eigen::Index>(3 * n_sensors))
                                         .cwiseAbs()
                                         .maxCoeff();
        current = evaluate(p, true);
        if (moved < 1e-9) {
            result.converged = true;
            break;
        }
    }

    result.layout.positions.resize(n_sensors);
    result.layout.channel_delay_us.resize(n_sensors);
    for (std::size_t s = 0; s < n_sensors; ++s) {
        result.layout.positions[s] = {p(static_cast<Eigen::Index>(2 * s)),
                                      p(static_cast<Eigen::Index>(2 * s + 1))};
        result.layout.channel_delay_us[s] = p(static_cast<Eigen::Index>(2 * n_sensors + s));
    }
    result.residual_rms_us =
        std::sqrt((res.head(rows - 1).squaredNorm()) / static_cast<double>(samples.size()));

    const Eigen::MatrixXd info = jac.transpose() * jac;
    Eigen::FullPivLU<Eigen::MatrixXd> lu(info);
    if (lu.isInvertible()) {
        const Eigen::MatrixXd cov =
            options.timing_sigma_us * options.timing_sigma_us * lu.inverse();
        for (std::size_t s = 0; s < n_sensors; ++s) {
            const auto i = static_cast<Eigen::Index>(2 * s);
            const Eigen::Matrix2d block = cov.block<2, 2>(i, i);
            const double lmax = Eigen::SelfAdjointEigenSolver<Eigen::Matrix2d>(block).eigenvalues()(1);
            result.position_sigma_mm.push_back(std::sqrt(std::max(0.0, lmax)));
            const auto d = static_cast<Eigen::Index>(2 * n_sensors + s);
            result.delay_sigma_us.push_back(std::sqrt(std::max(0.0, cov(d, d))));
        }
    } else {
        result.converged = false;  // parameters not determined by these events
    }
    return result;
}

}  // namespace est::locate
