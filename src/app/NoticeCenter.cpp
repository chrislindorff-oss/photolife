#include "app/NoticeCenter.h"

namespace pl {

void NoticeCenter::post(const Notice &notice)
{
    m_last = notice;
    ++m_count;
    emit posted(notice);
}

namespace {
Notice simple(const QString &text, const char *tone, const QString &key)
{
    Notice n;
    n.text = text;
    n.tone = QString::fromLatin1(tone);
    n.key = key;
    return n;
}
} // namespace

void NoticeCenter::ok(const QString &text, const QString &key) { post(simple(text, "ok", key)); }
void NoticeCenter::muted(const QString &text, const QString &key) { post(simple(text, "muted", key)); }
void NoticeCenter::warn(const QString &text, const QString &key) { post(simple(text, "warn", key)); }
void NoticeCenter::error(const QString &text, const QString &key) { post(simple(text, "error", key)); }

void NoticeCenter::problems(const QString &text, const QString &detailsTitle, const QStringList &details,
                            const QString &folder, const QString &tone)
{
    Notice n;
    n.text = text;
    n.tone = tone;
    n.detailsTitle = detailsTitle;
    n.details = details;
    n.detailsFolder = folder;
    post(n);
}

} // namespace pl
