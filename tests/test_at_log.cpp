#include "pages/at_log/at_log_model.hpp"
#include "pages/at_log/at_log_view_model.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace {

CellularAtLogEntry entry(std::uint64_t id, std::string command, std::string response, std::string error = {})
{
    return CellularAtLogEntry{id, "10:42:00", std::move(command), std::move(response), std::move(error)};
}

std::vector<CellularAtLogEntry> numbered_entries(std::uint64_t count)
{
    std::vector<CellularAtLogEntry> entries;
    for (std::uint64_t id = 1; id <= count; ++id)
        entries.push_back(entry(id, "AT+CESQ", "+CESQ: " + std::to_string(id) + "\r\nOK\r\n"));
    return entries;
}

void test_search_complete_transactions()
{
    AtLogModel model;
    assert(model.query().empty());
    assert(model.total_count() == 0 && model.match_count() == 0 && model.page_count() == 0);
    assert(model.page_index() == 0 && model.visible_entries().empty());
    assert(!model.previous_page() && !model.next_page() && !model.update({}));

    const std::string response = "\r\n+CEREG: 5,1,\"0901\",\"020B0780\",7\r\n\r\nOK\r\n";
    const std::vector<CellularAtLogEntry> entries{
        entry(1, "AT+CEREG?", response),
        entry(2, "AT+CGMR", "mfw_nrf91x1_2.0.2\r\nOK\r\n"),
        entry(3, "AT+CESQ", "", "Modem response timed out"),
        entry(4, "AT+CGSN", "359762081234567\r\nOK\r\n"),
    };
    assert(model.update(entries));
    assert(!model.update(entries));
    assert(model.total_count() == 4 && model.match_count() == 4);
    assert(model.page_count() == 1 && model.visible_entries().front().id == 4);
    assert(model.visible_entries().back().response == response);

    assert(model.set_query(" \tAt+cErEg?\r\n"));
    assert(model.query() == "At+cErEg?");
    assert(!model.set_query("  At+cErEg?  "));
    assert(model.match_count() == 1 && model.total_count() == 4);
    assert(model.visible_entries().front().id == 1 && model.visible_entries().front().response == response);

    assert(model.set_query("020b0780"));
    assert(model.match_count() == 1 && model.visible_entries().front().id == 1);
    assert(model.set_query("MFW_NRF91X1"));
    assert(model.match_count() == 1 && model.visible_entries().front().id == 2);
    assert(model.set_query("7\r\n\r\nOK"));
    assert(model.match_count() == 1 && model.visible_entries().front().response == response);
    assert(model.set_query("TIMED OUT"));
    assert(model.match_count() == 1 && model.visible_entries().front().error == entries[2].error);

    assert(model.set_query("not in this log"));
    assert(model.match_count() == 0 && model.page_count() == 0 && model.page_index() == 0);
    assert(model.visible_entries().empty() && !model.next_page() && !model.previous_page());
    assert(model.set_query(" \t\r\n\f\v"));
    assert(model.query().empty() && model.match_count() == 4);
}

