#include "pages/at_log/at_log_model.hpp"

#include <algorithm>
#include <utility>

namespace {

char ascii_lower(char value)
{
    return value >= 'A' && value <= 'Z' ? static_cast<char>(value + ('a' - 'A')) : value;
}

bool ascii_space(char value)
{
    return value == ' ' || value == '\t' || value == '\r' || value == '\n' || value == '\f' || value == '\v';
}

std::string trimmed(std::string value)
{
    const auto first = std::find_if_not(value.begin(), value.end(), ascii_space);
    const auto last  = std::find_if_not(value.rbegin(), value.rend(), ascii_space).base();
    return first < last ? std::string(first, last) : std::string{};
}

bool contains(const std::string &value, const std::string &folded_query)
{
    return std::search(value.begin(), value.end(), folded_query.begin(), folded_query.end(),
                       [](char character, char needle) { return ascii_lower(character) == needle; }) != value.end();
}

bool same_entry(const CellularAtLogEntry &left, const CellularAtLogEntry &right)
{
    return left.id == right.id && left.timestamp == right.timestamp && left.command == right.command &&
           left.response == right.response && left.error == right.error;
}

}  // namespace

const std::string &AtLogModel::query() const noexcept
{
    return query_;
}

bool AtLogModel::set_query(std::string query)
{
    query = trimmed(std::move(query));
    if (query_ == query) return false;
    query_        = std::move(query);
    folded_query_ = query_;
    std::transform(folded_query_.begin(), folded_query_.end(), folded_query_.begin(), ascii_lower);
    page_index_ = 0;
    browsing_anchor_.reset();
    filter();
    refresh_visible();
    return true;
}

bool AtLogModel::update(const std::vector<CellularAtLogEntry> &entries)
{
    if (entries_.size() == entries.size() && std::equal(entries_.begin(), entries_.end(), entries.begin(), same_entry))
        return false;

    entries_ = entries;
    filter();

    // Keep the transaction being inspected on the same visible page when a
    // background query appends records or retention removes old transactions.
    // Fixed page boundaries ensure Previous/Next still visit every transaction.
    if (browsing_anchor_) {
        const auto found = std::find_if(matches_.begin(), matches_.end(),
                                        [this](std::size_t index) { return entries_[index].id == *browsing_anchor_; });
        if (found != matches_.end())
            page_index_ = static_cast<std::size_t>(found - matches_.begin()) / page_size;
        else
            browsing_anchor_.reset();
    }
    refresh_visible();
    if (page_index_ == 0)
        browsing_anchor_.reset();
    else if (!browsing_anchor_)
        browsing_anchor_ = visible_.front().id;
    return true;
}

std::size_t AtLogModel::match_count() const noexcept
{
    return matches_.size();
}

std::size_t AtLogModel::total_count() const noexcept
{
    return entries_.size();
}

std::size_t AtLogModel::page_index() const noexcept
{
    return page_index_;
}

std::size_t AtLogModel::page_count() const noexcept
{
    return matches_.size() / page_size + (matches_.size() % page_size != 0 ? 1 : 0);
}

const std::vector<CellularAtLogEntry> &AtLogModel::visible_entries() const noexcept
{
    return visible_;
}

bool AtLogModel::previous_page()
{
    if (page_index_ == 0) return false;
    --page_index_;
    refresh_visible();
    browsing_anchor_ = page_index_ == 0 ? std::nullopt : std::make_optional(visible_.front().id);
    return true;
}

bool AtLogModel::next_page()
{
    if (page_index_ + 1 >= page_count()) return false;
    ++page_index_;
    refresh_visible();
    browsing_anchor_ = visible_.front().id;
    return true;
}

void AtLogModel::filter()
{
    matches_.clear();
    for (std::size_t index = entries_.size(); index > 0; --index) {
        const auto &entry = entries_[index - 1];
        if (folded_query_.empty() || contains(entry.command, folded_query_) ||
            contains(entry.response, folded_query_) || contains(entry.error, folded_query_))
            matches_.push_back(index - 1);
    }
}

void AtLogModel::refresh_visible()
{
    const auto pages = page_count();
    page_index_      = pages == 0 ? 0 : std::min(page_index_, pages - 1);
    visible_.clear();
    const auto first = page_index_ * page_size;
    const auto end   = std::min(first + page_size, matches_.size());
    for (auto index = first; index < end; ++index) visible_.push_back(entries_[matches_[index]]);
}
