#include "pages/cellular/cellular_view_model.hpp"

#include <limits>
#include <utility>

CellularViewModel::CellularViewModel(CellularConfig config)
    : model_(std::move(config)), last_revision_(model_.revision()), last_activity_tick_(lv_tick_get())
{
    at_log_.update(model_.state().at_log);
}

const CellularState &CellularViewModel::state() const noexcept
{
    return model_.state();
}

lv_subject_t *CellularViewModel::revision_subject() noexcept
{
    return revision_.get();
}

lv_subject_t *CellularViewModel::navigation_subject() noexcept
{
    return navigation_.get();
}

CellularTab CellularViewModel::selected_tab() const noexcept
{
    return static_cast<CellularTab>(navigation_.value());
}

AtLogViewModel &CellularViewModel::at_log_view_model() noexcept
{
    return at_log_;
}

void CellularViewModel::select_tab(CellularTab tab) noexcept
{
    const auto value = static_cast<int>(tab);
    if (value < static_cast<int>(CellularTab::Overview) || value > static_cast<int>(CellularTab::AtLogs)) return;
    if (navigation_.value() != value) navigation_.set(value);
}

bool CellularViewModel::refresh()
{
    return execute(CellularCommand::Refresh);
}

bool CellularViewModel::poll()
{
    const bool was_busy = model_.state().busy;
    model_.poll();
    // Count the idle interval from completion, including user commands. A slow
    // modem read must leave time to interact before another background read.
    if (was_busy && !model_.state().busy) last_activity_tick_ = lv_tick_get();
    // Keep user errors visible until the next explicit command. A disconnected
    // module is retried through Refresh instead of repeatedly opening its UART.
    if (!model_.state().busy && model_.state().connected && model_.state().error.empty() &&
        lv_tick_elaps(last_activity_tick_) >= 5000) {
        if (model_.execute(CellularCommand::CheckSignal)) last_activity_tick_ = lv_tick_get();
    }
    return publish_if_changed();
}

bool CellularViewModel::execute(CellularCommand command, const CellularFields &fields)
{
    const bool accepted = model_.execute(command, fields);
    if (accepted && (command == CellularCommand::Refresh || command == CellularCommand::CheckNetwork ||
                     command == CellularCommand::CheckSignal))
        last_activity_tick_ = lv_tick_get();
    publish_if_changed();
    return accepted;
}

bool CellularViewModel::publish_if_changed() noexcept
{
    if (last_revision_ == model_.revision()) return false;
    last_revision_ = model_.revision();
    at_log_.update(model_.state().at_log);
    const auto next = revision_.value() == std::numeric_limits<std::int32_t>::max() ? 0 : revision_.value() + 1;
    revision_.set(next);
    return true;
}
