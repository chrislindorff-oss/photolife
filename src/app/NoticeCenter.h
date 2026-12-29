#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

namespace pl {

// A button on a notice: its label and what it does (the notice closes).
struct NoticeAction
{
    QString label;
    std::function<void()> run;
};

// A result or problem, shown in the main window's notice strip instead of a
// message box: one or two lines in a tone, with up to two buttons and, for a
// list of files that went wrong, a Details… window.
struct Notice
{
    QString text;
    QString tone = QStringLiteral("ok");   // ok | warn | error | muted
    QList<NoticeAction> actions;            // at most two are shown
    QString detailsTitle;                   // with details: a Details… button
    QStringList details;                    // one line per file or problem
    QString detailsFolder;                  // the Details window's Open Folder, if any
    QString key;                            // a newer notice with the same key replaces it
    int timeoutMs = -1;                     // -1: ok and muted go after 6 s, warn and error stay; 0: stays

    // How long it shows by itself before going: 0 for until closed.
    int effectiveTimeout() const
    {
        if (timeoutMs >= 0)
            return timeoutMs;
        return tone == QLatin1String("warn") || tone == QLatin1String("error") ? 0 : 6000;
    }
};

// Where the views post their notices; the main window shows them. Plain data
// and a signal, so a view needs only the Application to tell you something,
// and a test can read what was said.
class NoticeCenter : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    void post(const Notice &notice);
    // The common cases.
    void ok(const QString &text, const QString &key = {});
    void muted(const QString &text, const QString &key = {});
    void warn(const QString &text, const QString &key = {});
    void error(const QString &text, const QString &key = {});
    // "3 photos couldn't be moved…", with every file and why behind Details….
    void problems(const QString &text, const QString &detailsTitle, const QStringList &details,
                  const QString &folder = {}, const QString &tone = QStringLiteral("error"));

    const Notice &last() const { return m_last; }
    int postedCount() const { return m_count; }

signals:
    void posted(const pl::Notice &notice);

private:
    Notice m_last;
    int m_count = 0;
};

} // namespace pl
