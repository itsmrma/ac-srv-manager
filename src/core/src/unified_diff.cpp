#include <ac_srv/core/unified_diff.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ac_srv::core
{
    namespace
    {
        std::vector<std::string_view> split_lines(std::string_view text)
        {
            std::vector<std::string_view> lines;
            while (!text.empty())
            {
                const auto end = text.find('\n');
                auto line = text.substr(0, end);
                if (!line.empty() && line.back() == '\r')
                {
                    line.remove_suffix(1);
                }
                lines.push_back(line);
                if (end == std::string_view::npos)
                {
                    break;
                }
                text.remove_prefix(end + 1);
            }
            return lines;
        }

        enum class Op : std::uint8_t
        {
            Equal,
            Delete,
            Insert,
        };

        struct Edit
        {
            Op op;
            std::string_view line;
        };

        // Shortest edit script via a longest-common-subsequence table over the lines that
        // differ once the common prefix and suffix are set aside (config files are small and
        // edits are local, so the table stays tiny).
        std::vector<Edit> edit_script(const std::vector<std::string_view>& a, const std::vector<std::string_view>& b)
        {
            std::size_t prefix = 0;
            while (prefix < a.size() && prefix < b.size() && a[prefix] == b[prefix])
            {
                ++prefix;
            }
            std::size_t suffix = 0;
            while (suffix < a.size() - prefix && suffix < b.size() - prefix &&
                   a[a.size() - 1 - suffix] == b[b.size() - 1 - suffix])
            {
                ++suffix;
            }

            const auto n = a.size() - prefix - suffix;
            const auto m = b.size() - prefix - suffix;
            const auto at = [&](std::size_t i, std::size_t j) { return i * (m + 1) + j; };

            // lcs[at(i, j)] = LCS length of the middle parts a[prefix+i..] and b[prefix+j..].
            std::vector<std::uint32_t> lcs((n + 1) * (m + 1), 0);
            for (std::size_t i = n; i-- > 0;)
            {
                for (std::size_t j = m; j-- > 0;)
                {
                    lcs[at(i, j)] = a[prefix + i] == b[prefix + j]
                                        ? lcs[at(i + 1, j + 1)] + 1
                                        : std::max(lcs[at(i + 1, j)], lcs[at(i, j + 1)]);
                }
            }

            std::vector<Edit> edits;
            edits.reserve(a.size() + b.size());
            for (std::size_t k = 0; k < prefix; ++k)
            {
                edits.push_back({Op::Equal, a[k]});
            }
            std::size_t i = 0;
            std::size_t j = 0;
            while (i < n || j < m)
            {
                if (i < n && j < m && a[prefix + i] == b[prefix + j])
                {
                    edits.push_back({Op::Equal, a[prefix + i]});
                    ++i;
                    ++j;
                }
                else if (j == m || (i < n && lcs[at(i + 1, j)] >= lcs[at(i, j + 1)]))
                {
                    edits.push_back({Op::Delete, a[prefix + i]});
                    ++i;
                }
                else
                {
                    edits.push_back({Op::Insert, b[prefix + j]});
                    ++j;
                }
            }
            for (std::size_t k = a.size() - suffix; k < a.size(); ++k)
            {
                edits.push_back({Op::Equal, a[k]});
            }

            // Within each run of changes list deletions before insertions, like `diff -u`.
            for (auto it = edits.begin(); it != edits.end();)
            {
                if (it->op == Op::Equal)
                {
                    ++it;
                    continue;
                }
                const auto run_end = std::find_if(it, edits.end(), [](const Edit& e) { return e.op == Op::Equal; });
                std::stable_partition(it, run_end, [](const Edit& e) { return e.op == Op::Delete; });
                it = run_end;
            }
            return edits;
        }

        void append_range(std::string& out, std::size_t start, std::size_t count)
        {
            // `start` is the 1-based first line; an empty range names the line before it.
            out += std::to_string(count == 0 ? start - 1 : start);
            if (count != 1)
            {
                out += ',';
                out += std::to_string(count);
            }
        }
    }

    std::string unified_diff(std::string_view before,
                             std::string_view after,
                             std::string_view before_label,
                             std::string_view after_label,
                             int context)
    {
        const auto edits = edit_script(split_lines(before), split_lines(after));
        const auto ctx = static_cast<std::size_t>(std::max(context, 0));

        std::vector<std::size_t> changes;
        for (std::size_t k = 0; k < edits.size(); ++k)
        {
            if (edits[k].op != Op::Equal)
            {
                changes.push_back(k);
            }
        }
        if (changes.empty())
        {
            return {};
        }

        std::string out;
        out.append("--- ").append(before_label).append("\n");
        out.append("+++ ").append(after_label).append("\n");

        // 1-based line numbers, in the old and new text, of the line at edits[k].
        std::vector<std::size_t> old_line(edits.size() + 1);
        std::vector<std::size_t> new_line(edits.size() + 1);
        old_line[0] = 1;
        new_line[0] = 1;
        for (std::size_t k = 0; k < edits.size(); ++k)
        {
            old_line[k + 1] = old_line[k] + (edits[k].op != Op::Insert ? 1 : 0);
            new_line[k + 1] = new_line[k] + (edits[k].op != Op::Delete ? 1 : 0);
        }

        std::size_t c = 0;
        while (c < changes.size())
        {
            // Grow the hunk while the next change is at most 2*context unchanged lines away.
            std::size_t last = c;
            while (last + 1 < changes.size() && changes[last + 1] - changes[last] - 1 <= 2 * ctx)
            {
                ++last;
            }
            const auto begin = changes[c] > ctx ? changes[c] - ctx : 0;
            const auto end = std::min(edits.size(), changes[last] + 1 + ctx);

            out += "@@ -";
            append_range(out, old_line[begin], old_line[end] - old_line[begin]);
            out += " +";
            append_range(out, new_line[begin], new_line[end] - new_line[begin]);
            out += " @@\n";
            for (std::size_t k = begin; k < end; ++k)
            {
                out += edits[k].op == Op::Equal ? ' ' : edits[k].op == Op::Delete ? '-' : '+';
                out.append(edits[k].line);
                out += '\n';
            }
            c = last + 1;
        }
        return out;
    }
}
