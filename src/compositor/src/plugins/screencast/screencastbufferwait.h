/*
    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include <algorithm>
#include <chrono>
#include <optional>

namespace KWin
{

class ScreenCastBufferWait
{
public:
    using Clock = std::chrono::steady_clock;

    // The consumer has returned a buffer but has not submitted its release
    // fence yet. Check again without scheduling a render at every vblank.
    std::optional<std::chrono::milliseconds> retryDelay(Clock::time_point now = Clock::now())
    {
        using namespace std::chrono_literals;
        if (!m_deadline) {
            m_deadline = now + 2s;
        }
        if (now >= *m_deadline) {
            return std::nullopt;
        }
        return std::min(50ms, std::chrono::ceil<std::chrono::milliseconds>(*m_deadline - now));
    }

    void reset()
    {
        m_deadline.reset();
    }

private:
    std::optional<Clock::time_point> m_deadline;
};

} // namespace KWin
