#pragma once

#include "ConsoleLineItem.g.h"

namespace winrt::AcSrvApp::implementation
{
    struct ConsoleLineItem : ConsoleLineItemT<ConsoleLineItem>
    {
        ConsoleLineItem(hstring time, hstring text, hstring glyph, hstring severityName, Microsoft::UI::Xaml::Media::Brush foreground)
            : m_time{std::move(time)}, m_text{std::move(text)}, m_glyph{std::move(glyph)}, m_severityName{std::move(severityName)},
              m_foreground{std::move(foreground)}
        {
        }

        hstring Time() const { return m_time; }
        hstring Text() const { return m_text; }
        hstring Glyph() const { return m_glyph; }
        hstring SeverityName() const { return m_severityName; }
        Microsoft::UI::Xaml::Media::Brush Foreground() const { return m_foreground; }

    private:
        hstring m_time;
        hstring m_text;
        hstring m_glyph;
        hstring m_severityName;
        Microsoft::UI::Xaml::Media::Brush m_foreground{nullptr};
    };
}