void test_pagination_and_updates()
{
    AtLogModel model;
    auto entries = numbered_entries(25);
    assert(model.update(entries));
    assert(model.page_count() == 3 && model.page_index() == 0);
    assert(model.visible_entries().size() == AtLogModel::page_size);
    assert(model.visible_entries().front().id == 25 && model.visible_entries().back().id == 16);
    assert(!model.previous_page());

    assert(model.next_page());
    assert(model.page_index() == 1);
    assert(model.visible_entries().front().id == 15 && model.visible_entries().back().id == 6);
    assert(model.next_page());
    assert(model.page_index() == 2 && model.visible_entries().size() == 5);
    assert(model.visible_entries().front().id == 5 && model.visible_entries().back().id == 1);
    assert(!model.next_page());
    assert(model.previous_page() && model.visible_entries().front().id == 15);

    // Keep the inspected transaction in view even when enough new records arrive
    // to move its original page to another index.
    entries = numbered_entries(37);
    assert(model.update(entries));
    assert(model.page_index() == 2 && model.page_count() == 4);
    assert(std::any_of(model.visible_entries().begin(), model.visible_entries().end(),
                       [](const CellularAtLogEntry &item) { return item.id == 15; }));
    assert(model.visible_entries().size() == AtLogModel::page_size);
    // Repeated single-record updates keep the original browsing anchor, rather
    // than replacing it with each new page header and drifting toward new data.
    for (std::uint64_t count = 38; count <= 48; ++count) {
        entries = numbered_entries(count);
        assert(model.update(entries));
        assert(std::any_of(model.visible_entries().begin(), model.visible_entries().end(),
                           [](const CellularAtLogEntry &item) { return item.id == 15; }));
    }
    assert(model.next_page() && model.visible_entries().back().id == 1);
    assert(!model.next_page());

    assert(model.set_query("CESQ"));
    assert(model.page_index() == 0 && model.visible_entries().front().id == 48);
    entries.push_back(entry(49, "AT+CESQ", "new result\r\nOK\r\n"));
    assert(model.update(entries));
    assert(model.page_index() == 0 && model.visible_entries().front().id == 49);

    assert(model.next_page() && model.next_page() && model.next_page() && model.next_page());
    entries.erase(entries.begin(), entries.begin() + 46);
    assert(model.update(entries));
    assert(model.page_index() == 0 && model.page_count() == 1 && model.visible_entries().size() == 3);

    // Clearing data resets pagination but keeps the user's search text.
    assert(model.update({}));
    assert(model.query() == "CESQ" && model.total_count() == 0 && model.page_index() == 0);
    assert(model.page_count() == 0 && model.visible_entries().empty());
    assert(!model.update({}));
    assert(model.update(numbered_entries(20)));
    assert(model.page_count() == 2 && model.visible_entries().size() == 10);
    assert(model.next_page() && model.visible_entries().size() == 10 && !model.next_page());
}

void count_notification(lv_observer_t *observer, lv_subject_t *)
{
    ++*static_cast<int *>(lv_observer_get_user_data(observer));
}

void test_view_model_notifications()
{
    AtLogViewModel view_model;
    int notifications = 0;
    auto *observer    = lv_subject_add_observer(view_model.revision_subject(), count_notification, &notifications);
    assert(observer);
    const auto initial = notifications;

    view_model.update({});
    view_model.set_query(" \t ");
    assert(!view_model.previous_page() && !view_model.next_page());
    assert(notifications == initial);

    auto entries = numbered_entries(11);
    view_model.update(entries);
    assert(notifications == initial + 1);
    assert(view_model.total_count() == 11 && view_model.match_count() == 11 && view_model.page_count() == 2);
    view_model.update(entries);
    assert(notifications == initial + 1);
    assert(view_model.next_page() && view_model.page_index() == 1);
    assert(notifications == initial + 2 && view_model.visible_entries().front().id == 1);
    assert(!view_model.next_page() && notifications == initial + 2);
    assert(view_model.previous_page() && notifications == initial + 3);

    view_model.set_query("  CESQ  ");
    assert(view_model.query() == "CESQ" && view_model.page_index() == 0);
    assert(notifications == initial + 4);
    view_model.set_query("CESQ");
    assert(notifications == initial + 4);

    // Edits to an existing ID are still a change, including completion errors.
    entries.back().response = "updated\r\nOK\r\n";
    view_model.update(entries);
    assert(notifications == initial + 5 && view_model.visible_entries().front().response == entries.back().response);
    entries.back().error = "Read error";
    view_model.update(entries);
    assert(notifications == initial + 6);
    view_model.set_query("READ ERROR");
    assert(notifications == initial + 7 && view_model.match_count() == 1);
    view_model.update({});
    assert(notifications == initial + 8 && view_model.visible_entries().empty());

    lv_observer_remove(observer);
}

}  // namespace

int main()
{
    // The Model works before LVGL is initialized.
    test_search_complete_transactions();
    test_pagination_and_updates();
    lv_init();
    test_view_model_notifications();
    lv_deinit();
    return 0;
}
