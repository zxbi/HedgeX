#include "pricing/BinomialTree.hpp"
#include <cmath>
#include <algorithm>
using namespace std;

namespace pricing {

    BinomialTree::BinomialTree(double S0, double r, double sigma, int steps)
        : S0_(S0), r_(r), sigma_(sigma), N_(steps) {}

    /*
    * Build recombining tree values at maturity and perform backward induction.
    * For American options, allow early exercise at each node.
    */
    double BinomialTree::price(const OptionSpecification& opt, bool american) const {
        int N = N_;
        double dt = opt.expiration_time / N_;
        double u = exp(sigma_ * sqrt(dt));
        double d = 1.0 / u;
        double disc = exp(-r_ * dt);
        double p = (exp(r_ * dt) - d) / (u - d);

        // Option values at maturity
        vector<double> vals(N + 1);
        for (int i = 0; i <= N; ++i) {
            double ST = S0_ * pow(u, N - i) * pow(d, i);
            if (opt.type == core::OptionType::Call) vals[i] = max(0.0, ST - opt.strike);
            else vals[i] = max(0.0, opt.strike - ST);
        }

        // Backward induction
        for (int step = N - 1; step >= 0; step--) {
            for (int i = 0; i <= step; ++i) {
                double cont = disc * (p * vals[i] + (1.0 - p) * vals[i + 1]);
                if (american) {
                    double ST = S0_ * pow(u, step - i) * pow(d, i);
                    double exercise = 0.0;
                    if (opt.type == core::OptionType::Call) exercise = max(0.0, ST - opt.strike);
                    else exercise = max(0.0, opt.strike - ST);
                    vals[i] = max(cont, exercise);
                } 
                
                else {
                    vals[i] = cont;
                }
            }
        }
        return vals[0];
    }

    /*
    * Delta approximation from first upward and downward nodes:
    * Delta = (V_up - V_down) / (S*u - S*d)
    *
    * Note: avoid creating unused locals to satisfy -Werror.
    */
    double BinomialTree::delta(const OptionSpecification& opt, bool american) const {
        if (N_ < 1) return 0.0;
        int N = N_;
        double dt = opt.expiration_time / N_;
        double u = exp(sigma_ * sqrt(dt));
        double d = 1.0 / u;
        double p = (exp(r_ * dt) - d) / (u - d);

        vector<double> V(N + 1);
        for (int i = 0; i <= N; ++i) {
            double ST = S0_ * pow(u, N - i) * pow(d, i);
            if (opt.type == core::OptionType::Call) {
                V[i] = max(0.0, ST - opt.strike);
            } else {
                V[i] = max(0.0, opt.strike - ST);
            }
        }

        for (int step = N - 1; step >= 1; --step) {
            for (int i = 0; i <= step; ++i) {
                V[i] = exp(-r_ * dt) * (p * V[i] + (1.0 - p) * V[i + 1]);
                if (american) {
                    double S_t = S0_ * pow(u, step - i) * pow(d, i);
                    double exercise = (opt.type == core::OptionType::Call) ? max(0.0, S_t - opt.strike) : max(0.0, opt.strike - S_t);
                    V[i] = max(V[i], exercise);
                }
            }
        }

        double V_up = V[0];
        double V_down = V[1];

        double S_up = S0_ * u;
        double S_down = S0_ * d;

        return (V_up - V_down) / (S_up - S_down);
    }

    double BinomialTree::gamma(const OptionSpecification& /*opt*/, bool /*american*/) const {
        return 0.0;
    }
} 