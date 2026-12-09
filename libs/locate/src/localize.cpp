#include "est/locate/localize.hpp"

#include <Eigen/Dense>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace est::locate {
namespace {

constexpr double kChiSquare2Dof95 = 5.991464547107979;

struct Observation {
    double sx, sy;  // sensor position (mm)
    double tau;     // arrival minus channel delay, relative to the earliest (µs)
};

double cost(const std::vector<Observation>& obs, const Eigen::Vector3d& p, double c) {
    double sum = 0.0;
    for (const Observation& o : obs) {
        const double r = o.tau - p[2] - std::hypot(p[0] - o.sx, p[1] - o.sy) / c;
        sum += r * r;
    }
    return sum;
}

Eigen::Vector3d initial_guess(const std::vector<Observation>& obs, double c) {
    // Earliest channel is the reference: tau_ref == 0 after normalisation.
    const auto ref_it = std::min_element(obs.begin(), obs.end(),
                                         [](const auto& a, const auto& b) { return a.tau < b.tau; });
    const Observation& ref = *ref_it;
    if (obs.size() >= 4) {
        // Differences of squared-range equations are linear in (x, y, t0):
        // -2x(sx_i - sx_r) - 2y(sy_i - sy_r) + 2c^2 (tau_i - tau_r) t0
        //     = c^2 (tau_i^2 - tau_r^2) - (|s_i|^2 - |s_r|^2)
        Eigen::MatrixXd a(static_cast<Eigen::Index>(obs.size() - 1), 3);
        Eigen::VectorXd b(static_cast<Eigen::Index>(obs.size() - 1));
        Eigen::Index row = 0;
        const double c2 = c * c;
        for (const Observation& o : obs) {
            if (&o == &ref) {
                continue;
            }
            a(row, 0) = -2.0 * (o.sx - ref.sx);
            a(row, 1) = -2.0 * (o.sy - ref.sy);
            a(row, 2) = 2.0 * c2 * (o.tau - ref.tau);
            b(row) = c2 * (o.tau * o.tau - ref.tau * ref.tau) -
                     (o.sx * o.sx + o.sy * o.sy - ref.sx * ref.sx - ref.sy * ref.sy);
            ++row;
        }
        const Eigen::Vector3d solution = a.colPivHouseholderQr().solve(b);
        if (solution.allFinite()) {
            return solution;
        }
    }
    // Three channels (or a degenerate system): start between the centroid and the
    // earliest sensor, with the matching emission time.
    double cx = 0.0;
    double cy = 0.0;
    for (const Observation& o : obs) {
        cx += o.sx;
        cy += o.sy;
    }
    cx /= static_cast<double>(obs.size());
    cy /= static_cast<double>(obs.size());
    const double gx = 0.7 * cx + 0.3 * ref.sx;
    const double gy = 0.7 * cy + 0.3 * ref.sy;
    return {gx, gy, ref.tau - std::hypot(gx - ref.sx, gy - ref.sy) / c};
}

struct Solve {
    Eigen::Vector3d p = Eigen::Vector3d::Zero();
    double cost = std::numeric_limits<double>::infinity();
    bool converged = false;
    int iterations = 0;
};

/// Least-squares emission time for a fixed position: mean of (tau_i - d_i / c).
Eigen::Vector3d with_best_t0(const std::vector<Observation>& obs, double x, double y, double c) {
    double sum = 0.0;
    for (const Observation& o : obs) {
        sum += o.tau - std::hypot(x - o.sx, y - o.sy) / c;
    }
    return {x, y, sum / static_cast<double>(obs.size())};
}

/// Best point of a coarse grid over the sensor frame (plus margin). Independent of the
/// closed-form start, which is ill-conditioned near the centre of symmetric layouts.
Eigen::Vector3d grid_start(const std::vector<Observation>& obs, double c, double margin_mm) {
    double min_x = obs[0].sx, max_x = obs[0].sx, min_y = obs[0].sy, max_y = obs[0].sy;
    for (const Observation& o : obs) {
        min_x = std::min(min_x, o.sx);
        max_x = std::max(max_x, o.sx);
        min_y = std::min(min_y, o.sy);
        max_y = std::max(max_y, o.sy);
    }
    min_x -= margin_mm;
    max_x += margin_mm;
    min_y -= margin_mm;
    max_y += margin_mm;
    constexpr int kSteps = 24;
    Eigen::Vector3d best = with_best_t0(obs, 0.5 * (min_x + max_x), 0.5 * (min_y + max_y), c);
    double best_cost = cost(obs, best, c);
    for (int i = 0; i <= kSteps; ++i) {
        for (int j = 0; j <= kSteps; ++j) {
            const double x = min_x + (max_x - min_x) * i / kSteps;
            const double y = min_y + (max_y - min_y) * j / kSteps;
            const Eigen::Vector3d q = with_best_t0(obs, x, y, c);
            const double q_cost = cost(obs, q, c);
            if (q_cost < best_cost) {
                best = q;
                best_cost = q_cost;
            }
        }
    }
    return best;
}

/// Gauss-Newton with step halving. Converged when a step moves less than 1 nm, or when
/// no fraction of the Gauss-Newton (descent) direction lowers the cost any more, i.e.
/// the point is stationary to machine precision.
Solve gauss_newton(const std::vector<Observation>& obs, double c, Eigen::Vector3d p,
                   int max_iterations) {
    Solve s;
    const auto n = static_cast<Eigen::Index>(obs.size());
    Eigen::MatrixXd jac(n, 3);
    Eigen::VectorXd res(n);
    double current = cost(obs, p, c);
    for (int iter = 1; iter <= max_iterations; ++iter) {
        s.iterations = iter;
        for (Eigen::Index i = 0; i < n; ++i) {
            const Observation& o = obs[static_cast<std::size_t>(i)];
            const double d = std::max(std::hypot(p[0] - o.sx, p[1] - o.sy), 1e-9);
            res(i) = o.tau - p[2] - d / c;
            jac(i, 0) = -(p[0] - o.sx) / (d * c);
            jac(i, 1) = -(p[1] - o.sy) / (d * c);
            jac(i, 2) = -1.0;
        }
        const Eigen::Vector3d step = -(jac.transpose() * jac).ldlt().solve(jac.transpose() * res);
        if (!step.allFinite()) {
            break;
        }
        double scale = 1.0;
        Eigen::Vector3d candidate = p + step;
        double candidate_cost = cost(obs, candidate, c);
        while (!(candidate_cost <= current) && scale > 1e-6) {
            scale *= 0.5;
            candidate = p + scale * step;
            candidate_cost = cost(obs, candidate, c);
        }
        if (!(candidate_cost <= current)) {
            s.converged = true;  // stationary to machine precision; keep p
            break;
        }
        const double moved_mm = scale * std::hypot(step[0], step[1]);
        p = candidate;
        current = candidate_cost;
        if (moved_mm < 1e-9) {
            s.converged = true;
            break;
        }
    }
    s.p = p;
    s.cost = current;
    s.converged = s.converged && p.allFinite();
    return s;
}

}  // namespace

