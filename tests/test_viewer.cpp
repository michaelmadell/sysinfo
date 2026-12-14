#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

#include "render/text_report.h"
#include "ui/viewer.h"

namespace {

using sysinfo::LineKind;
using sysinfo::ReportLine;
using sysinfo::ui::Action;
using sysinfo::ui::Key;
using sysinfo::ui::Size;
using sysinfo::ui::ViewState;
using sysinfo::ui::body_rows;
using sysinfo::ui::handle_key;
using sysinfo::ui::kFooter;
using sysinfo::ui::render_frame;
using sysinfo::ui::truncate_utf8;

std::size_t count_occurrences(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) {
        return 0;
    }
    std::size_t count = 0;
    std::size_t pos = 0;
    while ((pos = haystack.find(needle, pos)) != std::string_view::npos) {
        ++count;
        pos += needle.size();
    }
    return count;
}

TEST(ViewerTest, ScrollClampsAtEnd) {
    ViewState state;
    const Size size{80, 25};  // body_rows == 23
    constexpr std::size_t kLines = 100;

    EXPECT_EQ(body_rows(size), 23);

    EXPECT_EQ(handle_key(Key::Up, state, kLines, size), Action::None);
    EXPECT_EQ(state.top, 0u);

    EXPECT_EQ(handle_key(Key::End, state, kLines, size), Action::None);
    EXPECT_EQ(state.top, 77u);

    EXPECT_EQ(handle_key(Key::Down, state, kLines, size), Action::None);
    EXPECT_EQ(state.top, 77u);

    EXPECT_EQ(handle_key(Key::Home, state, kLines, size), Action::None);
    EXPECT_EQ(state.top, 0u);
}

TEST(ViewerTest, PageDownMovesByBodyRows) {
    ViewState state;
    const Size size{80, 25};  // body_rows == 23
    constexpr std::size_t kLines = 100;

    EXPECT_EQ(handle_key(Key::PageDown, state, kLines, size), Action::None);
    EXPECT_EQ(state.top, 23u);

    EXPECT_EQ(handle_key(Key::PageUp, state, kLines, size), Action::None);
    EXPECT_EQ(state.top, 0u);
}

TEST(ViewerTest, KeysMapToActions) {
    ViewState state;
    const Size size{80, 25};

    EXPECT_EQ(handle_key(Key::Save, state, 50, size), Action::Save);
    EXPECT_EQ(handle_key(Key::Refresh, state, 50, size), Action::Refresh);
    EXPECT_EQ(handle_key(Key::Quit, state, 50, size), Action::Quit);
    EXPECT_EQ(handle_key(Key::Down, state, 50, size), Action::None);
}

TEST(ViewerTest, TruncatesUtf8SafelyAtWidth) {
    EXPECT_EQ(truncate_utf8("K\xc3\xa4se-Modul", 3), "K\xc3\xa4s");
    EXPECT_EQ(truncate_utf8("abc", 10), "abc");
    EXPECT_EQ(truncate_utf8("K\xc3\xa4se", 2), "K\xc3\xa4");
    EXPECT_EQ(truncate_utf8("abc", 0), "");
}

TEST(ViewerTest, FrameShowsFooterLastAndNoColorWhenOff) {
    const std::vector<ReportLine> lines = {
        {LineKind::Title, "System Information"},
        {LineKind::Heading, "== CPU"},
        {LineKind::Field, "  Model: Test"},
    };
    const ViewState state;
    const Size size{40, 10};

    const std::string frame = render_frame(lines, state, size, false);
    const std::string expected_footer = truncate_utf8(kFooter, size.cols);

    ASSERT_GE(frame.size(), expected_footer.size());
    EXPECT_EQ(frame.substr(frame.size() - expected_footer.size()), expected_footer);
    EXPECT_EQ(frame.find("\x1b[1"), std::string::npos);
    EXPECT_EQ(frame.find("\x1b[7"), std::string::npos);
    EXPECT_EQ(frame.find("\x1b[0"), std::string::npos);
}

TEST(ViewerTest, HeadingColoredWhenOn) {
    const std::vector<ReportLine> lines = {
        {LineKind::Title, "System Information"},
        {LineKind::Heading, "== CPU"},
    };
    const ViewState state;
    const Size size{80, 10};

    const std::string frame = render_frame(lines, state, size, true);
    EXPECT_NE(frame.find("\x1b[1;36m== CPU\x1b[0m"), std::string::npos);
    EXPECT_NE(frame.find("\x1b[1mSystem Information\x1b[0m"), std::string::npos);
}

TEST(ViewerTest, FewerLinesThanWindowPads) {
    const std::vector<ReportLine> lines = {
        {LineKind::Title, "Line 1"},
        {LineKind::Field, "Line 2"},
        {LineKind::Field, "Line 3"},
    };
    const ViewState state;
    const Size size{80, 25};

    const std::string frame = render_frame(lines, state, size, false);
    EXPECT_EQ(count_occurrences(frame, "\x1b[K\r\n"), 23u);

    const std::string frame_color = render_frame(lines, state, size, true);
    EXPECT_EQ(count_occurrences(frame_color, "\x1b[K\r\n"), 23u);
}

}  // namespace
