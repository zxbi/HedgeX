#ifndef SYSTEM_LOGGER_HPP
#define SYSTEM_LOGGER_HPP

#include "events/EventListener.hpp"
#include "events/Event.hpp"
#include "util/CSVWriter.hpp"
#include "portfolio/Portfolio.hpp"
#include <string>

namespace util {
    class SystemLogger : public events::EventListener {
    public:
        SystemLogger(const std::string& output_dir, const portfolio::Portfolio& portfolio);
        ~SystemLogger() override = default;

        void on_event(const events::Event* event) override;
        
        // Write remaining buffered data
        void flush();
        
        // Triggers the python plotting script to draw PnL, Greeks, and Tenor positions
        void plot_results() const;

    private:
        const portfolio::Portfolio& portfolio_;
        std::string output_dir_;
        CSVWriter trades_csv_;
        CSVWriter orders_csv_;
        CSVWriter pnl_csv_;
        CSVWriter greeks_csv_;
        CSVWriter positions_csv_;
        
        double last_pnl_log_time_ = 0.0;
        double pnl_log_interval_ = 10000.0; // Lowered to 0.01 seconds (10k us) for mini backtest
    };
}

#endif