std::string_view to_string(LocalizationStatus status) noexcept {
    switch (status) {
        case LocalizationStatus::Ok: return "OK";
        case LocalizationStatus::TooFewChannels: return "TOO_FEW_CHANNELS";
        case LocalizationStatus::DidNotConverge: return "DID_NOT_CONVERGE";
        case LocalizationStatus::ResidualTooLarge: return "RESIDUAL_TOO_LARGE";
        case LocalizationStatus::OutsideSensorArea: return "OUTSIDE_SENSOR_AREA";
    }
    return "INVALID";
}

LocalizationResult localize(const SensorLayout& layout, const ArrivalSet& arrivals,
                            double speed_mm_per_us, const LocalizationOptions& options) {
    layout.validate();
    if (arrivals.arrival_us.size() != layout.positions.size()) {
        throw std::invalid_argument("arrival set must have one entry per sensor");
    }
    if (!(speed_mm_per_us > 0.0) || !std::isfinite(speed_mm_per_us) ||
        !(options.timing_sigma_us > 0.0) || options.max_iterations < 1 ||
        !(options.model_sigma_mm >= 0.0) || !std::isfinite(options.model_sigma_mm)) {
        throw std::invalid_argument("invalid speed of sound or localization options");
    }
    const double c = speed_mm_per_us;

    LocalizationResult result;
    std::vector<Observation> obs;
    double earliest = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < layout.positions.size(); ++i) {
        const auto& t = arrivals.arrival_us[i];
        if (t && std::isfinite(*t)) {
            const double tau = *t - layout.channel_delay_us[i];
            obs.push_back({layout.positions[i].x_mm, layout.positions[i].y_mm, tau});
            earliest = std::min(earliest, tau);
        }
    }
    result.channels_used = static_cast<int>(obs.size());
    if (obs.size() < 3) {
        result.status = LocalizationStatus::TooFewChannels;
        return result;
    }
    for (Observation& o : obs) {
        o.tau -= earliest;  // keeps numbers small; t0 becomes relative to the first arrival
    }

    // Several starts; the lowest converged cost wins. The closed-form start is exact
    // without noise but can be far off near the centre of a symmetric layout.
    const Eigen::Vector3d starts[] = {initial_guess(obs, c),
                                      grid_start(obs, c, options.max_outside_frame_mm)};
    Solve best;
    for (const Eigen::Vector3d& start : starts) {
        if (!start.allFinite()) {
            continue;
        }
        const Solve s = gauss_newton(obs, c, start, options.max_iterations);
        result.iterations += s.iterations;
        if (s.converged && (!best.converged || s.cost < best.cost)) {
            best = s;
        } else if (!best.converged && s.cost < best.cost) {
            best = s;  // keep the better failure for diagnostics
        }
    }
    const Eigen::Vector3d p = best.p;
    const double current = best.cost;
    const bool converged = best.converged;
    const auto n = static_cast<Eigen::Index>(obs.size());
    Eigen::MatrixXd jac(n, 3);

    result.position = {p[0], p[1]};
    result.emission_time_us = p[2] + earliest;
    result.residual_rms_us = std::sqrt(current / static_cast<double>(n));

    // Jacobian at the solution for the covariance.
    for (Eigen::Index i = 0; i < n; ++i) {
        const Observation& o = obs[static_cast<std::size_t>(i)];
        const double d = std::max(std::hypot(p[0] - o.sx, p[1] - o.sy), 1e-9);
        jac(i, 0) = -(p[0] - o.sx) / (d * c);
        jac(i, 1) = -(p[1] - o.sy) / (d * c);
        jac(i, 2) = -1.0;
    }
    const Eigen::Matrix3d info = jac.transpose() * jac;
    Eigen::FullPivLU<Eigen::Matrix3d> lu(info);
    if (!converged || !p.allFinite() || !lu.isInvertible()) {
        result.status = LocalizationStatus::DidNotConverge;
        return result;
    }
    const Eigen::Matrix3d cov =
        options.timing_sigma_us * options.timing_sigma_us * lu.inverse();
    const double model_var = options.model_sigma_mm * options.model_sigma_mm;
    Eigen::Matrix2d cov2 = cov.topLeftCorner<2, 2>();
    cov2(0, 0) += model_var;
    cov2(1, 1) += model_var;
    result.cov_xx = cov2(0, 0);
    result.cov_xy = cov2(0, 1);
    result.cov_yy = cov2(1, 1);
    const double lambda_max = Eigen::SelfAdjointEigenSolver<Eigen::Matrix2d>(cov2).eigenvalues()(1);
    result.uncertainty_95_mm = std::sqrt(kChiSquare2Dof95 * std::max(0.0, lambda_max));

    if (obs.size() >= 4 && result.residual_rms_us > options.max_residual_rms_us) {
        result.status = LocalizationStatus::ResidualTooLarge;
        return result;
    }
    double min_x = obs[0].sx, max_x = obs[0].sx, min_y = obs[0].sy, max_y = obs[0].sy;
    for (const Observation& o : obs) {
        min_x = std::min(min_x, o.sx);
        max_x = std::max(max_x, o.sx);
        min_y = std::min(min_y, o.sy);
        max_y = std::max(max_y, o.sy);
    }
    const double m = options.max_outside_frame_mm;
    if (p[0] < min_x - m || p[0] > max_x + m || p[1] < min_y - m || p[1] > max_y + m) {
        result.status = LocalizationStatus::OutsideSensorArea;
        return result;
    }
    result.status = LocalizationStatus::Ok;
    return result;
}

}  // namespace est::locate
