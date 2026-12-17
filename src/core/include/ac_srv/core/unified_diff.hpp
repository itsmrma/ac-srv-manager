#pragma once

#include <string>
#include <string_view>

namespace ac_srv::core
{
    // Renders a unified diff (as produced by `diff -u`) turning `before` into `after`.
    //
    // Lines are compared without their terminators, so "\r\n" and "\n" endings and a
    // missing final newline do not count as changes. Returns an empty string when the
    // texts have the same lines; otherwise "--- before_label" / "+++ after_label"
    // headers followed by "@@ -l,s +l,s @@" hunks with `context` unchanged lines
    // around each change. Output lines always end in "\n".
    [[nodiscard]] std::string unified_diff(std::string_view before,
                                           std::string_view after,
                                           std::string_view before_label,
                                           std::string_view after_label,
                                           int context = 3);
}
