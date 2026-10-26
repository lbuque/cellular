#include "pages/cellular/cellular_view_model.hpp"

#include <cassert>
#include <chrono>
#include <string>
#include <thread>

namespace {

void count_notification(lv_observer_t *observer, lv_subject_t *)
{
    auto *count = static_cast<int *>(lv_observer_get_user_data(observer));
    ++*count;
}

void finish_command(CellularViewModel &view_model)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (view_model.state().busy && std::chrono::steady_clock::now() < deadline) {
        view_model.poll();
        if (view_model.state().busy) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(!view_model.state().busy);
    assert(view_model.state().error.empty());
}

void test_navigation_and_notifications()
{
    CellularConfig config;
    config.demo = true;
    CellularViewModel view_model(config);
    assert(view_model.state().demo);
    assert(view_model.selected_tab() == CellularTab::Overview);

    int state_notifications      = 0;
    int navigation_notifications = 0;
    auto *state_observer =
        lv_subject_add_observer(view_model.revision_subject(), count_notification, &state_notifications);
    auto *navigation_observer =
        lv_subject_add_observer(view_model.navigation_subject(), count_notification, &navigation_notifications);
    assert(state_observer && navigation_observer);
    const int initial_state_notifications      = state_notifications;
    const int initial_navigation_notifications = navigation_notifications;

    view_model.select_tab(CellularTab::Gnss);
    assert(view_model.selected_tab() == CellularTab::Gnss);
    assert(lv_subject_get_int(view_model.navigation_subject()) == static_cast<int>(CellularTab::Gnss));
    assert(navigation_notifications == initial_navigation_notifications + 1);
    assert(state_notifications == initial_state_notifications);
    view_model.select_tab(CellularTab::Gnss);
    view_model.select_tab(static_cast<CellularTab>(-1));
    view_model.select_tab(static_cast<CellularTab>(4));
    view_model.select_tab(static_cast<CellularTab>(99));
    assert(view_model.selected_tab() == CellularTab::Gnss);
    assert(navigation_notifications == initial_navigation_notifications + 1);

    view_model.select_tab(CellularTab::AtLogs);
    assert(view_model.selected_tab() == CellularTab::AtLogs);
    assert(lv_subject_get_int(view_model.navigation_subject()) == static_cast<int>(CellularTab::AtLogs));
    assert(navigation_notifications == initial_navigation_notifications + 2);
    assert(state_notifications == initial_state_notifications);
    view_model.select_tab(CellularTab::AtLogs);
    assert(navigation_notifications == initial_navigation_notifications + 2);

    assert(!view_model.poll());
    assert(state_notifications == initial_state_notifications);
    assert(view_model.refresh());
    assert(state_notifications > initial_state_notifications);
    const int pending_notifications = state_notifications;
    finish_command(view_model);
    assert(view_model.state().connected);
    assert(view_model.state().sim_ready);
    assert(view_model.state().registered);
    assert(state_notifications > pending_notifications);
    assert(view_model.selected_tab() == CellularTab::AtLogs);
    assert(navigation_notifications == initial_navigation_notifications + 2);

    const int settled_notifications = state_notifications;
    for (int index = 0; index < 5; ++index) assert(!view_model.poll());
    assert(state_notifications == settled_notifications);

    // Validation failures are observable even when no asynchronous command starts.
    CellularFields invalid;
    invalid.apn = "invalid access point";
    assert(!view_model.execute(CellularCommand::SetApn, invalid));
    assert(!view_model.state().error.empty());
    assert(!view_model.state().busy);
    assert(state_notifications > settled_notifications);

    assert(view_model.execute(CellularCommand::StartGnss));
    finish_command(view_model);
    assert(view_model.state().gnss_running);
    assert(view_model.execute(CellularCommand::StopGnss));
    finish_command(view_model);
    assert(!view_model.state().gnss_running);

    lv_observer_remove(navigation_observer);
    lv_observer_remove(state_observer);
}

void test_form_commands()
{
    CellularConfig config;
    config.demo = true;
    CellularViewModel view_model(config);
    assert(view_model.refresh());
    finish_command(view_model);

    view_model.select_tab(CellularTab::Modem);
    assert(view_model.execute(CellularCommand::DeactivateData));
    finish_command(view_model);
    assert(!view_model.state().pdp_active);

    CellularFields fields;
    fields.apn = "cellular.view-model.test";
    assert(view_model.execute(CellularCommand::SetApn, fields));
    finish_command(view_model);
    assert(view_model.state().apn == fields.apn);
    assert(view_model.execute(CellularCommand::ActivateData));
    finish_command(view_model);
    assert(view_model.state().pdp_active);

    fields.ping_host = "example.com";
    assert(view_model.execute(CellularCommand::Ping, fields));
    finish_command(view_model);
    assert(!view_model.state().ping_result.empty());
    assert(view_model.selected_tab() == CellularTab::Modem);
}

void test_signal_monitoring()
{
    CellularConfig config;
    config.demo = true;
    CellularViewModel view_model(config);
    const auto initial_history = view_model.state().rsrp_history;
    assert(!initial_history.empty());
    assert(view_model.state().rsrp_dbm.has_value());
    assert(view_model.state().rsrq_db.has_value());

    lv_tick_inc(4999);
    assert(!view_model.poll());
    assert(view_model.state().rsrp_history == initial_history);
    lv_tick_inc(1);
    assert(view_model.poll());
    assert(view_model.state().busy);
    // Simulate a read taking longer than the interval before consuming its result.
    // It must complete once and leave the controls idle, not submit another read.
    lv_tick_inc(6000);
    finish_command(view_model);
    assert(view_model.state().rsrp_history.size() == initial_history.size() + 1);
    assert(view_model.state().rsrp_history.back() == *view_model.state().rsrp_dbm);
    assert(view_model.state().rsrp_history.back() != initial_history.back());
    assert(view_model.state().physical_cell_id.has_value());
    assert(view_model.state().earfcn.has_value());
    assert(view_model.state().lte_band.has_value());
    assert(view_model.state().cell_id != "—");

    // A slow user command also receives a full idle interval before monitoring.
    const auto sampled = view_model.state().rsrp_history;
    view_model.select_tab(CellularTab::Gnss);
    assert(view_model.state().rsrp_history == sampled);
    assert(view_model.execute(CellularCommand::Ping));
    lv_tick_inc(5000);
    finish_command(view_model);
    assert(view_model.state().rsrp_history == sampled);
    lv_tick_inc(4999);
    assert(!view_model.poll());
    assert(view_model.state().rsrp_history == sampled);
    lv_tick_inc(1);
    assert(view_model.poll());
    finish_command(view_model);
    assert(view_model.state().rsrp_history.size() == sampled.size() + 1);

    // A periodic read must not dismiss an input error the user is still correcting.
    CellularFields invalid;
    invalid.ping_host = "invalid/host";
    assert(!view_model.execute(CellularCommand::Ping, invalid));
    const auto error        = view_model.state().error;
    const auto last_history = view_model.state().rsrp_history;
    lv_tick_inc(5000);
    assert(!view_model.poll());
    assert(view_model.state().error == error);
    assert(view_model.state().rsrp_history == last_history);
}

}  // namespace

int main()
{
    lv_init();
    test_navigation_and_notifications();
    test_form_commands();
    test_signal_monitoring();
    lv_deinit();
    return 0;
}
