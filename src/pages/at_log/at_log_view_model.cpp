#include "pages/at_log/at_log_view_model.hpp"

#include <limits>
#include <utility>

const std::string &AtLogViewModel::query() const noexcept
{
    return model_.query();
}

void AtLogViewModel::set_query(std::string query)
{
    if (model_.set_query(std::move(query))) publish();
}

void AtLogViewModel::update(const std::vector<CellularAtLogEntry> &entries)
{
    if (model_.update(entries)) publish();
}

std::size_t AtLogViewModel::match_count() const noexcept
{
    return model_.match_count();
}

std::size_t AtLogViewModel::total_count() const noexcept
{
    return model_.total_count();
}

std::size_t AtLogViewModel::page_index() const noexcept
{
    return model_.page_index();
}

std::size_t AtLogViewModel::page_count() const noexcept
{
    return model_.page_count();
}

const std::vector<CellularAtLogEntry> &AtLogViewModel::visible_entries() const noexcept
{
    return model_.visible_entries();
}

bool AtLogViewModel::previous_page()
{
    if (!model_.previous_page()) return false;
    publish();
    return true;
}

bool AtLogViewModel::next_page()
{
    if (!model_.next_page()) return false;
    publish();
    return true;
}

lv_subject_t *AtLogViewModel::revision_subject() noexcept
{
    return revision_.get();
}

void AtLogViewModel::publish()
{
    const auto next = revision_.value() == std::numeric_limits<std::int32_t>::max() ? 0 : revision_.value() + 1;
    revision_.set(next);
}
