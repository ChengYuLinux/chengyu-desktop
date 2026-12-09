/*
    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "../src/plugins/screencast/screencastbufferwait.h"

#include <QTest>

using namespace std::chrono_literals;

class ScreenCastBufferWaitTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void delayedReleaseRestartsWaitBudget();
    void missingReleaseExpires();
};

void ScreenCastBufferWaitTest::delayedReleaseRestartsWaitBudget()
{
    KWin::ScreenCastBufferWait wait;
    const KWin::ScreenCastBufferWait::Clock::time_point firstAttempt;
    QCOMPARE(wait.retryDelay(firstAttempt), std::optional(50ms));
    QCOMPARE(wait.retryDelay(firstAttempt + 50ms), std::optional(50ms));

    // The release becomes available on the next retry and record() proceeds.
    wait.reset();
    QCOMPARE(wait.retryDelay(firstAttempt + 3s), std::optional(50ms));
    QCOMPARE(wait.retryDelay(firstAttempt + 4900ms), std::optional(50ms));
}

void ScreenCastBufferWaitTest::missingReleaseExpires()
{
    KWin::ScreenCastBufferWait wait;
    const KWin::ScreenCastBufferWait::Clock::time_point firstAttempt;
    for (auto elapsed = 0ms; elapsed < 2s; elapsed += 50ms) {
        QCOMPARE(wait.retryDelay(firstAttempt + elapsed), std::optional(50ms));
    }
    QCOMPARE(wait.retryDelay(firstAttempt + 1999ms), std::optional(1ms));
    QVERIFY(!wait.retryDelay(firstAttempt + 2s));
    QVERIFY(!wait.retryDelay(firstAttempt + 4s));
}

QTEST_GUILESS_MAIN(ScreenCastBufferWaitTest)

#include "test_screencast_buffer_wait.moc"
